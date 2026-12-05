# Guion del video — Reto 3 (10 minutos)

Video expositivo: implementación, infraestructura, resultados y análisis.
**Deben intervenir los tres integrantes.**

> **Nota para el equipo.** El guion refleja los resultados que se obtuvieron. La
> medición en el clúster terminó ejecutándose entera en la máquina maestra,
> porque el archivo de máquinas no llegó a usarse (sección 3.2). Eso no es un
> detalle: es el hallazgo central del trabajo y hay que contarlo así, no
> disimularlo. La sección 3.2 explica cómo se detectó y qué se hizo para que
> no volviera a pasar.

## Preparación

- Grabar la pantalla (el documento PDF y una terminal) y la cámara a la vez.
- Tener una terminal con la salida del barrido, o un video grabado de ella por
  si la red del laboratorio falla.
- Abrir de antemano: el documento en la sección que toque, la terminal con el
  cluster, y el archivo `experiments/resultados/mc_mpi_raw.csv`.

## Reparto

| Integrante | Parte | Tiempo |
|---|---|---|
| José Alejandro Quintero Gahona | Los algoritmos y las tres opciones de paralelización | 4 min |
| Meycol Kleym Quintero Castaño | La implementación MPI, el clúster y la ejecución | 3 min |
| María Angélica Alvarez Giraldo | Los resultados y el análisis de las causas | 3 min |

---

## 1. José Alejandro — 0:00 a 4:00

### 1.1 Presentación y el punto de partida (0:00 – 0:45)

> *Cámara a la cara.*
>
> Buenos días. Somos [los tres nombres] y vamos a presentar el Reto 3 de
> Computación de Alto Rendimiento: la paralelización con MPI de los dos
> algoritmos de Monte Carlo para estimar pi, el dartboard y la aguja de Buffon,
> ejecutándose sobre un clúster de AWS.
>
> La consigna pedía cuatro cosas: analizar los algoritmos, implementar las
> versiones seriales, analizar las opciones de paralelización con MPI sobre un
> clúster de al menos tres nodos, y explicar las causas de los resultados. Las
> dos primeras ya estaban resueltas en el Reto 2, así que hoy se concentra en
> las dos últimas.

### 1.2 Los dos algoritmos (0:45 – 1:35)

> *Mostrar el documento en la sección 2.*
>
> El dartboard lanza dardos a un cuadrado y cuenta los que caen dentro de un
> cuarto de circunferencia: el estimador es cuatro por la razón de aciertos, y
> su error es uno coma seis cuatro dos sobre la raíz de N.
>
> La aguja de Buffon tira agujas sobre franjas y cuenta las que cruzan una
> línea: el estimador es dos N sobre el número de cruces, y su error es dos
> coma tres siete sobre la raíz de N.
>
> Dos consecuencias. La primera: el dartboard es más preciso, con el mismo
> número de muestras se acerca más a pi. La segunda: el dartboard no usa
> trigonometría, y eso lo hace mucho más rápido. En el Reto 2 lo medimos: el
> dartboard cuesta dos coma nueve nanosegundos por muestra y Buffon dieciséis
> coma tres. Buffon es cinco coma cinco veces más caro.

### 1.3 El generador de números aleatorios (1:35 – 2:15)

> *Mostrar la sección 3.3 del documento.*
>
> Merece la pena detenerse en un detalle, porque es el que hace posible todo
> el reto.
>
> El generador es un xoshiro de 256 bits, y su inicialización recibe dos
> cosas: una semilla base y un índice. El índice selecciona el flujo. Con
> índices distintos se obtienen cadenas estadísticamente independientes.
>
> En el Reto 2, con hilos, ese índice era el número de hilo. Con MPI es
> exactamente lo mismo: le damos a cada rango su propio índice y cada rango
> genera muestras sin correlacionarse con las de los demás.
>
> Y el motivo por el que importa es que en el Reto 2 encontramos un caso en
> que el paralelismo se perdía por completo: cuando el estado del generador
> se dejaba en un arreglo compartido en lugar de en una copia local del hilo.
> El speedup con ocho hilos bajaba a cero coma seis, frente a dos coma seis de
> la versión correcta.

### 1.4 Las tres opciones de paralelización (2:15 – 4:00)

