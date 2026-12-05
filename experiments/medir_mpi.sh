#!/bin/bash
# medir_mpi.sh
# Barrido de desempenho de la multiplicacion de matrices con MPI en una
# arquitectura de memoria DISTRIBUIDA.
#
# Para cada cantidad de procesos P se corre el binario y se registra el tiempo
# total de la fase paralela, desglosado en sus cuatro etapas (distribucion,
# difusion, calculo local y recoleccion) mas los bytes que viajan por la red.
#
# Antes de medir se valida que la matriz C que produce el programa MPI sea
# IDENTICA a la de la implementacion de referencia secuencial. Si la
# validacion falla, no se mide nada.
#
# El script se puede usar tanto en un equipo local (con mpirun) como en el
# cluster, donde se apoya en experiments/cluster/run_cluster.sh.
#
# Variables de entorno:
#   MPIRUN     comando para lanzar (por defecto: mpirun o mpirun.openmpi)
#   N_VALORES  tamanos de matriz
#   T_VALORES  cantidades de procesos
#   REPS       repeticiones por configuracion
#   SEMILLA    semilla base
#   HOSTFILE   archivo de maquinas (opcional, para el cluster)

set -e
export LC_ALL=C
export LANG=C

RAIZ=$(cd "$(dirname "$0")/.." && pwd)
cd "$RAIZ"

N_VALORES=${N_VALORES:-"500 1000 2000 4000"}
T_VALORES=${T_VALORES:-"1 2 4 8"}
REPS=${REPS:-5}
SEMILLA=${SEMILLA:-42}
N_EVAL=${N_EVAL:-10}

SALIDA="$RAIZ/experiments/resultados"
# El script de cluster puede dejar el binario en otra ruta (por ejemplo, en
# el home) si no se pudo crear el directorio del repositorio en los
# trabajadores; en ese caso el path viene en BIN_OVERRIDE.
BIN=${BIN_OVERRIDE:-"$RAIZ/bin/matriz_mpi"}
RAW="$SALIDA/mpi_raw.csv"
VALID="$SALIDA/mpi_validacion.csv"
HOSTFILE=${HOSTFILE:-}

mkdir -p "$SALIDA" bin

# --- Detectar el compilador y el lanzador de MPI ---
# En Ubuntu 24.04 conviven MPICH (mpicc) y Open MPI (mpicc.openmpi). La guia
# del cluster advierte que hay que usar SIEMPRE el de Open MPI, porque con
# MPICH los procesos no se reconocen entre si. Por eso se detectan ambos.
if [ -z "$MPICC" ]; then
    if command -v mpicc.openmpi >/dev/null 2>&1; then
        MPICC=mpicc.openmpi
    elif command -v mpicc >/dev/null 2>&1; then
        MPICC=mpicc
    else
        echo "ERROR: no se encontro mpicc ni mpicc.openmpi en el PATH."
        echo "       Instala Open MPI o agrega su bin/ al PATH."
        exit 1
    fi
fi

if [ -z "$MPIRUN" ]; then
    if command -v mpirun.openmpi >/dev/null 2>&1; then
        MPIRUN=mpirun.openmpi
    elif command -v mpirun >/dev/null 2>&1; then
        MPIRUN=mpirun
    else
        echo "ERROR: no se encontro mpirun ni mpirun.openmpi en el PATH."
        exit 1
    fi
fi

# Opciones extra del lanzador (para el cluster se pasan por la variable MPIRUN).
MPIRUN_OPTS=${MPIRUN_OPTS:-}
if [ -n "$HOSTFILE" ]; then
    # Nunca pasar --hostfile dos veces: Open MPI junta los dos valores con
    # una coma y trata la cadena entera como un unico archivo, que no
    # existe. Ante ese fallo mpirun NO aborta: sigue y lanza todos los
    # procesos en la maquina local, y el speedup medido deja de ser de
    # memoria distribuida sin que nada lo indique.
    case "$MPIRUN_OPTS" in
        *--hostfile*) ;;
        *) MPIRUN_OPTS="$MPIRUN_OPTS --hostfile $HOSTFILE" ;;
    esac
fi

