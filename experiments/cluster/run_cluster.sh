#!/bin/bash
# run_cluster.sh
# Script de ejecucion del Caso de Estudio 3 (MPI) en el cluster de AWS.
#
# Hace TODO lo necesario, en un solo comando:
#   1. Detecta el compilador y el lanzador de MPI disponibles.
#   2. Compila el programa.
#   3. Genera el archivo de maquinas (hostfile).
#   4. Copia el binario a los trabajadores.
#   5. Corre el barrido de desempeno (validando correctitud primero).
#   6. Genera las tablas y las graficas.
#   7. Muestra como bajar los resultados.
#
# Uso (desde el home del usuario 'cluster' en la maquina head):
#   bash experiments/cluster/run_cluster.sh
#
# Variables de entorno (opcionales):
#   MAQUINAS      maquinas del hostfile (por defecto: wn1 wn2 wn3)
#   SLOTS         procesos por maquina  (por defecto: 3)
#   N_VALORES     tamanos de matriz    (por defecto: 500 1000 2000 4000)
#   T_VALORES     cantidades de procesos (por defecto: 1 2 4 8)
#   REPS          repeticiones          (por defecto: 5)

set -e
export LC_ALL=C
export LANG=C

RAIZ=$(cd "$(dirname "$0")/../.." && pwd)
cd "$RAIZ"

MAQUINAS=${MAQUINAS:-"wn1 wn2 wn3"}
SLOTS=${SLOTS:-3}
N_VALORES=${N_VALORES:-"500 1000 2000 4000"}
T_VALORES=${T_VALORES:-"1 2 4 8"}
REPS=${REPS:-5}
N_EVAL=${N_EVAL:-10}
SEMILLA=${SEMILLA:-42}

SALIDA="$RAIZ/experiments/resultados"
BIN="$RAIZ/bin/matriz_mpi"
HOSTFILE="$RAIZ/hosts"

mkdir -p "$SALIDA" bin

echo "================================================================"
echo "CASO DE ESTUDIO 3 (MPI) - ejecucion en el cluster"
echo "================================================================"
echo "Maquinas   : $MAQUINAS"
echo "Slots/nodo : $SLOTS"
echo "N          : $N_VALORES"
echo "P          : $T_VALORES"
echo "Repeticiones: $REPS"
echo ""

# --- [1/6] Detectar MPI ---
# En Ubuntu 24.04 conviven MPICH (mpicc) y Open MPI (mpicc.openmpi). La
# guia del cluster advierte que hay que usar SIEMPRE el de Open MPI: con
# MPICH los procesos no se reconocen entre si y todos dicen "proceso 0 de 1".
if [ -z "$MPICC" ]; then
    if command -v mpicc.openmpi >/dev/null 2>&1; then
        MPICC=mpicc.openmpi
    elif command -v mpicc >/dev/null 2>&1; then
        MPICC=mpicc
    else
        echo "ERROR: no hay MPI instalado en esta maquina."
        echo "       Instala Open MPI en el head y en los trabajadores:"
        echo "         sudo apt install -y openmpi-bin libopenmpi-dev"
        exit 1
    fi
fi

if [ -z "$MPIRUN" ]; then
    if command -v mpirun.openmpi >/dev/null 2>&1; then
        MPIRUN=mpirun.openmpi
    elif command -v mpirun >/dev/null 2>&1; then
        MPIRUN=mpirun
    else
        echo "ERROR: no hay mpirun en el PATH."
        exit 1
    fi
fi

echo "[1/6] Compilador : $MPICC"
echo "      Lanzador   : $MPIRUN"

# Comprobacion de que el MPI es de Open MPI y no de MPICH.
if "$MPIRUN" --version 2>&1 | grep -qi "Open MPI"; then
    echo "      Implementacion: Open MPI (correcta)"
else
    echo "      AVISO: el lanzador no parece ser de Open MPI."
    echo "      Si todos los procesos dicen 'proceso 0 de 1', instale Open MPI."
fi
echo ""

# --- [2/6] Compilar ---
echo "[2/6] Compilando el programa MPI..."
$MPICC -Wall -O2 -Iinclude \
    src/matriz_mpi.c modules/tiempo_mult_mpi.c modules/memoria.c modules/llenado.c \
    -o "$BIN"
echo "      OK -> $BIN"
echo ""

# --- [3/6] Hostfile ---
echo "[3/6] Generando el archivo de maquinas..."
: > "$HOSTFILE"
for m in $MAQUINAS; do
    echo "$m slots=$SLOTS" >> "$HOSTFILE"
done
cat "$HOSTFILE"
echo ""

# --- [4/6] Copiar el binario a los trabajadores ---
echo "[4/6] Copiando el binario a los trabajadores..."
# El binario tiene que existir CON LA MISMA RUTA ABSOLUTA en todas las
# maquinas: cuando mpirun lanza un proceso en un nodo remoto busca el
# ejecutable en esa misma ruta, y si no lo encuentra aborta con
# "prterun was unable to launch the specified application".
COPIA_OK=1
for m in $MAQUINAS; do
    echo "      -> $m"
    ssh -q "$m" "mkdir -p '$(dirname "$BIN")'" 2>/dev/null || COPIA_OK=0
    scp -q "$BIN" "$m:$BIN" 2>/dev/null || COPIA_OK=0
