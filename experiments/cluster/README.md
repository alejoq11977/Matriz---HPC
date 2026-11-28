# Ejecutar el Caso de Estudio 3 (MPI) en el cluster de AWS

Esta guía es para la persona que va a ejecutar el experimento en el cluster.
No hace falta entender MPI: basta con copiar y pegar los comandos en orden.

## Requisitos

El cluster debe estar **arrancado** (las 4 instancias en estado "En ejecución")
y con **Open MPI instalado** en el head y en los 3 trabajadores (paso 7 de la
guía del laboratorio). Si ya se hizo eso, se puede seguir.

## Resumen: los tres comandos

Si ya cumpliste los requisitos, esto es todo lo que hay que hacer:

```bash
cd ~
git clone -b caso-de-estudio-3-mpi https://github.com/alejoq11977/Matriz---HPC.git
cd Matriz---HPC && bash experiments/cluster/run_cluster.sh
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
git clone -b caso-de-estudio-3-mpi https://github.com/alejoq11977/Matriz---HPC.git
cd Matriz---HPC
```

> **Por qué HTTPS y no SSH.** El usuario `cluster` de la máquina head no tiene
> una clave SSH de GitHub. El paso 6 de la guía del laboratorio copia claves
> *entre las máquinas del cluster* (cluster hacia wn1, wn2 y wn3), no hacia
> GitHub. Con la URL de SSH el clone pediría las credenciales de GitHub y
> fallaría con \texttt{Permission denied (publickey)}. La URL de HTTPS funciona
> sin usuario ni token.

Si en tu caso el clone por HTTPS llegara a pedir un usuario y una contraseña
(porque el repositorio estuviera en modo privado estricto), usá un
\textbf{Personal Access Token} de GitHub como contraseña, o bajá el ZIP con la
opción C.

### Opción B — por SSH (si ya configuraste una clave de GitHub en el head)

```bash
cd ~
git clone -b caso-de-estudio-3-mpi git@github.com:alejoq11977/Matriz---HPC.git
cd Matriz---HPC
```

### Opción C — bajando el ZIP desde el navegador

Si el cluster no tiene salida a internet:

1. Entrar a <https://github.com/alejoq11977/Matriz---HPC/tree/caso-de-estudio-3-mpi>
   desde el navegador de tu PC
2. Botón **Code → Download ZIP**
3. Pasarlo al head por el mecanismo que uses (PuTTY / scp) y descomprimirlo

El nombre de la carpeta sera `Matriz---HPC` en cualquiera de las tres opciones.

---

## 2. Ejecutar todo

Un solo comando hace el trabajo completo: compila, reparte el binario a los
trabajadores, corre el barrido, valida que el resultado sea correcto y genera
las tablas y las gráficas.

```bash
bash experiments/cluster/run_cluster.sh
```

Tarda entre 10 y 30 minutos, dependiendo de la carga del laboratorio.

### Qué muestra

```
[1/6] Compilador : mpicc.openmpi
      Implementacion: Open MPI (correcta)
[2/6] Compilando el programa MPI...
[3/6] Generando el archivo de maquinas...
[4/6] Copiando el binario a los trabajadores...
[5/6] Corriendo el barrido de desempeno...
      Validando correctitud contra verify_ref (N=10)...
      P=1 -> matriz C identica a la referencia
      ...
[6/6] Resultado
```

Si en el paso 5 aparece `FALLO: la matriz C no coincide`, **no continúes**: significa
que el programa tiene un error y los tiempos no sirven.

---

## 3. Bajar los resultados

**En el head** (el prompt `cluster@...`), empaqueta todo:

```bash
tar czf ~/mpi_resultados.tar.gz experiments/resultados/mpi_*.csv experiments/resultados/mpi_*.png
```

**En tu PC** (fuera de PuTTY), baja el archivo:

```bash
# Con PuTTY usar pscp:
pscp ubuntu@<IP_PUBLICA_DE_HEAD>:/home/ubuntu/mpi_resultados.tar.gz .

# O con scp (si el port 22 esta abierto desde tu PC):
scp ubuntu@<IP_PUBLICA_DE_HEAD>:/home/ubuntu/mpi_resultados.tar.gz .
```

> Ojo: el archivo queda en el home del usuario `ubuntu` (el que entro por
> PuTTY), porque el `tar` de arriba corre como `cluster` pero el home de
> `ubuntu` es `/home/ubuntu`. Si prefieres bajarlo como `cluster`, cambia la
> ruta del `tar` a `~/mpi_resultados.tar.gz` y bajalo de
> `/home/cluster/mpi_resultados.tar.gz`.