echo "================================================================"
echo "MEDICION MPI - multiplicacion de matrices en memoria distribuida"
echo "================================================================"
echo "Compilador  : $MPICC"
echo "Lanzador    : $MPIRUN $MPIRUN_OPTS"
echo "N           : $N_VALORES"
echo "P           : $T_VALORES"
echo "Repeticiones: $REPS"
echo ""

# --- [1/4] Compilacion ---
echo "[1/4] Compilando $BIN..."
$MPICC -Wall -O2 -Iinclude \
    src/matriz_mpi.c modules/tiempo_mult_mpi.c modules/memoria.c modules/llenado.c \
    -o $BIN
echo "      OK"
echo ""

# --- [2/4] Validacion de correctitud ---
# La matriz C que produce el programa MPI debe ser identica, elemento a
# elemento, a la de la implementacion de referencia secuencial.
echo "[2/4] Validando correctitud contra verify_ref (N=$N_EVAL)..."
if [ ! -f experiments/verify_ref ]; then
    ${CC:-gcc} -Wall -O2 -Iinclude experiments/verify_ref.c -o experiments/verify_ref
fi
./experiments/verify_ref $N_EVAL $SEMILLA normal > /tmp/ref_mpi.txt

echo "P,N_EVAL,validado" > "$VALID"
validacion_ok=1
for P in $T_VALORES; do
    $MPIRUN $MPIRUN_OPTS -np $P "$BIN" $N_EVAL 9 $SEMILLA 2>/dev/null \
        | grep -E "^[0-9]" | sed 's/[[:space:]]*$//' > /tmp/mpi_out.txt
    grep -E "^[0-9]" /tmp/ref_mpi.txt | sed 's/[[:space:]]*$//' > /tmp/ref_mpi_limpio.txt
    if [ -s /tmp/mpi_out.txt ] && diff -q /tmp/ref_mpi_limpio.txt /tmp/mpi_out.txt >/dev/null; then
        echo "$P,$N_EVAL,OK" >> "$VALID"
        echo "      P=$P -> matriz C identica a la referencia"
    else
        echo "$P,$N_EVAL,FALLO" >> "$VALID"
        echo "      P=$P -> FALLO: la matriz C no coincide"
        validacion_ok=0
    fi
done

if [ "$validacion_ok" != "1" ]; then
    echo ""
    echo "ERROR: la validacion fallo. No se miden tiempos."
    exit 1
fi
echo "      Validacion correcta en todas las configuraciones."
echo ""

# --- [3/4] Barrido de desempeno ---
echo "[3/4] Barrido de desempeno..."
echo "P,N,run,t_total,t_scatter,t_bcast,t_compute,t_gather,t_comm,bytes,pi_est,checksum" > "$RAW"

for P in $T_VALORES; do
    for N in $N_VALORES; do
        for rep in $(seq 1 $REPS); do
            salida=$($MPIRUN $MPIRUN_OPTS -np $P "$BIN" "$N" 9 "$SEMILLA" 2>/dev/null)
            get() { echo "$salida" | grep "$1=" | cut -d= -f2; }
            echo "$P,$N,$rep,$(get MPI_T_TOTAL),$(get MPI_T_SCATTER),$(get MPI_T_BCAST),$(get MPI_T_COMPUTE),$(get MPI_T_GATHER),$(get MPI_T_COMM),$(get MPI_BYTES),$(get MPI_CHECKSUM)" >> "$RAW"
        done
        best=$(awk -F, -v p=$P -v n=$N '$1==p && $2==n { if (m=="" || $4<m) m=$4 } END {print m}' "$RAW")
        printf "      P=%-3s N=%-5s  mejor tiempo total: %s s\n" "$P" "$N" "${best:-n/d}"
    done
done
echo "      $(wc -l < "$RAW") lineas en $RAW"
echo ""

# --- [4/4] Consolidados ---
echo "[4/4] Generando tablas y graficas..."
python3 experiments/plot_mpi.py

echo ""
echo "=============================================="
echo "MEDICION MPI COMPLETA"
echo "=============================================="
echo "  $RAW"
echo "  $VALID"
echo "  $SALIDA/mpi_speedup.csv"
echo "  $SALIDA/mpi_tiempos_etapas.csv"
echo "  $SALIDA/mpi_speedup.png"
echo "  $SALIDA/mpi_etapas.png"
echo "=============================================="