done

if [ "$COPIA_OK" != "1" ]; then
    echo "      No se pudo dejar el binario en la misma ruta en todas las maquinas."
    echo "      Se usara el home del usuario: $HOME/matriz_mpi"
    BIN="$HOME/matriz_mpi"
    cp -f "$RAIZ/bin/matriz_mpi" "$BIN"
    for m in $MAQUINAS; do
        scp -q "$BIN" "$m:$BIN" || {
            echo "      ERROR: no se pudo copiar a $m."
            echo "      Revisa que las claves SSH esten copiadas (passo 6 de la guia)."
            exit 1
        }
    done
fi
export BIN_OVERRIDE="$BIN"
echo "      OK (ruta $BIN en todas las maquinas)"
echo ""

# --- [4b/6] Comprobacion previa ---
echo "[4b/6] Comprobacion previa (2 procesos)..."
if ! $MPIRUN $MPIRUN_OPTS -np 2 "$BIN" 100 9 42 > /tmp/mpi_preflight.txt 2>&1; then
    echo ""
    echo "ERROR: el binario no se pudo ejecutar en todas las maquinas."
    echo "       Salida de mpirun:"
    sed 's/^/       /' /tmp/mpi_preflight.txt
    exit 1
fi
echo "      OK"
echo ""

# Comprobacion de que los procesos se reparten entre las maquinas. Sin esto,
# un hostfile que no se este usando pasa desapercibido: mpirun no aborta,
# lanza todos los procesos en la maquina local y el speedup medido es de
# memoria compartida, no distribuida.
EXPECTADAS=$(echo $MAQUINAS | wc -w)
SLOTS_TOTAL=$((SLOTS * EXPECTADAS))
NP_CHECK=$SLOTS_TOTAL
[ "$NP_CHECK" -gt 9 ] && NP_CHECK=9
OBTENIDAS=$($MPIRUN $MPIRUN_OPTS -np $NP_CHECK "$BIN" nodos 2>/dev/null | grep '^NODOS=' | cut -d= -f2)
if [ -z "$OBTENIDAS" ] || [ "$OBTENIDAS" -lt 2 ]; then
    echo ""
    echo "ERROR: los procesos NO se repartieron entre las maquinas."
    echo "       Con $NP_CHECK procesos se detectaron ${OBTENIDAS:-0} maquinas distintas"
    echo "       (se esperaban $EXPECTADAS)."
    echo ""
    echo "       El archivo de maquinas no se esta usando. La causa habitual es"
    echo "       pasar la opcion --hostfile dos veces: Open MPI junta los dos"
    echo "       valores con una coma, no encuentra ese archivo y, sin avisar,"
    echo "       lanza todos los procesos en el head."
    exit 1
fi
if [ "$OBTENIDAS" -lt "$EXPECTADAS" ]; then
    echo "      AVISO: $NP_CHECK procesos sobre $OBTENIDAS maquinas (se esperaban $EXPECTADAS)."
else
    echo "      $NP_CHECK procesos repartidos en $OBTENIDAS maquinas: OK"
fi
echo ""

# --- [5/6] Barrido ---
echo "[5/6] Corriendo el barrido de desempeno..."
export MPIRUN="$MPIRUN"
export MPIRUN_OPTS="--hostfile $HOSTFILE"
export N_VALORES T_VALORES REPS SEMILLA N_EVAL
export HOSTFILE="$HOSTFILE"
bash experiments/medir_mpi.sh
echo ""

# --- [6/6] Resultado ---
echo "[6/6] Resultado"
echo "--------------------------------------------------------------"
echo "Archivos generados en el head (en el home del usuario):"
echo "  experiments/resultados/mpi_raw.csv"
echo "  experiments/resultados/mpi_validacion.csv"
echo "  experiments/resultados/mpi_speedup.csv"
echo "  experiments/resultados/mpi_tiempos_etapas.csv"
echo "  experiments/resultados/mpi_speedup.png"
echo "  experiments/resultados/mpi_etapas.png"
echo "--------------------------------------------------------------"
echo ""
echo "Para bajar los resultados a tu equipo, desde tu PC:"
echo ""
echo "  # 1. En el head, empuja todo a un archivo:"
echo "  tar czf ~/mpi_resultados.tar.gz experiments/resultados/mpi_*.csv experiments/resultados/mpi_*.png"
echo ""
echo "  # 2. En tu PC, bajalo con pscp (PuTTY) o scp:"
echo "  pscp -r <usuario>@<IP_PUBLICA_HEAD>:/home/<usuario>/mpi_resultados.tar.gz ."
echo "  #    (con scp:  scp <usuario>@<IP_PUBLICA_HEAD>:/home/<usuario>/mpi_resultados.tar.gz .)"
echo ""
echo "  # 3. Descomprime:"
echo "  tar xzf mpi_resultados.tar.gz"
echo ""
echo "No olvides detener las instancias al terminar (Detener, no Terminar)"
echo "para no gastar los creditos del laboratorio."
