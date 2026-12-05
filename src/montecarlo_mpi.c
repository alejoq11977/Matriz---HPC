#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mpi.h>
#include <time.h>
#include <unistd.h>

#include "pi.h"
#include "pi_mpi.h"

// ---------------------------------------------------------------------------
// Monte Carlo para estimar pi, paralelizado con MPI.
//
// Es la version distribuida del programa serial del Reto 2. La diferencia
// es que aqui cada proceso corre en una maquina distinta del cluster y las
// estimaciones parciales se combinan con una operacion colectiva.
//
// Modo de uso:
//   montecarlo_mpi <dartboard|buffon> <N> <estrategia> [semilla]
//   montecarlo_mpi validar <dartboard|buffon> <N> <estrategia> <repeticiones> [semilla]
//
// La salida es en formato clave=valor, igual que la del Reto 2, para que el
// script de medicion la pueda parsear linea por linea.
// ---------------------------------------------------------------------------

static const double PI = 3.14159265358979323846;

// Reloj del sistema, para medir el costo de MPI_Init. MPI_Wtime no se puede
// usar antes de MPI_Init porque la base de tiempos de MPI todavia no existe.
static double reloj(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

static void uso(const char *prog) {
    fprintf(stderr,
            "Uso: %s <dartboard|buffon> <N> <estrategia> [semilla]\n"
            "       %s validar <dartboard|buffon> <N> <estrategia> <repeticiones> [semilla]\n"
            "       %s nodos\n"
            "\n"
            "Algoritmos : dartboard, buffon\n"
            "Estrategias: reparto, replicar, misma_semilla\n",
            prog, prog, prog);
}

// Modo nodos: informa en que maquina se ejecuta cada rango y cuantas
// maquinas distintas intervienen. Sirve para comprobar que el archivo de
// maquinas se esta usando: si todos los procesos caen en el mismo nodo,
// el speedup medido no es de memoria distribuida sino de memoria compartida.
static int modo_nodos(MPI_Comm comm) {
    int rank, P;
    MPI_Comm_rank(comm, &rank);
    MPI_Comm_size(comm, &P);

    char host[256];
    if (gethostname(host, sizeof(host)) != 0) {
        snprintf(host, sizeof(host), "desconocido");
    }

    char *todos = NULL;
    if (rank == 0) {
        todos = malloc((size_t)P * sizeof(host));
    }
    MPI_Gather(host, (int)sizeof(host), MPI_CHAR, todos, (int)sizeof(host),
               MPI_CHAR, 0, comm);

    if (rank == 0) {
        int distintos = 0;
        for (int r = 0; r < P; r++) {
            const char *h = todos + (size_t)r * sizeof(host);
            int visto = 0;
            for (int q = 0; q < r; q++) {
                if (strcmp(h, todos + (size_t)q * sizeof(host)) == 0) {
                    visto = 1;
                    break;
                }
            }
            if (!visto) distintos++;
        }
        printf("NODOS=%d\n", distintos);
        for (int r = 0; r < P; r++) {
            printf("HOST_RANK_%d=%s\n", r, todos + (size_t)r * sizeof(host));
        }
        free(todos);
    }
    return 0;
}

// Estadisticos de la distribucion de las estimaciones por rank.
typedef struct {
    double minimo;
    double maximo;
    double media;
    double desviacion;  // desviacion entre los ranks de esta corrida
    double sigma_media; // sigma teorica media de los ranks (sigma(N_local))
    double z_maximo;    // max |pi_rank - pi| / sigma(N_local del rank)
} stats_ranks;

// Calcula los estadisticos de las estimaciones individuales de cada rank.
// Sirve para verificar que los flujos aleatorios son independientes: si dos
// ranks compartieran flujo, sus estimaciones serian identicas y la
// desviacion entre ranks seria cero.
static void calcular_stats_ranks(const double *pis, const long *n_local,
                                 pi_algoritmo algoritmo, int P, stats_ranks *s) {
    double minimo = NAN, maximo = NAN, suma = 0.0, suma_sigma = 0.0;
    int cuenta = 0;
    double z_max = 0.0;

    for (int r = 0; r < P; r++) {
        if (n_local[r] <= 0 || isnan(pis[r])) {
            continue;
        }
        if (cuenta == 0 || pis[r] < minimo) minimo = pis[r];
        if (cuenta == 0 || pis[r] > maximo) maximo = pis[r];
        suma += pis[r];
        cuenta++;

        double sigma = pi_sigma_teorica(algoritmo, n_local[r]);
        suma_sigma += sigma;
        if (sigma > 0.0) {
            double z = fabs(pis[r] - PI) / sigma;
            if (z > z_max) z_max = z;
        }
    }

    s->minimo = minimo;
    s->maximo = maximo;
    s->z_maximo = z_max;
    if (cuenta > 0) {
        s->media = suma / cuenta;
        s->sigma_media = suma_sigma / cuenta;
        if (cuenta > 1) {
            double var = 0.0;
            for (int r = 0; r < P; r++) {
                if (n_local[r] <= 0 || isnan(pis[r])) continue;
                var += (pis[r] - s->media) * (pis[r] - s->media);
            }
            s->desviacion = sqrt(var / (cuenta - 1));
        } else {
            s->desviacion = 0.0;
        }
    } else {
        s->media = NAN;
        s->desviacion = 0.0;
        s->sigma_media = 0.0;
    }
}

// Una corrida simple: mide el tiempo y reporta la estimacion.
static int modo_corrida(pi_algoritmo algoritmo, pi_estrategia estrategia,
                        long N, uint64_t semilla, MPI_Comm comm,
                        double t_inicio) {
    int rank, P;
    MPI_Comm_rank(comm, &rank);
    MPI_Comm_size(comm, &P);

    pi_mpi_resultado res;
    if (pi_mpi_simular(algoritmo, estrategia, N, semilla, comm, &res) != 0) {
        if (rank == 0) fprintf(stderr, "ERROR: no se pudo simular\n");
        return 1;
    }

    // Recoleccion de las estimaciones por rank (fuera de las fases medidas).
    double *pis = NULL;
    long *hits = NULL;
    long *n_local = NULL;
    if (rank == 0) {
        pis = malloc((size_t)P * sizeof(double));
        hits = malloc((size_t)P * sizeof(long));
        n_local = malloc((size_t)P * sizeof(long));
    }
    pi_mpi_recolectar_por_rank(&res, comm, pis, hits);
    MPI_Gather(&res.N_local, 1, MPI_LONG, n_local, 1, MPI_LONG, 0, comm);

    // Maquinas donde corrio cada rango. Se calcula despues de las fases
    // medidas, asi que no altera los tiempos.
    char host[256];
    if (gethostname(host, sizeof(host)) != 0) {
        snprintf(host, sizeof(host), "desconocido");
    }
    char *hosts = NULL;
    if (rank == 0) {
        hosts = malloc((size_t)P * sizeof(host));
    }
    MPI_Gather(host, (int)sizeof(host), MPI_CHAR, hosts, (int)sizeof(host),
               MPI_CHAR, 0, comm);
    int maquinas = 0;
    if (rank == 0) {
        for (int r = 0; r < P; r++) {
            const char *h = hosts + (size_t)r * sizeof(host);
            int visto = 0;
            for (int q = 0; q < r; q++) {
                if (strcmp(h, hosts + (size_t)q * sizeof(host)) == 0) {
                    visto = 1;
                    break;
                }
            }
            if (!visto) maquinas++;
        }
    }

    if (rank == 0) {
        stats_ranks st;
        calcular_stats_ranks(pis, n_local, algoritmo, P, &st);

        double sigma = pi_sigma_teorica(algoritmo, N);
        double z = (sigma > 0.0) ? fabs(res.pi_hat - PI) / sigma : 0.0;
        double total = res.t_compute + res.t_reduce;

        printf("ALGORITMO=%s\n", pi_nombre_algoritmo(algoritmo));
        printf("ESTRATEGIA=%s\n", pi_nombre_estrategia(estrategia));
        printf("N=%ld\n", N);
        printf("P=%d\n", P);
        printf("MAQUINAS=%d\n", maquinas);
        printf("SEMILLA=%llu\n", (unsigned long long)semilla);
        printf("N_LOCAL=%ld\n", res.N_local);
        printf("HITS_LOCAL=%ld\n", res.hits_locales);
        printf("HITS_TOTAL=%ld\n", res.hits_totales);
        printf("PI_EST=%.9f\n", res.pi_hat);
        printf("ERROR=%.9f\n", res.pi_hat - PI);
        printf("SIGMA_TEORICA=%.9f\n", sigma);
        printf("Z_SCORE=%.4f\n", z);
        printf("TIEMPO=%.9f\n", total);
        printf("TIEMPO_COMPUTO=%.9f\n", res.t_compute);
        printf("TIEMPO_REDUCE=%.9f\n", res.t_reduce);
        printf("TIEMPO_INICIAR=%.9f\n", t_inicio);
        printf("PI_RANK_MIN=%.9f\n", st.minimo);
        printf("PI_RANK_MAX=%.9f\n", st.maximo);
        printf("PI_RANK_DESV=%.9f\n", st.desviacion);
        printf("Z_RANK_MAX=%.4f\n", st.z_maximo);

        free(pis);
        free(hits);
        free(n_local);
        free(hosts);
    }
    return 0;
}

// Modo de validacion: R repeticiones con semillas distintas. Se comprueba
// que la media converja a pi, que la dispersion observada sea la que la
// estrategia declara y que los flujos de cada rank sean independientes.
static int modo_validar(pi_algoritmo algoritmo, pi_estrategia estrategia,
                        long N, int repeticiones, uint64_t semilla_base,
                        MPI_Comm comm) {
    int rank, P;
    MPI_Comm_rank(comm, &rank);
    MPI_Comm_size(comm, &P);

    double *estimaciones = malloc((size_t)repeticiones * sizeof(double));
    double *pis = malloc((size_t)P * sizeof(double));
    long *hits = malloc((size_t)P * sizeof(long));
    long *n_local = malloc((size_t)P * sizeof(long));

    double suma = 0.0, suma2 = 0.0;
    double z_rank_max = 0.0;
    double desv_ranks_suma = 0.0;
    double sigma_media_suma = 0.0;
    double suma_cuadrados = 0.0;   // suma de desviaciones al cuadrado entre ranks
    int reps_con_ranks = 0;

    for (int r = 0; r < repeticiones; r++) {
        // Cada repeticion usa una semilla distinta: lo que se mide es la
        // dispersion del estimador entre corridas independientes.
        uint64_t semilla = semilla_base + (uint64_t)r * 0x9E3779B97F4A7C15ULL;

        pi_mpi_resultado res;
        pi_mpi_simular(algoritmo, estrategia, N, semilla, comm, &res);
        pi_mpi_recolectar_por_rank(&res, comm, pis, hits);
        MPI_Gather(&res.N_local, 1, MPI_LONG, n_local, 1, MPI_LONG, 0, comm);

        if (rank == 0) {
            double pi_hat = res.pi_hat;
            estimaciones[r] = pi_hat;
            suma += pi_hat;
            suma2 += pi_hat * pi_hat;

            stats_ranks st;
            calcular_stats_ranks(pis, n_local, algoritmo, P, &st);
            if (st.z_maximo > z_rank_max) z_rank_max = st.z_maximo;
            desv_ranks_suma += st.desviacion;
            sigma_media_suma += st.sigma_media;
            reps_con_ranks++;

            // Varianza agrupada de las estimaciones por rank. Es el test de
            // independencia: si los flujos son independientes, la varianza
            // entre ranks debe ser la teorica; si todos los ranks comparten
            // flujo, las estimaciones son identicas y esta suma es cero.
            for (int r = 0; r < P; r++) {
                if (n_local[r] <= 0 || isnan(pis[r])) continue;
                double d = pis[r] - st.media;
                suma_cuadrados += d * d;
            }
        }
    }

    if (rank == 0) {
        double media = suma / repeticiones;
        double varianza = (suma2 / repeticiones) - media * media;
        if (varianza < 0.0) varianza = 0.0;
        double desviacion = sqrt(varianza);

        double min_est = estimaciones[0];
        double max_est = estimaciones[0];
        for (int r = 1; r < repeticiones; r++) {
            if (estimaciones[r] < min_est) min_est = estimaciones[r];
            if (estimaciones[r] > max_est) max_est = estimaciones[r];
        }

        double sigma_nominal = pi_mpi_sigma_esperada(algoritmo, estrategia, N, P);
        double ratio = (sigma_nominal > 0.0) ? desviacion / sigma_nominal : 0.0;
        double z_media = (sigma_nominal > 0.0)
                       ? fabs(media - PI) / (sigma_nominal / sqrt((double)repeticiones))
                       : 0.0;
        double desv_ranks = (reps_con_ranks > 0) ? desv_ranks_suma / reps_con_ranks : 0.0;
        double sigma_media = (reps_con_ranks > 0) ? sigma_media_suma / reps_con_ranks : 0.0;

        // Test de independencia de los flujos: varianza agrupada de las
        // estimaciones por rank, dividida por la varianza teorica.
        int grados = repeticiones * (P - 1);
        double desv_pooled = (grados > 0) ? sqrt(suma_cuadrados / grados) : 0.0;
        double ratio_ranks = (sigma_media > 0.0) ? desv_pooled / sigma_media : 0.0;

        // Veredicto. Los criterios miran cosas distintas, y esa es la gracia:
        // la estrategia de misma semilla PASA el z-score de la media (la
        // media sigue centrada en pi) y falla en la dispersion y en la
        // independencia de los flujos.
        //
        // La tolerancia de la dispersion no es fija: la desviacion muestral
        // de R observaciones tiene un error relativo del orden de
        // 1/sqrt(2R), asi que con pocas repeticiones el rango tiene que ser
        // mas ancho o el test rechazaria por azar.
        double tol = 3.0 / sqrt(2.0 * (repeticiones - 1));
        if (tol < 0.25) tol = 0.25;
        double tol_ranks = 3.0 / sqrt(2.0 * (double)grados);
        if (tol_ranks < 0.20) tol_ranks = 0.20;

        int z_ok = (z_media < 3.0);
        int z_rank_ok = (z_rank_max < 4.5);
        int ratio_ok = (ratio >= 1.0 - tol && ratio <= 1.0 + tol);
        int ranks_ok = (P <= 1) || (ratio_ranks >= 1.0 - tol_ranks && ratio_ranks <= 1.0 + tol_ranks);
        int valido = (z_ok && z_rank_ok && ratio_ok && ranks_ok);

        printf("ALGORITMO=%s\n", pi_nombre_algoritmo(algoritmo));
        printf("ESTRATEGIA=%s\n", pi_nombre_estrategia(estrategia));
        printf("N=%ld\n", N);
        printf("P=%d\n", P);
        printf("REPETICIONES=%d\n", repeticiones);
        printf("PI_EST_MEDIA=%.9f\n", media);
        printf("PI_EST_DESV=%.9f\n", desviacion);
        printf("PI_EST_MIN=%.9f\n", min_est);
        printf("PI_EST_MAX=%.9f\n", max_est);
        printf("SIGMA_NOMINAL=%.9f\n", sigma_nominal);
        printf("RATIO_DESV=%.4f\n", ratio);
        printf("TOL_DESV=%.4f\n", tol);
        printf("Z_MEDIA=%.4f\n", z_media);
        printf("Z_RANK_MAX=%.4f\n", z_rank_max);
        printf("DESV_RANKS=%.9f\n", desv_ranks);
        printf("DESV_RANKS_POOLED=%.9f\n", desv_pooled);
        printf("RATIO_RANKS=%.4f\n", ratio_ranks);
        printf("TOL_RANKS=%.4f\n", tol_ranks);
        printf("CRIT_Z=%d\n", z_ok);
        printf("CRIT_Z_RANK=%d\n", z_rank_ok);
        printf("CRIT_RATIO=%d\n", ratio_ok);
        printf("CRIT_RANKS=%d\n", ranks_ok);
        printf("VALIDO=%d\n", valido);
    }

    free(estimaciones);
    free(pis);
    free(hits);
    free(n_local);
    return 0;
}

int main(int argc, char **argv) {
    double t_pre = reloj();
    MPI_Init(&argc, &argv);
    double t_post = reloj();

    int rank, P;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &P);

    // Tiempo que tardo la inicializacion de MPI. Es el costo fijo que hay
    // que_amortizar, y por eso importa medirlo por separado.
    double t_inicio = t_post - t_pre;

    if (argc < 2) {
        if (rank == 0) uso(argv[0]);
        MPI_Finalize();
        return 1;
    }

    if (strcmp(argv[1], "nodos") == 0) {
        modo_nodos(MPI_COMM_WORLD);
        MPI_Finalize();
        return 0;
    }

    int es_validar = (strcmp(argv[1], "validar") == 0);
    int base = es_validar ? 2 : 1;

    if (argc < base + 3) {
        if (rank == 0) uso(argv[0]);
        MPI_Finalize();
        return 1;
    }

    pi_algoritmo algoritmo;
    pi_estrategia estrategia;
    if (!pi_parse_algoritmo(argv[base], &algoritmo)) {
        if (rank == 0) fprintf(stderr, "Algoritmo desconocido: %s\n", argv[base]);
        MPI_Finalize();
        return 1;
    }
    long N = atol(argv[base + 1]);
    if (!pi_parse_estrategia(argv[base + 2], &estrategia)) {
        if (rank == 0) fprintf(stderr, "Estrategia desconocida: %s\n", argv[base + 2]);
        MPI_Finalize();
        return 1;
    }

    if (N <= 0) {
        if (rank == 0) fprintf(stderr, "N debe ser positivo\n");
        MPI_Finalize();
        return 1;
    }

    uint64_t semilla = 42ULL;
    int repeticiones = 1;

    if (es_validar) {
        if (argc < base + 4) {
            if (rank == 0) uso(argv[0]);
            MPI_Finalize();
            return 1;
        }
        repeticiones = atoi(argv[base + 3]);
        if (argc > base + 4) semilla = strtoull(argv[base + 4], NULL, 10);
        if (repeticiones < 2) {
            if (rank == 0) fprintf(stderr, "Se necesitan al menos 2 repeticiones\n");
            MPI_Finalize();
            return 1;
        }
        modo_validar(algoritmo, estrategia, N, repeticiones, semilla, MPI_COMM_WORLD);
    } else {
        if (argc > base + 3) semilla = strtoull(argv[base + 3], NULL, 10);
        modo_corrida(algoritmo, estrategia, N, semilla, MPI_COMM_WORLD, t_inicio);
    }

    MPI_Finalize();
    return 0;
}
