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
| `mc_mpi_speedup.png` | `experiments/plot_montecarlo_mpi.py` |
| `mc_mpi_comunicacion.png` | `experiments/plot_montecarlo_mpi.py` |
| `mc_mpi_precision.png` | `experiments/plot_montecarlo_mpi.py` |

## Video

El guion de la presentación de 10 minutos, repartido entre los tres
integrantes, está en `guion-video.md`.
