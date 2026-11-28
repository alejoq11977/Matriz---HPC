# Documento LaTeX — Caso de Estudio 3 (HPC)

Multiplicación de matrices en una **arquitectura de memoria distribuida** con
MPI, sobre el cluster de AWS.

## Estructura

```
.
├── main.tex              # archivo principal
├── portada.tex           # página de título
├── secciones/            # 8 secciones
├── figuras/              # gráficas de resultados
├── bibliografia.bib      # referencias BibTeX
├── compilar.sh           # script de compilación
└── main.pdf              # PDF generado
```

## Secciones

| # | Archivo | Contenido |
|---|---|---|
| 1 | `01-introduccion.tex` | Qué se hizo y objetivos |
| 2 | `02-algoritmos.tex` | El kernel y la partición de filas, coste de la comunicación |
| 3 | `03-mpi.tex` | Las tres colectivas, la implementación y la instrumentación |
| 4 | `04-diseno-experimental.tex` | El cluster, variables y protocolo |
| 5 | `05-resultados.tex` | Validación, desempeño y desglose por etapa |
| 6 | `06-analisis.tex` | Análisis de las causas del resultado |
| 7 | `07-conclusiones.tex` | Logros, hallazgos, limitaciones y trabajo futuro |
| 8 | `08-referencias.tex` | Referencias |

## Código fuente

| Archivo | Contenido |
|---|---|
| `src/matriz_mpi.c` | Main MPI: Init, Scatterv, Bcast, Gather y la instrumentación |
| `modules/tiempo_mult_mpi.c` | Kernel local: el mismo triple bucle, sobre las filas del proceso |
| `include/tiempo_mult_mpi.h` | Interfaz del kernel |

## Scripts

| Script | Función |
|---|---|
| `experiments/medir_mpi.sh` | Barrido local: valida correctitud y mide con las colectivas |
| `experiments/plot_mpi.py` | Consolida el barrido y genera las tablas y gráficas |
| `experiments/cluster/run_cluster.sh` | **Ejecución completa en el cluster** (un solo comando) |
| `experiments/cluster/README.md` | Guía paso a paso para ejecutar en el cluster |

## Datos del barrido

El barrido ya se ejecutó en el cluster de AWS Academy y sus datos están
versionados en el repositorio:

| Archivo | Contenido |
|---|---|
| `experiments/resultados/mpi_raw.csv` | Corridas en crudo del barrido principal (2 repeticiones por configuración) |
| `experiments/resultados/mpi_validacion.csv` | Test de correctitud por cantidad de procesos |
| `experiments/resultados/mpi_speedup.csv` | Speedup de cada P frente a P=1 |
| `experiments/resultados/mpi_tiempos_etapas.csv` | Desglose scatter / bcast / compute / gather |
| `experiments/resultados/mpi_raw_corrida2.csv` | Segunda ejecución del barrido, degradada (ver abajo) |

**El paquete de resultados mezcla dos ejecuciones.** Las tablas y las gráficas
provenían de la primera ejecución, pero el `mpi_raw.csv` del tarball entregado
correspondía a una segunda ejecución, con las instancias ya sin crédito de
cómputo (hasta 17.8× más lenta, con el degradamiento concentrado en el
cómputo y no en la comunicación). Para dejar el paquete coherente se restauró
el `mpi_raw.csv` de la primera ejecución —el que reproduce exactamente las
tablas y las gráficas versionadas— y la segunda ejecución quedó aparte, en
`mpi_raw_corrida2.csv`, donde se usa en la sección de variabilidad para
documentar las limitaciones del entorno de medición.

## Estado

- [x] Barrido ejecutado en el cluster, con validación de correctitud
- [x] Tablas de resultados y figuras con los datos medidos
- [x] Análisis y conclusiones con los números y las causas identificadas
- [x] Documento recompilado
- [ ] Repetir el barrido con más repeticiones y con `N = 4000`, si se requiere

## Recompilar

```bash
./compilar.sh && cp main.pdf "HPCG1-CE03-JoseAlejandroQuinteroGahona-MeycolKleymQuinteroCastaño_MaríaAngélicaAlvarezGiraldo.pdf"
```

## Figuras

| Archivo | Origen |
|---|---|
| `mpi_speedup.png` | `experiments/resultados/mpi_speedup.png` |
| `mpi_etapas.png` | `experiments/resultados/mpi_etapas.png` |
