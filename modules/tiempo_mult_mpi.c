#include <time.h>

#include "tiempo_mult_mpi.h"

// ---------------------------------------------------------------------------
// Kernel local de la multiplicacion de matrices para MPI.
//
// Es el MISMO triple bucle anidado del kernel secuencial
// (modules/tiempo_mult.c), sin transposicion y sin reordenamiento de bucles.
// La unica diferencia es que el loop externo i recorre unicamente el
// bloque de filas [filas_inicio, filas_fin) que le toco a este proceso.
//
//   C_local[i][j] = suma_k A_local[i][k] * B[k][j]
//
// El acceso a B es por columna (B[k*N + j] salta N enteros), igual que en
// la version secuencial. Eso es deliberado: el enunciado pide partir del
// codigo secuencial "purito", sin ninguna optimizacion, para poder observar
// el comportamiento crudo de la paralelizacion en memoria distribuida.
// ---------------------------------------------------------------------------
double multiplicar_y_medir_mpi(const int *A_local, const int *B,
                                int *C_local, int N, int filas_inicio,
                                int filas_fin, double *segundos_local) {
    struct timespec inicio, fin;
    clock_gettime(CLOCK_MONOTONIC_RAW, &inicio);

    for (int i = filas_inicio; i < filas_fin; i++) {
        for (int j = 0; j < N; j++) {
            for (int k = 0; k < N; k++) {
                C_local[(size_t)(i - filas_inicio) * N + j] +=
                    A_local[(size_t)(i - filas_inicio) * N + k] *
                    B[(size_t)k * N + j];
            }
        }
    }

    clock_gettime(CLOCK_MONOTONIC_RAW, &fin);

    double segundos = (double)(fin.tv_sec - inicio.tv_sec) +
                      (double)(fin.tv_nsec - inicio.tv_nsec) / 1e9;

    if (segundos_local != NULL) {
        *segundos_local = segundos;
    }

    return segundos;
}
