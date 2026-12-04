# Ejecutar el Reto 3 (Monte Carlo con MPI) en el cluster de AWS

Esta guía es para la persona que vaya a ejecutar el experimento en el cluster.
No hace falta entender MPI: basta con copiar y pegar los comandos en orden.

## Requisitos

El cluster debe estar **arrancado** (las 4 instancias en estado "En ejecución")
y con **Open MPI instalado** en el head y en los 3 trabajadores (paso 7 de la
guía del laboratorio). Si ya se hizo eso, se puede seguir.

> **Arranca las instancias justo antes de medir.** Las instancias `t3.micro`
> tienen una línea base de cómputo que se agota: cuando se agota, la máquina
> roba tiempo de cómputo a la máquina virtual y los tiempos se degradan. Es lo
> que pasó en el caso de estudio 3, donde la segunda ejecución del barrido
> salió hasta 17.8 veces más lenta. Con las instancias recién arrancadas el
> barrido completo tarda unos 30 minutos, así que hay margen de sobra.

## Resumen: los tres comandos

Si ya cumpliste los requisitos, esto es todo lo que hay que hacer:

```bash
cd ~
git clone -b reto3-montecarlo-mpi https://github.com/alejoq11977/Matriz---HPC.git
cd Matriz---HPC && bash experiments/cluster/run_cluster_mc.sh
```

El resto de la guía explica cada paso en detalle y qué hacer si algo falla.

---

## 0. Entrar al head

Desde **PuTTY** (Windows), con la llave `labsuser.ppk`:

- Host Name: `ubuntu@<IP_PUBLICA_DE_HEAD>` (la IPv4 pública del head)
- Puerto: 22
- Connection → SSH → Auth → Credentials → Private key file: `labsuser.ppk`

Una vez dentro, cambiar al usuario de trabajo:

```bash
sudo -iu cluster
```

El prompt debe quedar como `cluster@ip-172-31-0-50`.

---

## 1. Clonar el repositorio

La opción más simple, y la recomendada porque **no requiere ninguna
configuración previa**, es clonar por HTTPS:

```bash
cd ~
git clone -b reto3-montecarlo-mpi https://github.com/alejoq11977/Matriz---HPC.git
cd Matriz---HPC
```

> **Por qué HTTPS y no SSH.** El usuario `cluster` de la máquina head no tiene
> una clave SSH de GitHub. El paso 6 de la guía del laboratorio copia claves
> *entre las máquinas del cluster* (cluster hacia wn1, wn2 y wn3), no hacia
> GitHub. Con la URL de SSH el clone pediría las credenciales de GitHub y
> fallaría con `Permission denied (publickey)`.

Si en tu caso el clone por HTTPS llegara a pedir un usuario y una contraseña,
usa un **Personal Access Token** de GitHub como contraseña, o baja el ZIP con
la opción C.

### Opción B — por SSH (si ya configuraste una clave de GitHub en el head)

```bash
cd ~
git clone -b reto3-montecarlo-mpi git@github.com:alejoq11977/Matriz---HPC.git
cd Matriz---HPC
```

### Opción C — bajando el ZIP desde el navegador

1. Entrar a <https://github.com/alejoq11977/Matriz---HPC/tree/reto3-montecarlo-mpi>
   desde el navegador de tu PC
2. Botón **Code → Download ZIP**
3. Pasarlo al head por el mecanismo que uses (PuTTY / scp) y descomprimirlo

---

## 2. Ejecutar todo

Un solo comando hace el trabajo completo: compila, reparte el binario a los
trabajadores, **valida los estimadores**, corre el barrido y genera las tablas
y las gráficas.

```bash
bash experiments/cluster/run_cluster_mc.sh
```

Tarda entre 30 y 60 minutos, dependiendo de la carga del laboratorio.

### Qué muestra

```
[1/6] Compilador : mpicc.openmpi
      Implementacion: Open MPI (correcta)
[2/6] Compilando el programa MPI...
[3/6] Generando el archivo de maquinas...
[4/6] Copiando el binario a los trabajadores...
      OK (ruta /home/cluster/Matriz---HPC/bin/montecarlo_mpi en todas las maquinas)
[4b/6] Comprobacion previa (2 procesos)...
      OK
[5/6] Corriendo el barrido de desempeno...
      Validando estimadores (N=10000000, 50 repeticiones)...
      dartboard/reparto: ... -> VALIDO
      dartboard/replicar: ... -> VALIDO
      buffon/reparto: ... -> VALIDO
      buffon/replicar: ... -> VALIDO
      dartboard/misma_semilla (control): ... -> valido=0 (se espera 0)
[6/6] Resultado
```

Si en el paso 5 aparece `FALLO: la estrategia ... no supera la validacion`,
**no continúes**: significa que el estimador no está dando el resultado
esperado y los tiempos no sirven. Pega el mensaje en el chat.

### Si la comprobación previa falla

El paso [4b/6] comprueba, en dos segundos, que el binario se pueda ejecutar
en más de una máquina. Es la comprobación que más problemas evita, porque el
siguiente paso es un barrido de media hora.

El error más probable es este:

```
prterun was unable to launch the specified application as it lacked
permissions to execute an executable:
   Executable: /home/cluster/Matriz---HPC/bin/montecarlo_mpi
```

ocurre cuando el ejecutable no existe **con la misma ruta absoluta** en los
trabajadores: `mpirun` lanza cada proceso en su nodo buscándolo en esa
misma ruta. El script deja el binario en esa ruta en todas las máquinas
(creando el directorio si hace falta) y, si no puede, lo deja en el home del
usuario, que es el mismo en todas ellas. Si aun así falla, hay que clonar
el repositorio de nuevo para tener la versión corregida.