**En tu PC**, descomprime:

```bash
tar xzf mpi_resultados.tar.gz
```

Quedan en `experiments/resultados/`:

| Archivo | Contenido |
|---|---|
| `mpi_raw.csv` | Todas las corridas en crudo |
| `mpi_validacion.csv` | Test de correctitud por cantidad de procesos |
| `mpi_speedup.csv` | Speedup de cada P frente al secuencial |
| `mpi_tiempos_etapas.csv` | Desglose: scatter / bcast / compute / gather |
| `mpi_speedup.png` | Gráfica del speedup |
| `mpi_etapas.png` | Gráfica del reparto del tiempo |

### Ojo: no sobrescribas los resultados de una corrida anterior

`experiments/resultados/` queda en el repositorio, así que **una segunda ejecución
del barrido pisa los archivos de la primera**. Eso ya pasó: el `mpi_raw.csv`
del tarball entregado correspondía a una segunda ejecución, con las instancias
ya sin crédito de cómputo, mientras que las tablas y las gráficas eran de la
primera. El resultado fue un paquete con datos de dos corridas distintas.

Si vas a repetir el barrido, **no extraigas encima**: renombra los archivos
viejos o guárdalos aparte antes de descomprimir.

```bash
# en tu PC, antes de descomprimir:
mkdir -p respaldos/corrida-$(date +%F-%H%M)
cp experiments/resultados/mpi_raw.csv respaldos/corrida-$(date +%F-%H%M)/
tar xzf mpi_resultados.tar.gz
```

Y comprueba que todo el paquete venga de la misma ejecución: el `mpi_raw.csv`
debe tener las mismas filas que la tabla de speedup. El script
`experiments/plot_mpi.py` regenera las tablas y las gráficas a partir del raw,
así que si el raw no coincide con las tablas, el paquete está mezclado.

---

## 4. Apagar el cluster

**Cuando terminen las mediciones**, desde la consola de AWS:

1. Seleccionar las 4 instancias
2. **Estado de la instancia → Detener** (NO "Terminar", que las borra)
3. Confirmar con Detener

 Asi no se gastan los creditos del laboratorio. Para volver a trabajar hay
que iniciar las instancias de nuevo; la IP publica del head cambia, pero las
IPs privadas (.50 a .53) no, asi que todo lo demas sigue igual.

---

## Parametros opcionales

Si hay que cambiar algo del barrido, se ajusta con variables de entorno:

```bash
# Menos repeticiones (mas rapido):
REPS=3 bash experiments/cluster/run_cluster.sh

# Solo un tamanho de matriz:
N_VALORES="2000" bash experiments/cluster/run_cluster.sh

# Otra cantidad de procesos:
T_VALORES="1 2 4 8" bash experiments/cluster/run_cluster.sh
```

### Ojo con la memoria

Las instancias son `t3.micro`, con **1 GB de RAM**. Cada proceso MPI
mantiene en memoria la matriz B completa (4 bytes × N²):

| N | B por proceso | 3 procesos por nodo |
|---:|---:|---:|
| 500 | 1 MB | 3 MB |
| 1000 | 4 MB | 12 MB |
| 2000 | 16 MB | 48 MB |
| 4000 | 64 MB | 192 MB |

Con N=4000 y 3 procesos por nodo se usan unos 200 MB por nodo, mas la matriz
A y C del head. deberia entrar en 1 GB, pero si el laboratorio se queda sin
memoria, baja a `N_VALORES="500 1000 2000"`.

---

## Si algo falla

| Sintoma | Que hacer |
|---|---|
| `mpicc.openmpi: command not found` | Open MPI no esta instalado en el head. Ver paso 7 de la guia del laboratorio. |
| Todos los procesos dicen "proceso 0 de 1" | Se esta usando MPICH. El script deberia detectarlo; si ocurre, revisar que `mpicc.openmpi` este en el PATH. |
| `ssh: Could not resolve hostname wn1` | Los nombres de host no estan configurados. Verificar con `cat /etc/hosts` en el head. |
| `scp: Connection refused` al copiar | Las claves SSH no estan copiadas. Ver paso 6 de la guia del laboratorio. |
| `Out of memory` | Bajar N (ver la tabla de memoria arriba). |
| El tiempo total es mas rapido con P=1 | Es normal en este problema: el kernel esta limitado por la memoria, no por el calculo. Ese es justamente el hallazgo del ejercicio. |