> *Mostrar la tabla de la sección 4.*
>
> Aquí está el aporte central del reto, y es la parte que más nos costó
> pensar. Cuando uno dice "hay que paralelizar esto con MPI", lo natural es
> repartir las muestras entre los procesos. Pero en un problema de Monte Carlo
> hay más de una forma correcta de repartirlas, y no son equivalentes.
>
> La primera es el reparto: las N muestras se dividen entre los procesos, cada
> uno con su flujo, y al final se suman los aciertos. El error es el mismo que
> el de la versión serial, y el tiempo baja con el número de procesos. Es la
> opción de siempre.
>
> La segunda es la replicación: cada proceso genera las N muestras completas
> por su cuenta, con su propio flujo, y se promedian las estimaciones. Aquí el
> tiempo no baja, porque cada proceso hace el trabajo entero. Lo que mejora es
> la precisión: el promedio de P estimaciones independientes tiene un error la
> raíz de P veces más pequeño, o sea, el error de N por P muestras. Es la
> opción correcta cuando el tiempo no es el recurso escaso.
>
> Y la tercera es la que usamos como contraejemplo: todos los procesos con la
> misma semilla. Todos ven exactamente la misma secuencia de muestras. El
> programa termina más rápido, el número que imprime parece normal, y sin
> embargo no sirve para nada, porque el estimador tiene el error de una sola
> cadena en lugar de P cadenas. Es el análogo distribuido del aliasing del Reto
> 2.
>
> Para el clúster, lo relevante es que el trabajo de muestreo es homogéneo, así
> que el reparto es estático y no hay desbalance, y que la única comunicación
> es una reducción de un entero de ocho bytes. Si eso es cierto, la red no
> puede ser el cuello de botella, y eso es lo que vamos a comprobar.

---

## 2. Meycol — 4:00 a 7:00

### 2.1 La implementación (4:00 – 5:10)

> *Mostrar el editor con `modules/pi_mpi.c` o el documento en la sección 5.*
>
> La implementación son tres archivos nuevos. El módulo de MPI implementa las
> tres estrategias: reparte las muestras, calcula localmente sin comunicación,
> y reduce. El programa principal maneja el MPI Init y el modo de validación.
>
> Y los dos kernels del Reto 2 recibieron un cambio mínimo: se expone la
> operación de muestreo con el índice del flujo. La versión serial es ese
> mismo código con índice cero, así que no hay dos implementaciones que
> puedan divergir.
>
> Un detalle de la instrumentación: el programa cronometra por separado el
> tiempo de cómputo local y el de la reducción. La predicción que hicimos es
> que la comunicación es marginal, y una predicción sin medir es una opinión.

### 2.2 El clúster (5:10 – 6:00)

> *Mostrar la sección 6 del documento.*
>
> El clúster del laboratorio de AWS son cuatro máquinas t3 micro: un head que
> solo lanza el trabajo y tres trabajadores de dos vCPU cada una. Una t3 micro
> tiene un solo núcleo físico con hyperthreading, y el archivo de máquinas
> asigna tres cupos por trabajador, de modo que la capacidad nominal es de
> nueve procesos.
>
> Y hay que decir aquí lo que pasó, porque condiciona todo lo que viene: el
> barrido se ejecutó entero en la máquina maestra. Los procesos no se
> repartieron entre los tres trabajadores.

### 2.3 La validación (6:00 – 7:00)

> *Mostrar la terminal con la salida del script.*
>
> Antes de medir, el script valida. Y la validación tiene tres niveles,
> porque con uno solo no alcanza. El primero es el de siempre: la media de
> cincuenta corridas tiene que estar cerca de pi. El segundo compara la
> dispersión observada con la teórica. Y el tercero mide la varianza entre las
> estimaciones que produce cada proceso por separado.
>
> ¿Por qué esos tres? Porque el z-score de la media acepta el contraejemplo:
> la media sigue centrada en pi aunque todos los procesos hagan lo mismo. Lo
> que lo delata es la varianza entre procesos, que es exactamente cero cuando
> todos comparten flujo. Y en la salida se ve: las dos estrategias legítimas
> dan un veredicto OK, y la de misma semilla falla, como tiene que pasar.

---

## 3. María Angélica — 7:00 a 10:00

### 3.1 Los resultados (7:00 – 7:50)

