#!/bin/bash
# medir_montecarlo_mpi.sh
# Barrido de desempenho de los dos algoritmos de Monte Carlo para estimar pi
# (dartboard y agujas de Buffon) paralelizados con MPI.
#
# A diferencia del barrido del Reto 2 (que usaba hilos OpenMP sobre una sola
# maquina), aqui los procesos se reparten entre las maquinas del cluster y las
# estimaciones parciales se combinan con una operacion colectiva.
#
# El script mide las tres estrategias de paralelizacion comparadas en el
# analisis:
#   reparto        las N muestras se reparten entre los P procesos
#   replicar       cada proceso hace las N muestras y se promedian
#   misma_semilla  contraejemplo: todos los procesos usan el mismo flujo
#
# Antes de medir valida que los estimadores sean correctos y que los flujos
# aleatorios de cada proceso sean independientes. Si la validacion de una
# estrategia legitima falla, el script aborta y no registra ningun tiempo.
#
# El script se puede usar tanto en un equipo local (con mpirun) como en el
# cluster, donde se apoya en experiments/cluster/run_cluster_mc.sh.
#
# Variables de entorno:
#   MPIRUN     comando para lanzar (por defecto: mpirun o mpirun.openmpi)
#   MPIRUN_OPTS  opciones extra del lanzador (--hostfile, --oversubscribe...)
#   HOSTFILE   archivo de maquinas (opcional, para el cluster)
#   N_VALORES  tamanos de muestra
#   P_VALORES  cantidades de procesos
#   REPS       repeticiones por configuracion de la estrategia reparto
#   REPS_REP   repeticiones por configuracion de la estrategia replicar
#   SEMILLA    semilla base

set -e
export LC_ALL=C
export LANG=C

RAIZ=$(cd "$(dirname "$0")/.." && pwd)
cd "$RAIZ"

N_VALORES=${N_VALORES:-"10000000 100000000 1000000000"}
P_VALORES=${P_VALORES:-"1 2 3 4 6 8 9"}
REPS=${REPS:-10}
REPS_REP=${REPS_REP:-5}
REPS_CTRL=${REPS_CTRL:-5}
SEMILLA=${SEMILLA:-42}
N_VAL=${N_VAL:-10000000}
REPS_VAL=${REPS_VAL:-50}

# El directorio de salida se puede cambiar para no pisar los resultados
# de otra corrida (por ejemplo, una local y otra del cluster).
SALIDA=${MC_SALIDA:-$RAIZ/experiments/resultados}
# El script de cluster puede dejar el binario en otra ruta (por ejemplo, en
# el home) si no se pudo crear el directorio del repositorio en los
# trabajadores; en ese caso el path viene en BIN_OVERRIDE.
BIN=${BIN_OVERRIDE:-"$RAIZ/bin/montecarlo_mpi"}
RAW="$SALIDA/mc_mpi_raw.csv"
VALID="$SALIDA/mc_mpi_validacion.csv"
HOSTFILE=${HOSTFILE:-}

ALGORITMOS=${ALGORITMOS:-"dartboard buffon"}
ESTRATEGIAS=${ESTRATEGIAS:-"reparto replicar"}

mkdir -p "$SALIDA" bin

# --- Detectar el compilador y el lanzador de MPI ---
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

MPIRUN_OPTS=${MPIRUN_OPTS:-}
if [ -n "$HOSTFILE" ]; then
    # Nunca pasar --hostfile dos veces: Open MPI junta los dos valores con
    # una coma y trata la cadena entera como un unico archivo, que no
    # existe. Ante ese fallo mpirun NO aborta: sigue y lanza todos los
    # procesos en la maquina local, y el speedup que se mide deja de ser de
    # memoria distribuida sin que nada lo indique.
    case "$MPIRUN_OPTS" in
        *--hostfile*) ;;
        *) MPIRUN_OPTS="$MPIRUN_OPTS --hostfile $HOSTFILE" ;;
    esac
fi

echo "================================================================"
echo "MEDICION MPI - Monte Carlo para pi en memoria distribuida"
echo "================================================================"
echo "Compilador   : $MPICC"
echo "Lanzador     : $MPIRUN $MPIRUN_OPTS"
echo "N            : $N_VALORES"
echo "P            : $P_VALORES"
echo "Repeticiones: reparto=$REPS replicar=$REPS_REP control=$REPS_CTRL"
echo ""

