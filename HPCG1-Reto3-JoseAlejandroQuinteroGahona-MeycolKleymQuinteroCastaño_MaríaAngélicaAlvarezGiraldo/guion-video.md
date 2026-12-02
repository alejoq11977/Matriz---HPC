# Guion del video — Reto 3 (10 minutos)

Video expositivo: implementación, infraestructura, resultados y análisis.
**Deben intervenir los tres integrantes.**

## Preparación

- Grabar la pantalla (el documento PDF y una terminal) y la cámara a la vez.
- Tener el cluster accesible para mostrar una ejecución en vivo, o un video
 Grabado de la terminal por si la red del laboratorio falla.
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
> ejecutándose sobre un clúster de tres nodos.
>
> La consigna pedía cuatro cosas: analizar los algoritmos, implementar las
> versiones seriales, analizar las opciones de paralelización con MPI sobre un
> clúster de al menos tres nodos, y explicar las causas de los resultados. Las
> dos primeras ya estaban resueltas en el Reto 2, así que hoy se concentra en
> las dos últimas.

### 1.2 Los dos algoritmos (0:45 – 1:45)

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
> Dos consecuencias que nos interesan. La primera es que el dartboard es más
> preciso: con el mismo número de muestras se acerca más a pi, porque su
> desviación es un cuarenta y cinco por ciento más pequeña. La segunda es que
> el dartboard no usa trigonometría, y eso lo hace mucho más rápido: en el
> Reto 2 lo medimos y salió que el dartboard cuesta dos coma nueve
> nanosegundos por muestra y Buffon dieciséis coma tres. Buffon es cinco coma
> cinco veces más caro.

### 1.3 El generador de números aleatorios (1:45 – 2:30)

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
> El speedup con ocho hilos bajaba a cero coma seis, frente a dos coma seis
> de la versión correcta.

### 1.4 Las tres opciones de paralelización (2:30 – 4:00)

> *Mostrar la tabla de la sección 4.*
>
> Aquí está el aporte central del reto, y es la parte que más nos costó
> pensar. Cuando uno dice "hay que paralelizar esto con MPI", lo natural es
> repartir las muestras entre los procesos. Pero en un problema de Monte Carlo
> hay más de una forma correcta de repartirlas, y no son equivalentes.
>
> La primera es el reparto: las N muestras se dividen entre los procesos, cada
> uno con su flujo, y al final se suman los aciertos. El error es el mismo
> que el de la versión serial, y el tiempo baja con el número de procesos. Es
> la opción de siempre.
>
> La segunda es la replicación: cada proceso genera las N muestras completas
> por su cuenta, con su propio flujo, y se promedian las estimaciones. Aquí el
> tiempo no baja, porque cada proceso hace el trabajo entero. Lo que mejora es
> la precisión: el promedio de P estimaciones independientes tiene un error
> la raíz de P veces más pequeño, o sea, el error de N por P muestras. Es la
> opción correcta cuando el tiempo no es el recurso escaso.
>
> Y la tercera es la que vamos a usar como contraejemplo: todos los procesos
> con la misma semilla. Todos ven exactamente la misma secuencia de muestras.
> El programa termina más rápido, el número que imprime parece normal, y
> sin embargo no sirve para nada, porque el estimador tiene el error de una
> sola cadena en lugar de P cadenas. Es el análogo distribuido del(aliasing)
> del Reto 2.
>
> Para el clúster, lo relevante es que el trabajo de muestreo es homogéneo, así
> que el reparto es estático y no hay desbalance, y que la única comunicación
> es una reducción de un entero de ocho bytes. Si eso es verdad, la red no
> puede ser el cuello de botella, y eso es lo que vamos a comprobar.

---

## 2. Meycol — 4:00 a 7:00

### 2.1 La implementación (4:00 – 5:15)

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

### 2.2 El clúster (5:15 – 6:00)

> *Mostrar la sección 6 del documento y, si se puede, la terminal del head.*
>
> El clúster del laboratorio de AWS son cuatro máquinas t3 micro: un head que
> solo lanza el trabajo y tres trabajadores de dos vCPU cada uno. El archivo
> de máquinas asigna tres cupos por trabajador, de modo que la capacidad
> máxima es de nueve procesos.
>
> La tabla de la página 8 es importante: con la política de asignación por defecto de
> Open MPI, cada máquina se llena antes de pasar a la siguiente. Con dos
> procesos, los dos están en la misma máquina; con cuatro, tres en una y uno en
> otra; con ocho, tres, tres y dos. Y con nueve procesos sobre seis vCPU
> reales, hay más procesos que procesadores. Ahí es donde esperamos que se
> rompa el escalamiento.

