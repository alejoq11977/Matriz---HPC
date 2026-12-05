#!/bin/bash
# run_cluster_mc.sh
# Script de ejecucion del Reto 3 (Monte Carlo con MPI) en el cluster de AWS.
#
# Hace TODO lo necesario, en un solo comando:
#   1. Detecta el compilador y el lanzador de MPI disponibles.
#   2. Compila el programa.
#   3. Genera el archivo de maquinas (hostfile).
#   4. Copia el binario a los trabajadores.
#   5. Corre el barrido (validando los estimadores primero).
#   6. Genera las tablas y las graficas.
#   7. Muestra como bajar los resultados.
#
# Uso (desde el home del usuario 'cluster' en la maquina head):
#   bash experiments/cluster/run_cluster_mc.sh
#
# Variables de entorno (opcionales):
#   MAQUINAS      maquinas del hostfile (por defecto: wn1 wn2 wn3)
#   SLOTS         procesos por maquina  (por defecto: 3)
#   N_VALORES     tamanos de matriz    (por defecto: 500 1000 2000 4000)
#   P_VALORES     cantidades de procesos (por defecto: 1 2 3 4 6 8 9)
#   REPS          repeticiones de la estrategia reparto (por defecto: 10)
#   REPS_REP      repeticiones de la estrategia replicar (por defecto: 5)

set -e
export LC_ALL=C
export LANG=C

RAIZ=$(cd "$(dirname "$0")/../.." && pwd)
cd "$RAIZ"

MAQUINAS=${MAQUINAS:-"wn1 wn2 wn3"}
SLOTS=${SLOTS:-3}
N_VALORES=${N_VALORES:-"10000000 100000000 1000000000"}
P_VALORES=${P_VALORES:-"1 2 3 4 6 8 9"}
REPS=${REPS:-10}
REPS_REP=${REPS_REP:-5}

SALIDA="$RAIZ/experiments/resultados"
BIN="$RAIZ/bin/montecarlo_mpi"
HOSTFILE="$RAIZ/hosts"

mkdir -p "$SALIDA" bin

echo "================================================================"
echo "RETO 3 (MPI) - Monte Carlo para pi en el cluster"
echo "================================================================"
echo "Maquinas   : $MAQUINAS"
echo "Slots/nodo : $SLOTS"
echo "N          : $N_VALORES"
echo "P          : $P_VALORES"
echo "Repeticiones: reparto=$REPS replicar=$REPS_REP"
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
$MPICC -Wall -Wextra -O2 -Iinclude \
    src/montecarlo_mpi.c modules/pi_mpi.c modules/pi_common.c \
    modules/pi_dartboard.c modules/pi_buffon.c modules/rng.c \
    -o "$BIN" -lm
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
# El binario tiene que existir CON LA MISMA RUTA ABSOLUTA en todas las
# maquinas: cuando mpirun lanza un proceso en un nodo remoto busca el
# ejecutable en esa misma ruta, y si no lo encuentra aborta con
# "prterun was unable to launch the specified application".
# Por eso no basta con copiarlo al home del trabajador: hay que crear
# tambien el directorio en el trabajador y copiarlo ahi.
echo "[4/6] Copiando el binario a los trabajadores..."
COPIA_OK=1
for m in $MAQUINAS; do
    echo "      -> $m"
    ssh -q "$m" "mkdir -p '$(dirname "$BIN")'" 2>/dev/null || COPIA_OK=0
    scp -q "$BIN" "$m:$BIN" 2>/dev/null || COPIA_OK=0
done

if [ "$COPIA_OK" != "1" ]; then
    # Respaldo: usar el home del usuario, que es el mismo en todas las
    # maquinas del cluster, y lanzar el binario desde ahi.
    echo "      No se pudo dejar el binario en la misma ruta en todas las maquinas."
    echo "      Se usara el home del usuario: $HOME/montecarlo_mpi"
    BIN="$HOME/montecarlo_mpi"
    cp -f "$RAIZ/bin/montecarlo_mpi" "$BIN"
    for m in $MAQUINAS; do
        scp -q "$BIN" "$m:$BIN" || {
            echo "      ERROR: no se pudo copiar a $m."
            echo "      Revisa que las claves SSH esten copiadas (paso 6 de la guia)."
            exit 1
        }
    done
fi
export BIN_OVERRIDE="$BIN"
echo "      OK (ruta $BIN en todas las maquinas)"
echo ""

# --- [4b/6] Comprobacion previa ---
# Antes de lanzar un barrido de media hora, se comprueba que el binario se
# pueda ejecutar en mas de una maquina. Esto detecta en segundos el problema
# mas probable: que el ejecutable no exista en los trabajadores.
echo "[4b/6] Comprobacion previa (2 procesos)..."
if ! $MPIRUN $MPIRUN_OPTS -np 2 "$BIN" dartboard 1000 reparto > /tmp/mc_preflight.txt 2>&1; then
    echo ""
    echo "ERROR: el binario no se pudo ejecutar en todas las maquinas."
    echo "       Salida de mpirun:"
    sed 's/^/       /' /tmp/mc_preflight.txt
    echo ""
    echo "       Lo mas probable es que el ejecutable no exista con la misma"
    echo "       ruta en los trabajadores. Revisa que el paso 4 los copio."
    exit 1
fi
echo "      OK"
echo ""

# Comprobacion de que los procesos se reparten entre las maquinas. Sin esto,
# un hostfile que no se este usando pasa desapercibido: mpirun no aborta,
# lanza todos los procesos en la maquina local y el speedup que se mide es de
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
    echo "       lanza todos los procesos en el head. En ese caso el speedup"
    echo "       medido no es de memoria distribuida."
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
export N_VALORES P_VALORES REPS REPS_REP
export HOSTFILE="$HOSTFILE"
bash experiments/medir_montecarlo_mpi.sh
echo ""

# --- [6/6] Resultado ---
echo "[6/6] Resultado"
echo "--------------------------------------------------------------"
echo "Archivos generados en el head (en el home del usuario):"
echo "  experiments/resultados/mc_mpi_raw.csv"
echo "  experiments/resultados/mc_mpi_validacion.csv"
echo "  experiments/resultados/mc_mpi_speedup.csv"
echo "  experiments/resultados/mc_mpi_eficiencia.csv"
echo "  experiments/resultados/mc_mpi_precision.csv"
echo "  experiments/resultados/mc_mpi_speedup.png"
echo "  experiments/resultados/mc_mpi_comunicacion.png"
echo "  experiments/resultados/mc_mpi_precision.png"
echo "--------------------------------------------------------------"
echo ""
echo "Para bajar los resultados a tu equipo, desde tu PC:"
echo ""
echo "  # 1. En el head, empuja todo a un archivo:"
echo "  tar czf ~/mc_mpi_resultados.tar.gz experiments/resultados/mc_mpi_*.csv experiments/resultados/mc_mpi_*.png"
echo ""
echo "  # 2. En tu PC, bajalo con pscp (PuTTY) o scp:"
echo "  pscp -r <usuario>@<IP_PUBLICA_HEAD>:/home/<usuario>/mc_mpi_resultados.tar.gz ."
echo "  #    (con scp:  scp <usuario>@<IP_PUBLICA_HEAD>:/home/<usuario>/mc_mpi_resultados.tar.gz .)"
echo ""
echo "  # 3. Descomprime:"
echo "  tar xzf mc_mpi_resultados.tar.gz"
echo ""
echo "No olvides detener las instancias al terminar (Detener, no Terminar)"
echo "para no gastar los creditos del laboratorio."