> *Mostrar la figura del speedup y la tabla de validación.*
>
> Estos son los resultados. En la tabla de validación, las dos estrategias
> legítimas dan una dispersión igual a la teórica, y la de misma semilla da una
> dispersión dos coma cuatro veces más alta con cuatro procesos, que es
> exactamente la raíz de P. El z-score, en cambio, pasa en los tres casos.
>
> En la figura del speedup hay dos cosas. Las curvas continuas son la
> estrategia de reparto: suben un poco y se quedan planas. Y la curva
> discontinua es la de replicación, que se queda en uno para todo: no es un
> defecto, es la definición de la estrategia, porque ahí cada proceso hace el
> trabajo completo y lo que mejora es la precisión.
>
> El resultado bruto es que la ganancia se satura muy pronto: con dos procesos
> el dartboard gana un seis por ciento y Buffon un treinta por ciento, y a
> partir de ahí la curva ya no sube. El speedup máximo medido es de uno coma
> cero seis y de uno coma tres.

### 3.2 Por qué, y el hallazgo de fondo (7:50 – 9:30)

> *Mostrar la tabla de comparación de máquinas.*
>
> La primera explicación que se nos ocurrió fue la red: que el cuello de
> botella fuera la comunicación entre máquinas. Los datos la descartan. La
> reducción mueve un entero de ocho bytes por proceso, y su costo medido es
> como máximo el uno coma dos por ciento del tiempo. Para comparación: en el
> caso de estudio 3, con el mismo número de procesos, la operación de
> comunicación movía ciento doce megabytes y se llevaba el cuarenta y tres por
> ciento del tiempo. La diferencia no está en la red, está en el tipo de
> problema.
>
> La causa real es otra, y se ve en un experimento que no planeamos. En la
> estrategia de replicación cada proceso hace las N muestras completas, así que
> si los procesos estuvieran repartidos entre tres máquinas el tiempo sería
> el mismo para todos los valores de P. Lo medido es al revés: el tiempo crece
> linealmente con P, como t de uno por P menos uno coma veintiocho. Ese
> factores es exactamente el que da un solo núcleo físico con hyperthreading.
> Los procesos estavam todos compitiendo por un único core.
>
> Y aquí está el hallazgo que nos parece más importante, y que va más allá de
> este trabajo. La causa de que el archivo de máquinas no se usara fue que se
> le pasaba la opción hostfile dos veces, y Open MPI, en vez de avisar, junta
> los dos valores con una coma, no encuentra el archivo y lanza todo en la
> máquina local. Sin avisar. El barrido se completó con normalidad, los
> tiempos eran consistentes y la validación pasaba. Es decir, un resultado
> que parece de memoria distribuida y no lo es, y del que nada te enteras salvo
> que midas dónde corrió cada proceso.
>
> Por eso ahora el programa tiene un modo que informa en qué máquina corre
> cada rango, el script comprueba antes de barrer que los procesos se reparten
> de verdad, y cada corrida registra en el CSV cuántas máquinas intervinieron.
>
> Y para responder a la pregunta con la que empieza el trabajo: el paralelismo tiene un techo, y ese techo no lo pone el modelo de programación. El Reto 2 obtuvo cuatro coma cincuenta y seis veces con ocho hilos de OpenMP sobre ocho núcleos. Este caso obtiene uno coma cero seis con nueve procesos de MPI sobre un solo núcleo. Con el mismo programa y el mismo número de procesos, el equipo local, que sí tiene núcleos de sobra, llega a tres coma tres veces. Ni OpenMP ni MPI aparecen en el resultado: lo que aparece es cuántos núcleos hay.
>
> Y la lección que nos llevamos, que va más allá de este ejercicio, es de método: un resultado que parece de memoria distribuida y no lo es, del que nada te enteras salvo que midas dónde corrió cada proceso. Por eso el protocolo ahora incluye comprobarlo, y no confiar en que la infraestructura haga su trabajo.

---

## Checklist antes de grabar

- [ ] Los tres aparecen en cámara y se reparten la palabra.
- [ ] El PDF del documento abierto en la sección que toca.
- [ ] La terminal con la salida del barrido, o la grabación de la salida por
      si la red falla.
- [ ] Las tres figuras cargadas y legibles.
- [ ] Un cronómetro a la vista: el límite es de 10 minutos.
- [ ] Probar el audio antes de la toma final.
