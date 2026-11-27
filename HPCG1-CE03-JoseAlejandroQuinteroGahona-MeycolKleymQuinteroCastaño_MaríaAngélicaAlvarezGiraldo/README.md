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

## Antes de entregar

1. **Correr el barrido en el cluster.** La guía está en
   `experiments/cluster/README.md`. En resumen:

   ```bash
   # en el head, como usuario cluster:
   cd ~/Matriz---HPC     # o clonar el repo
   bash experiments/cluster/run_cluster.sh
   ```

2. **Bajar los resultados** al equipo principal (el script imprime los comandos
   exactos al terminar).

3. **Rellenar** las tablas de `secciones/05-resultados.tex` con los datos del
   barrido: la de validación, la de desempeño y la de desglose por etapa.

4. **Regenerar las figuras** copiándolas de `experiments/resultados/`:
   ```
   mpi_speedup.png   mpi_etapas.png
   ```

5. **Completar el análisis** de `secciones/06-analisis.tex` con los números
   medidos y las conclusiones de `secciones/07-conclusiones.tex`.

6. **Recompilar**:
   ```bash
   ./compilar.sh && cp main.pdf "HPCG1-CE03-JoseAlejandroQuinteroGahona-MeycolKleymQuinteroCastaño_MaríaAngélicaAlvarezGiraldo.pdf"
   ```

## Figuras

| Archivo | Origen |
|---|---|
| `mpi_speedup.png` | `experiments/resultados/mpi_speedup.png` |
| `mpi_etapas.png` | `experiments/resultados/mpi_etapas.png` |
