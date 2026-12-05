# Documento LaTeX — Reto 3 (HPC)

Algoritmos de Monte Carlo (dartboard y aguja de Buffon) para estimar $\pi$,
paralelizados con **MPI** sobre un clúster de tres nodos.

## Estructura

```
.
├── main.tex              # archivo principal
├── portada.tex           # página de título
├── secciones/            # 10 secciones
├── secciones/datos/      # tablas generadas a partir de los CSV
├── figuras/              # gráficas de resultados
├── bibliografia.bib      # referencias BibTeX
├── compilar.sh           # script de compilación
└── main.pdf              # PDF generado
```

## Secciones

| # | Archivo | Contenido |
|---|---|---|
| 1 | `01-introduccion.tex` | Qué se hizo y objetivos |
| 2 | `02-algoritmos.tex` | Los dos algoritmos y su modelo matemático (del Reto 2) |
| 3 | `03-implementacion-serial.tex` | Implementación serial y el generador de números aleatorios (del Reto 2) |
| 4 | `04-paralelizacion-mpi.tex` | **Análisis de las opciones de paralelización con MPI** |
| 5 | `05-implementacion-mpi.tex` | La implementación MPI y el protocolo de validación |
| 6 | `06-diseno-experimental.tex` | Diseño experimental y el clúster |
| 7 | `07-resultados.tex` | Resultados |
| 8 | `08-analisis.tex` | **Análisis de las causas de los resultados** |
| 9 | `09-conclusiones.tex` | Hallazgos, limitaciones y trabajo futuro |
| 10 | `10-referencias.tex` | Referencias |

## Código fuente

| Archivo | Contenido |
|---|---|
| `src/montecarlo_mpi.c` | Main MPI: `MPI_Init`, despacho de estrategias, modo de validación |
| `modules/pi_mpi.c` | Las tres estrategias: reparto de muestras, reducción y sincronización |
| `include/pi_mpi.h` | Interfaz del módulo: estrategias, resultado y estadísticos |
| `modules/pi_dartboard.c` | Kernel del dartboard, con la primitiva de flujo por índice |
| `modules/pi_buffon.c` | Kernel de Buffon, ídem |

## Scripts

| Script | Función |
|---|---|
| `experiments/medir_montecarlo_mpi.sh` | Barrido: valida los estimadores y mide con las tres estrategias |
| `experiments/plot_montecarlo_mpi.py` | Consolida el barrido y genera las tablas y las gráficas |
| `experiments/latex_mc_mpi.py` | Genera las tablas LaTeX a partir de los CSV |
| `experiments/cluster/run_cluster_mc.sh` | **Ejecución completa en el clúster** (un solo comando) |
| `experiments/cluster/README_mc.md` | Guía paso a paso para ejecutar en el clúster |

## Los datos

Hay dos conjuntos de mediciones, ambos con el mismo programa y la misma
matriz de configuraciones:

| Archivo | Contenido |
|---|---|
| `experiments/resultados/mc_mpi_raw.csv` | Barrido del clúster de AWS (626 corridas) |
| `experiments/resultados/mc_mpi_validacion.csv` | Validación de los estimadores, con las tres estrategias |
| `experiments/resultados/local/mc_mpi_raw.csv` | La misma matriz medida en el equipo local (379 corridas) |

**Importante.** El barrido del clúster se ejecutó íntegramente en la máquina
maestra: el archivo de máquinas no llegó a usarse porque la opción
`--hostfile` se pasaba dos veces, y `mpirun` no aborta cuando no encuentra
ese archivo, sino que lanza todos los procesos en la máquina local. Los
tiempos son válidos y consistentes, pero miden el caso en que los procesos
compiten por un único núcleo físico, no una ejecución repartida. La sección 6
del documento lo explica y la sección 8 desarrolla el modelo que da cuenta de
los números. Los scripts ya están corregidos y comprueban la distribución de
los procesos antes de cada barrido.

## Las tres estrategias de paralelización

Es el aporte central del reto. Con $N$ muestras y $P$ procesos:

| Estrategia | Qué hace cada proceso | Error | Tiempo |
|---|---|---|---|
| `reparto` | $N/P$ muestras con flujo propio; se suman los aciertos | $\sigma(N)$ | $\propto N/P$ |
| `replicar` | $N$ muestras cada uno con flujo propio; se promedian | $\sigma(N)/\sqrt{P}$ | $\propto N$ |
| `misma_semilla` | $N/P$ muestras **todas con el mismo flujo** | $\sqrt{P}\,\sigma(N)$ | $\propto N/P$ |

La tercera es un contraejemplo deliberado: el programa termina más rápido y no
aporta información nueva. El protocolo de validación tiene tres niveles
precisamente porque el z-score de la media no lo detecta.

## Regenerar las tablas del documento

Las tablas no tienen ni un número escrito a mano: se generan desde los CSV del
barrido. Para actualizarlas con datos nuevos:

```bash
python3 experiments/plot_montecarlo_mpi.py    # de los CSV a las tablas y figuras
python3 experiments/latex_mc_mpi.py            # de las tablas a los .tex del documento
cd HPCG1-Reto3-*/ && ./compilar.sh
```

## Recompilar

```bash
./compilar.sh && cp main.pdf "HPCG1-Reto3-JoseAlejandroQuinteroGahona-MeycolKleymQuinteroCastaño-MaríaAngélicaAlvarezGiraldo.pdf"
```

## Figuras

| Archivo | Origen |
|---|---|
| `mc_mpi_speedup.png` | `experiments/plot_montecarlo_mpi.py` (clúster) |
| `mc_mpi_comunicacion.png` | `experiments/plot_montecarlo_mpi.py` (clúster) |
| `mc_mpi_precision.png` | `experiments/plot_montecarlo_mpi.py` (clúster) |
| `mc_mpi_speedup_local.png` | ídem, con la medición del equipo local |

## Video

El guion de la presentación de 10 minutos, repartido entre los tres
integrantes, está en `guion-video.md`.
