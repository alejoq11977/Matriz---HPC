#ifndef TIEMPO_MULT_MPI_H
#define TIEMPO_MULT_MPI_H

// Kernel local de la multiplicacion de matrices en una arquitectura de
// memoria distribuida.
//
// Cada proceso es responsable de un bloque CONTIGUO de FILAS de la matriz
// resultado C. Recibe su bloque de filas de A mediante MPI_Scatterv, recibe
// la matriz B COMPLETA mediante MPI_Bcast, calcula su bloque de filas de C,
// y devuelve el resultado con MPI_Gather.
//
// Es el MISMO triple bucle anidado del kernel secuencial
// (modules/tiempo_mult.c): no hay transposicion, no hay reordenamiento de
// bucles, no hay optimizacion. La unica diferencia es que el loop de i
// recorre solo las filas que le corresponden a este proceso.
//
// Devuelve el tiempo propio del proceso (segundos) en *segundos_local.

double multiplicar_y_medir_mpi(const int *A_local, const int *B,
                                int *C_local, int N, int filas_inicio,
                                int filas_fin, double *segundos_local);

#endif