# --- [1/5] Compilacion ---
echo "[1/5] Compilando $BIN..."
$MPICC -Wall -Wextra -O2 -Iinclude \
    src/montecarlo_mpi.c modules/pi_mpi.c modules/pi_common.c \
    modules/pi_dartboard.c modules/pi_buffon.c modules/rng.c \
    -o "$BIN" -lm
echo "      OK"
echo ""

# --- [2/5] Validacion de correctitud ---
echo "[2/5] Validando estimadores (N=$N_VAL, $REPS_VAL repeticiones)..."
echo "P,N,algoritmo,estrategia,pi_media,desv,sigma_nominal,ratio_desv,ratio_ranks,z_media,z_rank_max,valido" > "$VALID"

validacion_ok=1
for alg in $ALGORITMOS; do
    for est in reparto replicar; do
        if ! salida=$($MPIRUN $MPIRUN_OPTS -np 4 "$BIN" validar "$alg" "$N_VAL" "$est" "$REPS_VAL" "$SEMILLA" 2>/tmp/mc_mpi_err.txt); then
            echo ""
            echo "ERROR: fallo la validacion de $alg/$est."
            echo "       Salida de mpirun:"
            sed 's/^/       /' /tmp/mc_mpi_err.txt
            echo ""
            echo "       Si el mensaje es 'prterun was unable to launch the specified"
            echo "       application', el ejecutable no existe con la misma ruta en"
            echo "       todas las maquinas."
            exit 1
        fi
        get() { echo "$salida" | grep "^$1=" | cut -d= -f2; }
        z_media=$(get Z_MEDIA)
        ratio_desv=$(get RATIO_DESV)
        ratio_ranks=$(get RATIO_RANKS)
        z_rank=$(get Z_RANK_MAX)
        valido=$(get VALIDO)
        pi_media=$(get PI_EST_MEDIA)
        desv=$(get PI_EST_DESV)
        sigma_n=$(get SIGMA_NOMINAL)
        echo "      $alg/$est: media=$pi_media desv=$desv z=$z_media ratio_desv=$ratio_desv ratio_ranks=$ratio_ranks -> $([ "$valido" = "1" ] && echo VALIDO || echo FALLO)"
        echo "4,$N_VAL,$alg,$est,$pi_media,$desv,$sigma_n,$ratio_desv,$ratio_ranks,$z_media,$z_rank,$valido" >> "$VALID"
        if [ "$valido" != "1" ]; then
            validacion_ok=0
            echo "      FALLO: la estrategia $est de $alg no supera la validacion."
        fi
    done
done

# El contraejemplo: se espera que NO supere la validacion. Se mide igual
# porque es la evidencia de que el z-score global no alcanza para detectar
# un reparto degenerado.
for alg in $ALGORITMOS; do
    salida=$($MPIRUN $MPIRUN_OPTS -np 4 "$BIN" validar "$alg" "$N_VAL" misma_semilla "$REPS_VAL" "$SEMILLA" 2>/dev/null || true)
    get() { echo "$salida" | grep "^$1=" | cut -d= -f2; }
    echo "      $alg/misma_semilla (control): ratio_desv=$(get RATIO_DESV) ratio_ranks=$(get RATIO_RANKS) z_media=$(get Z_MEDIA) -> valido=$(get VALIDO) (se espera 0)"
    echo "4,$N_VAL,$alg,misma_semilla,$(get PI_EST_MEDIA),$(get PI_EST_DESV),$(get SIGMA_NOMINAL),$(get RATIO_DESV),$(get RATIO_RANKS),$(get Z_MEDIA),$(get Z_RANK_MAX),$(get VALIDO)" >> "$VALID"
done

if [ "$validacion_ok" != "1" ]; then
    echo ""
    echo "ERROR: la validacion fallo. No se miden tiempos."
    exit 1
fi
echo "      Validacion correcta en todas las estrategias legitimas."
echo ""