Las líneas `misma_semilla (control)` **deben** salir con `valido=0`. Esa
estrategia es un contraejemplo deliberado: todos los procesos usan el mismo
flujo aleatorio, así que el tiempo baja pero la estimación no mejora. Si
saliera `valido=1`, algo estaría mal.

---

## 3. Bajar los resultados

**En el head** (el prompt `cluster@...`), empaqueta todo:

```bash
tar czf ~/mc_mpi_resultados.tar.gz experiments/resultados/mc_mpi_*.csv experiments/resultados/mc_mpi_*.png
```

**En tu PC** (fuera de PuTTY), baja el archivo:

```bash
# Con PuTTY usar pscp:
pscp ubuntu@<IP_PUBLICA_HEAD>:/home/ubuntu/mc_mpi_resultados.tar.gz .

# O con scp (si el port 22 esta abierto desde tu PC):
scp ubuntu@<IP_PUBLICA_HEAD>:/home/ubuntu/mc_mpi_resultados.tar.gz .
```

> Ojo: el archivo queda en el home del usuario `ubuntu` (el que entró por
> PuTTY), porque el `tar` de arriba corre como `cluster` pero el home de
> `ubuntu` es `/home/ubuntu`. Si prefieres bajarlo como `cluster`, cambia la
> ruta del `tar` a `~/mc_mpi_resultados.tar.gz` y bájalo de
> `/home/cluster/mc_mpi_resultados.tar.gz`.

**En tu PC**, descomprime:

```bash
tar xzf mc_mpi_resultados.tar.gz
```

Quedan en `experiments/resultados/`:

| Archivo | Contenido |
|---|---|
| `mc_mpi_raw.csv` | Todas las corridas en crudo |
| `mc_mpi_validacion.csv` | Validación de los estimadores por estrategia |
| `mc_mpi_speedup.csv` | Speedup y eficiencia de cada P |
| `mc_mpi_eficiencia.csv` | Desglose: cómputo, reducción y costo por muestra |
| `mc_mpi_precision.csv` | Dispersión del estimador frente a la teórica |
| `mc_mpi_speedup.png` | Gráfica del speedup |
| `mc_mpi_comunicacion.png` | Gráfica del reparto del tiempo |
| `mc_mpi_precision.png` | Gráfica de la independencia de los flujos |

### Ojo: no sobrescribas los resultados de una corrida anterior

`experiments/resultados/` queda en el repositorio, así que **una segunda
ejecución del barrido pisa los archivos de la primera**. Si vas a repetir el
barrido, renombra los archivos viejos o guárdalos aparte antes de
descomprimir:

```bash
mkdir -p respaldos/$(date +%F-%H%M)
cp experiments/resultados/mc_mpi_*.csv respaldos/$(date +%F-%H%M)/
tar xzf mc_mpi_resultados.tar.gz
```

---

## 4. Apagar el cluster

**Cuando terminen las mediciones**, desde la consola de AWS:

1. Seleccionar las 4 instancias
2. **Estado de la instancia → Detener** (NO "Terminar", que las borra)
3. Confirmar con Detener

Así no se gastan los créditos del laboratorio. Para volver a trabajar hay que
iniciar las instancias de nuevo; la IP pública del head cambia, pero las IPs
privadas (.50 a .53) no, así que todo lo demás sigue igual.

---

## Parámetros opcionales

Si hay que cambiar algo del barrido, se ajusta con variables de entorno:

```bash
# Menos repeticiones (más rápido):
REPS=3 REPS_REP=2 bash experiments/cluster/run_cluster_mc.sh

# Solo un tamaño de muestra:
N_VALORES="100000000" bash experiments/cluster/run_cluster_mc.sh

# Otra cantidad de procesos:
P_VALORES="1 2 4 8" bash experiments/cluster/run_cluster_mc.sh
```

### Ojo con la memoria

Las instancias son `t3.micro`, con **1 GB de RAM**. El programa del Reto 3
 apenas guarda el estado del generador (32 bytes) y un contador por proceso,
as que el consumo es de unos pocos megabytes por proceso, sin importar el
tamaño de la muestra. No hay riesgo de agotar la memoria, a diferencia del
caso de estudio 3, que tenía las matrices enteras en memoria.

### Sobre los valores de P

El archivo de máquinas declara `slots=3` por trabajador, de modo que la
capacidad máxima del cluster es de nueve procesos (P = 9). Las máquinas
` t3.micro` tienen **2 vCPU** cada una, así que con P = 8 y P = 9 hay más
procesos que procesadores: es una saturación deliberada, y es donde se espera
que se rompa el escalamiento.

---

## Si algo falla

| Síntoma | Qué hacer |
|---|---|
| `mpicc.openmpi: command not found` | Open MPI no está instalado en el head. Ver paso 7 de la guía del laboratorio. |
| Todos los procesos dicen "proceso 0 de 1" | Se está usando MPICH. El script debería detectarlo; si ocurre, revisar que `mpicc.openmpi` esté en el PATH. |
| `ssh: Could not resolve hostname wn1` | Los nombres de host no están configurados. Verificar con `cat /etc/hosts` en el head. |
| `scp: Connection refused` al copiar | Las claves SSH no están copiadas. Ver paso 6 de la guía del laboratorio. |
| `FALLO: la estrategia ... no supera la validacion` | El estimador no cuadra. Copiar el mensaje y avisar antes de medir nada más. |
| Los tiempos salen mucho más lentos de lo esperado | Probablemente se agotaron los créditos de cómputo de las instancias. Detenerlas, arrancarlas de nuevo y repetir el barrido. |
