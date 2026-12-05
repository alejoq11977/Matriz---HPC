#include <mpi.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "llenado.h"
#include "memoria.h"
#include "tiempo_mult_mpi.h"

// ---------------------------------------------------------------------------
// Caso de estudio 3: multiplicacion de matrices en una arquitectura de
// memoria DISTRIBUIDA, usando MPI.
//
// Partiendo del codigo secuencial "purito" (sin optimizacion de compilador,
// sin kernel transpuesto), se paraleliza el trabajo entre P procesos con
// COMUNICACIONES COLECTIVAS:
//
//   1. MPI_Scatterv : el proceso raiz reparte la matriz A por bloques de
//                      filas. Cada proceso recibe solo su bloque.
//   2. MPI_Bcast    : la matriz B COMPLETA se envia a todos los procesos,
//                      porque cada uno necesita todas las columnas.
//   3. (calculo)    : cada proceso multiplica su bloque de filas de A por
//                      toda la matriz B y escribe su bloque de filas de C.
//   4. MPI_Gather   : el proceso raiz reune los bloques de filas de C.
//
// No se usa ninguna comunicacion punto a punto: todo el intercambio de datos
// se hace con colectivas, que estan optimizadas para el envio de mensajes.
//
// INSTRUMENTACION
// --------------
// Para poder explicar el resultado (que se espera que sea una DESACELERACION
// respecto del secuencial) se mide por separado el tiempo de cada etapa:
// la distribucion, la difusion, el calculo local y la recoleccion. Ademas se
// cuenta cuantos bytes viajan por la red en cada etapa. Sin esta separacion
// no se puede distinguir "el calculo es lento" de "la comunicacion es lenta",
// que es justamente lo que hay que determinar.
//
// Uso:
//   matriz_mpi <N> <valor_maximo> [semilla]
//   mpirun -np P ./matriz_mpi 2000 9 42
// ---------------------------------------------------------------------------

// Etapas medidas (en segundos).
typedef struct {
    double scatter;
    double bcast;
    double compute;
    double gather;
    double total;
} tiempos;

static void imprimir_tiempos(int rank, int size, int N, const tiempos *t,
                             size_t bytes, unsigned long long checksum) {
    if (rank != 0) {
        return;
    }
    double comm = t->scatter + t->bcast + t->gather;
    printf("MPI_N=%d MPI_P=%d\n", N, size);
    printf("MPI_T_SCATTER=%.9f\n", t->scatter);
    printf("MPI_T_BCAST=%.9f\n", t->bcast);
    printf("MPI_T_COMPUTE=%.9f\n", t->compute);
    printf("MPI_T_GATHER=%.9f\n", t->gather);
    printf("MPI_T_COMM=%.9f\n", comm);
    printf("MPI_T_TOTAL=%.9f\n", t->total);
    printf("MPI_BYTES=%.0f\n", (double)bytes);
    printf("MPI_CHECKSUM=%llu\n", checksum);
    fflush(stdout);
}

// Checksum de la matriz C para validar que el resultado es correcto sin
// tener que volcar N*N elementos por pantalla. Es una suma ponderada de las
// entradas: cambia si una sola celda esta mal.
static unsigned long long checksum_matriz(const int *C, int N) {
    unsigned long long s = 1469598103934665603ULL;
    for (size_t i = 0; i < (size_t)N * (size_t)N; i++) {
        s ^= (unsigned long long)(unsigned int)C[i];
        s *= 1099511628211ULL;
    }
    return s;
}

// Modo nodos: informa en que maquina corre cada rango y cuantas maquinas
// distintas intervienen. Sirve para comprobar que el archivo de maquinas se
// esta usando: si todos los procesos caen en el mismo nodo, el speedup medido
// no es de memoria distribuida sino de memoria compartida.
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