# --- [3/5] Barrido de desempeno ---
echo "[3/5] Barrido de desempeno..."
# La marca de tiempo permite detectar deriva: si el cluster se degrada a lo
# largo del barrido (creditos de computo agotados), el orden de las corridas
# y su hora lo delatan.
echo "algoritmo,estrategia,N,P,run,tiempo,tiempo_compute,tiempo_reduce,tiempo_iniciar,pi_est,aciertos,z_score,pi_rank_desv,marca_tiempo,maquinas" > "$RAW"

correr() {
    # correr <algoritmo> <estrategia> <N> <P> <rep>
    local alg=$1 est=$2 n=$3 p=$4 rep=$5
    local salida
    if ! salida=$($MPIRUN $MPIRUN_OPTS -np "$p" "$BIN" "$alg" "$n" "$est" "$SEMILLA" 2>/tmp/mc_mpi_err.txt); then
        echo ""
        echo "ERROR: fallo la corrida $alg/$est N=$n P=$p"
        echo "       Salida de mpirun:"
        sed 's/^/       /' /tmp/mc_mpi_err.txt
        echo ""
        echo "       Lo que se lleva medido hasta aqui esta en $RAW"
        return 1
    fi
    if [ -z "$salida" ]; then
        echo "      ERROR: la corrida $alg/$est N=$n P=$p no produjo salida" >&2
        return 1
    fi
    get() { echo "$salida" | grep "^$1=" | cut -d= -f2; }
    echo "$alg,$est,$n,$p,$rep,$(get TIEMPO),$(get TIEMPO_COMPUTO),$(get TIEMPO_REDUCE),$(get TIEMPO_INICIAR),$(get PI_EST),$(get HITS_TOTAL),$(get Z_SCORE),$(get PI_RANK_DESV),$(date +%s),$(get MAQUINAS)" >> "$RAW"
}

for alg in $ALGORITMOS; do
    for est in $ESTRATEGIAS; do
        reps=$REPS
        [ "$est" = "replicar" ] && reps=$REPS_REP
        for p in $P_VALORES; do
            for n in $N_VALORES; do
                for rep in $(seq 1 $reps); do
                    correr "$alg" "$est" "$n" "$p" "$rep"
                done
                best=$(awk -F, -v a="$alg" -v e="$est" -v n="$n" -v p="$p" '$1==a && $2==e && $3==n && $4==p { if (m=="" || $6<m) m=$6 } END {print m}' "$RAW")
                printf "      %-9s %-13s P=%-3s N=%-11s mejor tiempo total: %s s\n" "$alg" "$est" "$p" "$n" "${best:-n/d}"
            done
        done
    done
done
echo "      $(wc -l < "$RAW") lineas en $RAW"
echo ""

# --- [4/5] Control: la estrategia que no debe servir ---
echo "[4/5] Corridas de control con la misma semilla..."
for alg in $ALGORITMOS; do
    for p in $P_VALORES; do
        for rep in $(seq 1 $REPS_CTRL); do
            correr "$alg" misma_semilla 100000000 "$p" "$rep"
        done
    done
done
echo "      $(wc -l < "$RAW") lineas en $RAW"
echo ""

# --- [5/5] Consolidados ---
# La generacion de graficas es opcional: si el head no tiene matplotlib, los
# CSV ya estan escritos y las graficas se pueden regenerar en el equipo local
# con experiments/plot_montecarlo_mpi.py. Lo que hace falta para el
# documento son los CSV.
if python3 -c "import matplotlib" 2>/dev/null; then
    echo "[5/5] Generando tablas y graficas..."
    python3 experiments/plot_montecarlo_mpi.py
else
    echo "[5/5] matplotlib no esta instalado en esta maquina: se omiten las graficas."
    echo "      Los CSV ya estan escritos; las graficas se generan en el equipo local con:"
    echo "        python3 experiments/plot_montecarlo_mpi.py"
fi

echo ""
echo "=============================================="
echo "MEDICION MPI COMPLETA"
echo "=============================================="
echo "  $RAW"
echo "  $VALID"
echo "  $SALIDA/mc_mpi_speedup.csv"
echo "  $SALIDA/mc_mpi_eficiencia.csv"
echo "  $SALIDA/mc_mpi_speedup.png"
echo "  $SALIDA/mc_mpi_comunicacion.png"
echo "  $SALIDA/mc_mpi_precision.png"
echo "=============================================="
