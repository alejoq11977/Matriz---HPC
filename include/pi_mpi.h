#ifndef PI_MPI_H
#define PI_MPI_H

#include <stdint.h>
#include <mpi.h>

#include "pi.h"

// Estrategia de paralelizacion del trabajo de muestreo.
//
//  REPARTO       Las N muestras se reparten entre los P ranks. Cada rank usa
//                un flujo propio y se reduce la suma de aciertos. El
//                estimador tiene el mismo error que el secuencial, sigma(N),
//                y el tiempo baja con P.
//
//  REPLICAR      Cada rank hace las N muestras completas con un flujo
//                propio y se promedian las P estimaciones. El error baja a
//                sigma(N)/sqrt(P), es decir, el de N*P muestras, pero el
//                tiempo es el de N muestras: no se reparte el trabajo, se
//                replica.
//
//  MISMA_SEMILLA Contraejemplo medible. Todos los ranks usan el mismo flujo,
//                de modo que cada uno ve exactamente la misma secuencia de
//                muestras. El tiempo baja igual, pero la estimacion no
//                aporta informacion nueva: el estimador tiene el error de
//                una sola cadena, no el de P cadenas independientes.
typedef enum {
    PI_ESTR_REPARTO = 0,
    PI_ESTR_REPLICAR = 1,
    PI_ESTR_MISMA_SEMILLA = 2
} pi_estrategia;

// Resultado de una simulacion distribuida.
typedef struct {
    double pi_hat;       // estimacion de pi (valida en la raiz)
    double pi_local;     // estimacion de este rank a partir de sus muestras
    long   hits_locales; // aciertos de este rank
    long   hits_totales; // suma de aciertos (reparto) o promedio (replicar)
    long   N_local;      // muestras procesadas por este rank
    long   N_total;      // muestras que usa el estimador
    double t_compute;    // segundos de calculo local (maximo entre ranks)
    double t_reduce;     // segundos de la reduccion (maximo entre ranks)
} pi_mpi_resultado;

// Ejecuta una simulacion completa sobre la comunicacion dada. Los campos
// globales de res son validos en la raiz; los locales, en todos los ranks.
// Devuelve 0 si la simulacion se pudo hacer.
int pi_mpi_simular(pi_algoritmo algoritmo, pi_estrategia estrategia,
                   long N, uint64_t semilla, MPI_Comm comm,
                   pi_mpi_resultado *res);

// Devuelve las estimaciones individuales de cada rank (solo en la raiz), para
// poder verificar que los flujos son independientes. El arreglo lo reserva
// el llamador y debe tener P elementos.
int pi_mpi_recolectar_por_rank(const pi_mpi_resultado *res, MPI_Comm comm,
                                double *pi_por_rank, long *hits_por_rank);

// Desviacion tipica que el estimador deberia tener segun la estrategia.
// Es la referencia contra la que se compara la dispersion observada:
//   REPARTO        -> sigma(N)          (N muestras independientes)
//   REPLICAR       -> sigma(N)/sqrt(P)  (P estimaciones promediadas)
//   MISMA_SEMILLA  -> sigma(N)          (lo que reclama; en la realidad es
//                                       sqrt(P) veces mayor)
double pi_mpi_sigma_esperada(pi_algoritmo algoritmo, pi_estrategia estrategia,
                             long N, int P);

const char *pi_nombre_estrategia(pi_estrategia estrategia);
int pi_parse_estrategia(const char *texto, pi_estrategia *salida);

#endif