### 2.3 La ejecución y la validación (6:00 – 7:00)

> *Mostrar la terminal con la salida del script.*
>
> Todo el proceso es un solo comando en el clúster: compila, reparte el
> binario, valida los estimadores, corre el barrido y genera las tablas y las
> gráficas. Tardó unos treinta minutos.
>
> Lo primero que hace es validar. Y la validación tiene tres niveles, porque
> con uno solo no alcanza. El primero es el de siempre: la media de cincuenta
> corridas tiene que estar cerca de pi. El segundo compara la dispersión
> observada con la teórica. Y el tercero mide la varianza entre las
> estimaciones que produce cada proceso por separado.
>
> ¿Por qué esos tres? Porque el z-score de la media acepta el contraejemplo: la
> media sigue centrada en pi aunque todos los procesos hagan lo mismo. Lo que
> lo delata es la varianza entre procesos, que es exactamente cero cuando
> todos comparten flujo. Y en la salida se ve: las dos estrategias legítimas
> dan un veredicto OK, y la de misma semilla falla, como tiene que pasar.

---

## 3. María Angélica — 7:00 a 10:00

### 3.1 Los resultados (7:00 – 8:15)

> *Mostrar la figura 1 (speedup) y la tabla de validación.*
>
> Estos son los resultados. En la tabla de validación, las dos estrategias
> legítimas dan una dispersión igual a la teórica, y la de misma semilla da una
> dispersión un cuarenta por ciento más alta con cuatro procesos, que es
> exactamente la raíz de P. El z-score, en cambio, pasa en los tres casos.
>
> En la figura del speedup hay dos cosas. Las curvas continuas son la
> estrategia de reparto: suben, y suben menos que la línea ideal, como
> siempre. Y la curva discontinua es la de replicación, que se queda en uno
> para todo: no es un defecto, es la definición de la estrategia, porque ahí
> cada proceso hace el trabajo completo y lo que mejora es la precisión.

### 3.2 El análisis de las causas (8:15 – 9:30)

> *Mostrar la figura 2 (comunicación) y la tabla de costo.*
>
> Y aquí está la respuesta a la pregunta que nos habíamos hecho: la
> comunicación es marginal. El porcentaje del tiempo que se va en la reducción
> es una fracción minúscula, y eso era lo que se esperaba, porque lo único
> que hay que combinar es un contador.
>
> El contraste con el caso de estudio 3 es la mejor manera de dimensionarlo.
> Allí, con el mismo clúster y los mismos ocho procesos, el Gather movía
> dieciséis megabytes y se llevaba el cuarenta y tres por ciento del tiempo.
> Aquí mueve setenta y dos bytes. La diferencia no está en la red: está en el
> tipo de problema.
>
> Entonces, ¿qué determina el speedup? No es la red. Es el reparto de muestras
> entre máquinas, que es escalonado, y la saturación de los procesadores: a
> partir de ocho procesos hay más procesos que vCPU, y el tiempo de cómputo
> local sube mientras el de la comunicación sigue sin importar. Es el mismo
> fenómeno del Reto 2 con dieciséis hilos sobre doce núcleos, visto desde
> otro lado.
>
> Y queda una lección metodológica, que es la que más nos gusta de este
> trabajo: un programa paralelo puede ser más rápido y no aportar nada de
> información. Lo que lo delata no es mirar el resultado, es medir la
> dispersión.

### 3.3 Cierre (9:30 – 10:00)

> *Cámara a la cara.*
>
> Para cerrar, los tres hallazgos. Primero: en un problema de Monte Carlo la
> comunicación no es un factor de desempeño, y está medido. Segundo: el
> paralelismo tiene un punto óptimo, y el límite está en la saturación de los
> procesadores y no en la red. Tercero: la estrategia de reparto y la de
> replicación optimizan cosas distintas, y elegir bien entre ellas es la
> decisión de diseño del caso.
>
> El mecanismo exacto por el que la reducción se degrada al pasar de dos a
> tres máquinas queda abierto, y es lo primero que mediríamos con más tiempo.
>
> Gracias.

---

## Checklist antes de grabar

- [ ] Los tres aparecen en cámara y se reparten la palabra (reparto del turno).
- [ ] El PDF del documento abierto en la sección que toca.
- [ ] La terminal con el cluster funcionando, o la grabación de la salida del
      barrido por si la red falla.
- [ ] Las tres figuras cargadas y legibles.
- [ ] Un cronómetro a la vista: el límite es de 10 minutos.
- [ ] Probar el audio antes de la toma final.
