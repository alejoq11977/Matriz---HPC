#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mpi.h>

#include "pi.h"
#include "pi_mpi.h"

// ---------------------------------------------------------------------------
// Paralelizacion MPI de los dos algoritmos de Monte Carlo para estimar pi.
//
// La caracteristica que decide el diseno es que el trabajo de muestreo es
// embarrassingly parallel: cada muestra es independiente de las demas y lo
// unico que hay que combinar al final es un contador. Por eso la unica
// comunicacion necesaria es una reduccion de un entero.
//
// Lo que no es trivial es decidir COMO se reparte ese trabajo, y eso es lo que
// comparan las tres estrategias de pi_estrategia:
//
//   reparto        -> se dividen las N muestras entre los ranks. Se reduce la
//                     suma de aciertos y el estimador conserva el error del
//                     secuencial (sigma(N)). El tiempo baja con P.
//
//   replicar      -> cada rank hace las N muestras y se promedian las P
//                     estimaciones. El error baja a sigma(N)/sqrt(P) y el
//                     tiempo es el de N muestras.
//
//   misma_semilla -> todos los ranks usan el mismo flujo. Es el contraejemplo:
//                     el tiempo baja pero el estimador no mejora, porque todas
//                     las cadenas son la misma.
//
// El reparto de muestras es estatico: las muestras son homogeneas, as que no
// hay imbalance de carga que corregir.
// ---------------------------------------------------------------------------

// Aciertos de este rank, con el flujo que le corresponde.
static long aciertos_locales(pi_algoritmo algoritmo, long N_local,
                              uint64_t semilla, uint64_t indice_flujo) {
    if (N_local <= 0) {
        return 0;
    }
    if (algoritmo == PI_ALGO_DARTBOARD) {
        return pi_dartboard_stream(N_local, semilla, indice_flujo);
    }
    return pi_buffon_stream(N_local, semilla, indice_flujo);
}

int pi_mpi_simular(pi_algoritmo algoritmo, pi_estrategia estrategia,
                   long N, uint64_t semilla, MPI_Comm comm,
                   pi_mpi_resultado *res) {
    int rank, P;
    MPI_Comm_rank(comm, &rank);
    MPI_Comm_size(comm, &P);

    long N_local;
    long N_total;
    uint64_t indice_flujo;

    switch (estrategia) {
    case PI_ESTR_REPLICAR:
        // Cada rank replica las N muestras completas con su propio flujo.
        N_local = N;
        N_total = N;
        indice_flujo = (uint64_t)rank;
        break;

    case PI_ESTR_MISMA_SEMILLA:
        // Reparto como en la estrategia normal, pero con el mismo flujo para
        // todos: el contraejemplo.
        N_local = (N / P) + (rank < (N % P) ? 1 : 0);
        N_total = N;
        indice_flujo = 0;
        break;

    case PI_ESTR_REPARTO:
    default:
        // Reparto estatico: los primeros N%P ranks toman una muestra mas.
        N_local = (N / P) + (rank < (N % P) ? 1 : 0);
        N_total = N;
        indice_flujo = (uint64_t)rank;
        break;
    }

    // --- Fase 1: calculo local, sin comunicacion ---
    double t0 = MPI_Wtime();
    long hits_local = aciertos_locales(algoritmo, N_local, semilla, indice_flujo);
    double t1 = MPI_Wtime();

    // Estimacion local: sirve para verificar que los flujos son independientes.
    double pi_local = (N_local > 0)
                    ? pi_estimar(algoritmo, N_local, hits_local)
                    : NAN;

    // --- Fase 2: reduccion ---
    long hits_totales = 0;
    double pi_hat = 0.0;

    if (estrategia == PI_ESTR_REPLICAR) {
        // Cada rank aporta una estimacion completa; se promedian.
        double suma = 0.0;
        MPI_Allreduce(&pi_local, &suma, 1, MPI_DOUBLE, MPI_SUM, comm);
        pi_hat = suma / (double)P;

        // Los aciertos no son sumables entre ranks en esta estrategia (cada
        // rank hizo N muestras por su cuenta): se reporta el promedio.
        long suma_hits = 0;
        MPI_Allreduce(&hits_local, &suma_hits, 1, MPI_LONG, MPI_SUM, comm);
        hits_totales = suma_hits / P;
    } else {
        // Reparto: los aciertos si son sumables.
        MPI_Reduce(&hits_local, &hits_totales, 1, MPI_LONG, MPI_SUM, 0, comm);
        pi_hat = pi_estimar(algoritmo, N_total, hits_totales);
    }
    double t2 = MPI_Wtime();

    // Los tiempos se toman como el maximo entre ranks: es el tiempo real que
    // tardo la fase. Esta reduccion ocurre fuera de las fases medidas, asi
    // que no contamina las mediciones.
    double local[2] = {t1 - t0, t2 - t1};
    double maximo[2];
    MPI_Allreduce(local, maximo, 2, MPI_DOUBLE, MPI_MAX, comm);

    res->pi_hat = pi_hat;
    res->pi_local = pi_local;
    res->hits_locales = hits_local;
    res->hits_totales = hits_totales;
    res->N_local = N_local;
    res->N_total = N_total;
    res->t_compute = maximo[0];
    res->t_reduce = maximo[1];

    return 0;
}

int pi_mpi_recolectar_por_rank(const pi_mpi_resultado *res, MPI_Comm comm,
                                double *pi_por_rank, long *hits_por_rank) {
    int rank;
    MPI_Comm_rank(comm, &rank);

    MPI_Gather(&res->pi_local, 1, MPI_DOUBLE, pi_por_rank, 1, MPI_DOUBLE, 0, comm);
    MPI_Gather(&res->hits_locales, 1, MPI_LONG, hits_por_rank, 1, MPI_LONG, 0, comm);
    return 0;
}

double pi_mpi_sigma_esperada(pi_algoritmo algoritmo, pi_estrategia estrategia,
                             long N, int P) {
    double sigma = pi_sigma_teorica(algoritmo, N);
    if (estrategia == PI_ESTR_REPLICAR && P > 1) {
        // El promedio de P estimaciones independientes reduce el error.
        return sigma / sqrt((double)P);
    }
    return sigma;
}

const char *pi_nombre_estrategia(pi_estrategia estrategia) {
    switch (estrategia) {
    case PI_ESTR_REPARTO:       return "reparto";
    case PI_ESTR_REPLICAR:      return "replicar";
    case PI_ESTR_MISMA_SEMILLA: return "misma_semilla";
    default:                    return "desconocida";
    }
}

int pi_parse_estrategia(const char *texto, pi_estrategia *salida) {
    if (strcmp(texto, "reparto") == 0) {
        *salida = PI_ESTR_REPARTO;
        return 1;
    }
    if (strcmp(texto, "replicar") == 0) {
        *salida = PI_ESTR_REPLICAR;
        return 1;
    }
    if (strcmp(texto, "misma_semilla") == 0 || strcmp(texto, "misma-semilla") == 0) {
        *salida = PI_ESTR_MISMA_SEMILLA;
        return 1;
    }
    return 0;
}