int main(int argc, char **argv) {
    MPI_Init(&argc, &argv);

    int rank = 0, size = 1;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    if (argc >= 2 && strcmp(argv[1], "nodos") == 0) {
        modo_nodos(MPI_COMM_WORLD);
        MPI_Finalize();
        return 0;
    }

    if (argc < 3) {
        if (rank == 0) {
            fprintf(stderr, "Uso: %s <N> <valor_maximo> [semilla]\n", argv[0]);
        }
        MPI_Finalize();
        return 1;
    }

    int N = atoi(argv[1]);
    int valor_maximo = atoi(argv[2]);
    unsigned int semilla = (argc > 3) ? (unsigned int)strtoul(argv[3], NULL, 10) : 42u;

    if (N <= 0 || valor_maximo <= 0) {
        if (rank == 0) {
            fprintf(stderr, "N y valor_maximo deben ser positivos\n");
        }
        MPI_Finalize();
        return 1;
    }

    size_t total_elementos = (size_t)N * (size_t)N;

    // --- Reparto de filas entre procesos ---
    // Se reparten las filas en bloques contiguos. Se usa la forma general
    // (MPI_Scatterv) porque N no siempre es divisible por el numero de
    // procesos: con MPI_Scatter puro habria que exigir N % P == 0.
    int filas_base = N / size;
    int filas_extra = N % size;
    int filas_inicio = rank * filas_base + (rank < filas_extra ? rank : filas_extra);
    int filas_fin = filas_inicio + filas_base + (rank < filas_extra ? 1 : 0);
    int filas_local = filas_fin - filas_inicio;

    // Sendcounts, displs, recvcounts y recvdispls: solo los necesita el raiz.
    //
    //  - Scatter de A: el raiz reparte las filas de A en el mismo orden en
    //    que se las asigno a cada proceso, asi que el bloque del rank r
    //    son las filas [inicio_r, fin_r) de A.
    //  - Gather de C: el bloque del rank r debe terminar en las filas
    //    [inicio_r, fin_r) de la matriz C completa. Esa posicion NO
    //    coincide con el orden por rango cuando los procesos tienen distinto
    //    numero de filas (N no divisible por P), asi que el desplazamiento
    //    de rececion se calcula aparte del de envio.
    int *filas_por_proceso = NULL;
    int *sendcounts = NULL, *displs = NULL, *recvcounts = NULL, *recvdispls = NULL;
    if (rank == 0) {
        filas_por_proceso = (int *)malloc((size_t)size * sizeof(int));
        sendcounts = (int *)malloc((size_t)size * sizeof(int));
        displs = (int *)malloc((size_t)size * sizeof(int));
        recvcounts = (int *)malloc((size_t)size * sizeof(int));
        recvdispls = (int *)malloc((size_t)size * sizeof(int));

        int acc_envia = 0;
        for (int r = 0; r < size; r++) {
            int f = filas_base + (r < filas_extra ? 1 : 0);
            filas_por_proceso[r] = f;

            sendcounts[r] = f * N;
            displs[r] = acc_envia;
            acc_envia += f * N;

            int inicio_r = r * filas_base + (r < filas_extra ? r : filas_extra);
            recvcounts[r] = f * N;
            recvdispls[r] = inicio_r * N;
        }
    }

    // --- Buffers ---
    int *A_full = NULL, *B = NULL, *C_full = NULL;   // solo en el raiz
    int *A_local = NULL, *C_local = NULL;            // en todos
    int *B_local = NULL;                             // B completo en todos

    // El raiz genera los datos de entrada. Se usa la MISMA semilla que en
    // la version secuencial, de modo que la matriz C resultante sea
    // comparable bit a bit con la de referencia.
    if (rank == 0) {
        Matrices m = reservar_matrices(N);
        if (m.A == NULL || m.B == NULL || m.C == NULL) {
            fprintf(stderr, "Error: no se pudo reservar memoria\n");
            MPI_Abort(MPI_COMM_WORLD, 1);
            return 1;
        }
        A_full = m.A;
        B = m.B;
        C_full = m.C;
        llenar_matrices_con_semilla(A_full, B, C_full, total_elementos,
                                   valor_maximo, semilla);
    }

    A_local = (int *)malloc((size_t)filas_local * (size_t)N * sizeof(int));
    C_local = (int *)calloc((size_t)filas_local * (size_t)N, sizeof(int));
    B_local = (int *)malloc(total_elementos * sizeof(int));

    if (A_local == NULL || C_local == NULL || B_local == NULL) {
        fprintf(stderr, "Error: no se pudo reservar memoria local en el proceso %d\n", rank);
        MPI_Abort(MPI_COMM_WORLD, 1);
        return 1;
    }

    tiempos t = {0.0, 0.0, 0.0, 0.0, 0.0};
    double t0 = MPI_Wtime();

    // --- 1. Scatter: reparte las filas de A ---
    MPI_Scatterv(A_full, sendcounts, displs, MPI_INT,
                 A_local, filas_local * N, MPI_INT, 0, MPI_COMM_WORLD);
    double t1 = MPI_Wtime();

    // --- 2. Bcast: la matriz B completa a todos ---
    // MPI_Bcast usa el buffer del root como ORIGEN y el de los demas como
    // destino, asi que el root necesita tener B dentro de B_local. Por eso
    // se copia aqui: cada proceso terminara con la matriz B completa.
    if (rank == 0) {
        memcpy(B_local, B, total_elementos * sizeof(int));
    }
    MPI_Bcast(B_local, total_elementos, MPI_INT, 0, MPI_COMM_WORLD);
    double t2 = MPI_Wtime();

    // --- 3. Calculo local ---
    double segundos_local = 0.0;
    multiplicar_y_medir_mpi(A_local, B_local, C_local, N, filas_inicio,
                            filas_fin, &segundos_local);
    double t3 = MPI_Wtime();

    // --- 4. Gather: el raiz reuno los bloques de filas de C ---
    // MPI_Gatherv (no MPI_Gather) porque el bloque de cada proceso debe
    // terminar en las filas que le corresponden dentro de la matriz C
    // completa, y esa posicion no coincide con el orden por rango cuando
    // los procesos tienen distinto numero de filas.
    MPI_Gatherv(C_local, filas_local * N, MPI_INT,
                 C_full, recvcounts, recvdispls, MPI_INT, 0, MPI_COMM_WORLD);
    double t4 = MPI_Wtime();

    // --- Tiempos por etapa ---
    // El tiempo de cada etapa se mide en cada proceso; se reporta el MAXIMO
    // entre todos, porque lo que importa es cuando termina el mas lento (el
    // tiempo de la etapa es el del proceso que mas tarde la termina).
    double local[5] = {t1 - t0, t2 - t1, t3 - t2, t4 - t3, t4 - t0};
    double maximo[5] = {0, 0, 0, 0, 0};
    MPI_Reduce(local, maximo, 5, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    // Bytes que viajan por la red, contados desde la perspectiva del raiz.
    size_t bytes = 0;
    if (rank == 0) {
        bytes = (size_t)total_elementos * sizeof(int)          // Scatter
              + (size_t)total_elementos * sizeof(int) * (size - 1)  // Bcast
              + (size_t)total_elementos * sizeof(int);        // Gather
    }
    unsigned long long bytes_ull = (unsigned long long)bytes;
    MPI_Bcast(&bytes_ull, 1, MPI_UNSIGNED_LONG_LONG, 0, MPI_COMM_WORLD);

    // --- Checksum para validar el resultado ---
    unsigned long long checksum = 0;
    if (rank == 0) {
        checksum = checksum_matriz(C_full, N);
    }
    MPI_Bcast(&checksum, 1, MPI_UNSIGNED_LONG_LONG, 0, MPI_COMM_WORLD);

    t.scatter = maximo[0];
    t.bcast = maximo[1];
    t.compute = maximo[2];
    t.gather = maximo[3];
    t.total = maximo[4];

    imprimir_tiempos(rank, size, N, &t, bytes_ull, checksum);

    // Para N chicos se imprime la matriz C, de modo que se pueda validar
    // contra la implementacion de referencia (experiments/verify_ref).
    if (rank == 0 && N <= 50) {
        printf("Matriz C:\n");
        for (int i = 0; i < N; i++) {
            for (int j = 0; j < N; j++) {
                printf("%d ", C_full[(size_t)i * N + j]);
            }
            printf("\n");
        }
    }

    free(A_local);
    free(C_local);
    free(B_local);
    if (rank == 0) {
        free(A_full);
        free(B);
        free(C_full);
        free(sendcounts);
        free(displs);
        free(recvcounts);
        free(recvdispls);
        free(filas_por_proceso);
    }

    MPI_Finalize();
    return 0;
}
