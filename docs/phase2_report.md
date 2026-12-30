# Fase 2 — Reparación de malla

## 1. Infraestructura nueva: topología de frontera

Para saber qué puntos se pueden mover sin alterar la geometría real de
la pieza, hizo falta construir algo que ningún módulo anterior
necesitaba: la topología de caras. Una cara es de **frontera** si
pertenece a exactamente un hexaedro; es **interior** si la comparten
dos. Un punto es de frontera si toca al menos una cara de frontera.

Verificado con números calculables a mano antes de confiar en nada más:
un cubo estructurado 6×6×6 tiene una grilla de puntos 7×7×7 = 343; los
interiores son 5×5×5 = 125; la frontera, 343−125 = 218. `findBoundaryPoints()`
da exactamente esos tres números. También se verificó que todo punto
interior de una grilla regular tiene exactamente 6 vecinos (arriba,
abajo, y los 4 laterales) — si diera otro número, la adyacencia estaría
mal construida.

## 2. Primera técnica: suavizado Laplaciano restringido

Cada punto interior se mueve hacia el promedio de sus vecinos, varias
iteraciones. Los puntos de frontera **nunca se mueven** — verificado
bit a bit, no solo "a simple vista": tras 20 iteraciones sobre un caso
real, los puntos de frontera quedaron con las mismas coordenadas exactas
(comparación `==` de `double`, no con tolerancia) que antes de suavizar.

## 3. Resultado sobre las 12 geometrías del catálogo (no solo las 3 nasty)

`make repair-report` corre 10 iteraciones de suavizado sobre las 12 y
reporta antes/después. Esto amplía lo que ya se sabía con datos que no
se habían visto:

| Geometría | Inválidos | Pobres (antes→después) | avgSJ (antes→después) |
|---|---|---|---|
| Cubo / caja / soporte en L | 0 | 0→0 | 1.000→1.000 (sin cambio, ya en equilibrio) |
| Cilindro | 0 | 20→20 | 0.867→0.874 |
| **Esfera** | 0 | **232→128** | 0.708→0.759 |
| Caja con fillet | 0 | 4→4 | 0.983→0.985 |
| Eje con cuñero | 0 | 72→60 | 0.861→0.874 |
| Engranaje simple | 0 | 0→0 | **0.727→0.716 (empeoró levemente)** |
| Brida con barreno | 0 | 0→0 | **0.908→0.905 (empeoró levemente)** |
| Pared delgada junto a barreno | 0 | 72→32 | 0.904→0.944 |
| Esquina cóncava aguda | 0 | 6→6 | 0.962→0.958 (empeoró) |
| Superficies casi tangentes | 0 | 264→28 | 0.754→0.935 |

Dos hallazgos nuevos que no aparecían solo con las 3 nasty: la esfera
mejora fuertemente (232→128, casi a la mitad) — tiene sentido, su mala
calidad está concentrada en bordes/esquinas del cubo paramétrico, un
patrón más "difuso" que la esquina cóncava. Y **el engranaje y la
brida empeoran levemente en promedio sin crear ningún elemento
pobre** — otra confirmación de que el suavizado Laplaciano no es
universalmente benéfico, incluso en geometrías "simples" ya de buena
calidad; simplemente no llega a ser dañino porque no cruza el umbral
de aceptación en estos dos casos.

En ningún caso, de las 12, aparece un elemento inválido nuevo — eso sí
se cumple siempre, y quedó agregado como prueba de regresión explícita
(`test_mesh_repair.cpp`) que corre sobre el catálogo completo, no solo
sobre 3 casos elegidos a mano.

## 3b. Resultado real sobre los 3 casos nasty — con el hallazgo negativo incluido

| Caso | minSJ antes→después | avgSJ antes→después | pobres antes→después |
|---|---|---|---|
| Esquina cóncava aguda | 0.449 → **0.126** (empeoró) | 0.962 → 0.958 (empeoró levemente) | 6 → 6 (sin cambio) |
| Pared delgada junto a barreno | 0.311 → 0.303 (casi igual) | 0.904 → 0.944 | 72 → 32 |
| Superficies casi tangentes | 0.108 → 0.203 | 0.754 → 0.935 | 264 → 28 |

En ningún caso aparecieron elementos inválidos nuevos (eso sí es una
garantía real del algoritmo: el desplazamiento hacia un promedio de
vecinos es acotado). Pero la mejora **no es uniforme**, y uno de los
tres casos no solo no mejoró — empeoró en su peor elemento.

**Se confirmó que no es falta de iteraciones**: se corrió hasta 200
iteraciones sobre la esquina cóncava y el resultado converge y se
estabiliza desde ~iteración 20 (minSJ=0.126, estable) — no es que
necesite más tiempo, es que llega a un punto fijo que sigue siendo
malo.

**Por qué pasa esto (análisis, no solo el dato)**: la esquina cóncava
aguda es una distorsión muy concentrada y espacialmente correlacionada
— los pocos elementos malos están rodeados de otros elementos que
también están deformados de forma parecida (todos fueron pellizcados
hacia el mismo eje). Promediar con vecinos igual de "malos" no corrige
mucho, y a veces redistribuye la distorsión de forma que el peor
elemento empeora puntualmente. En cambio, la pared delgada y las
superficies casi tangentes tienen distorsión más difusa (muchos
elementos moderadamente afectados, no unos pocos muy concentrados), que
es precisamente el tipo de irregularidad que el promediado local sí
sabe corregir.

Esto **valida, con datos, la decisión tomada en la Fase 0** de planear
dos técnicas de reparación, no una sola ("suavizado Laplaciano
restringido, optimización local de posiciones de nodo") — el caso que
Laplaciano no resuelve es exactamente el tipo de caso para el que se
preveía la segunda técnica.

## 3c. Intento de optimización que NO funcionó — revertido con datos

Al revisar el rendimiento de `findBoundaryPoints()`, se midió que
escalaba como O(n log n) (consistente con `std::map`). Se intentó
aplicar el mismo arreglo que había funcionado en `mesh_stitching.hpp`
(cambiar a `unordered_map` con un mezclador de 64 bits propio, extraído
a `hash_utils.hpp` para no duplicarlo). **Medido con cuidado antes de
aceptarlo**: en una caja estructurada de 68 mil y 227 mil puntos, la
versión con `unordered_map` + hash + `reserve()` resultó 15-50% **más
lenta** que la versión original con `std::map`, no más rápida — el
costo de mezclar 4 enteros supera, en este caso, lo que se ahorra
pasando de O(log n) a O(1) amortizado, porque comparar un `array<int,4>`
(la operación que usa `std::map`) es barato.

**Se revirtió a `std::map`.** A la escala real del proyecto (cientos a
pocos miles de elementos) la diferencia entre ambas versiones es de
microsegundos — irrelevante de cualquier forma — pero la versión más
simple (sin necesitar una función de hash propia) es la correcta
cuando no hay beneficio medido que la justifique. `hash_utils.hpp`
quedó de todas formas, porque sí deduplicó el mezclador que
`mesh_stitching.hpp` necesitaba (antes vivía duplicado-en-potencia
dentro de ese mismo archivo), y ese sigue siendo un cambio de buena
práctica por derecho propio, independiente de si ayudó aquí.

## 4. Completitud — qué se encontró faltante y se cerró

**Primera ronda** (antes de escribir `mesh_repair.hpp`): auditoría
completa del código existente — ver `docs/code_audit.md` (hallazgos de
robustez, el primer hallazgo de rendimiento en `mesh_stitching.hpp`, y
decisiones explícitas de no tocar ciertas cosas que una herramienta
marcó pero resultaron falsos positivos o decisiones de diseño
correctas). Se cerró ahí un hueco real: no existía ninguna forma de
exportar una malla para inspección visual — `vtk_export.hpp` (VTK
legacy ASCII, sin dependencias, con Scaled Jacobian como campo de
color).

**Segunda ronda** (revisión explícita de qué faltaba de la Fase 2 antes
de seguir, más vulnerabilidades/optimización de lo nuevo): se
encontraron y cerraron 6 huecos reales de cobertura de pruebas que
habían quedado sin probar en `mesh_repair.hpp`:

1. `iterations=0` como no-operación exacta — no estaba probado.
2. El parámetro `relaxation` nunca se había usado con un valor distinto
   al default (1.0) en ninguna prueba ni caso de uso — se verificó que
   con menos relajación avanza menos por iteración pero converge al
   mismo punto fijo con más iteraciones.
3. Un punto huérfano (no referenciado por ningún hexaedro) — se
   confirmó que se trata como frontera y nunca causa división por cero.
4. **La más importante**: nunca se había probado `laplacianSmooth`
   sobre una malla **multi-bloque** (`soporte_en_L`, fusionada con
   `stitchMeshes`). Si la detección de frontera y la fusión de nodos no
   fueran consistentes entre sí, la costura interna entre bloques se
   habría detectado mal como frontera. Se verificó que no: 300 puntos
   totales, 222 de frontera, consistente con la geometría real, y
   suavizar no cambia nada (como corresponde a una caja perfecta ya en
   equilibrio).
5. Prueba de regresión explícita sobre las 12 geometrías del catálogo
   (no solo las 3 elegidas a mano), confirmando 0 inválidos en todas.
6. Dos herramientas de usabilidad que faltaban: `tools/repair_report.cpp`
   (`make repair-report`, contraparte de `benchmark_report.cpp` para la
   Fase 2) y exportación VTK de las versiones reparadas
   (`<nombre>_laplacian.vtk` y `<nombre>_optimized.vtk` junto a cada
   `<nombre>.vtk`, para comparar las tres versiones en el mismo visor).

## 5. Segunda técnica: optimización local de posiciones de nodo

`mesh_optimization.hpp`: para cada punto interior, busca por patrón
(Hooke-Jeeves — probar 6 direcciones cartesianas, quedarse con la
mejor si mejora, reducir el paso si ninguna mejora) la posición que
maximiza la calidad **mínima** entre los hexaedros que lo usan como
vértice. A diferencia del Laplaciano, esta técnica sí conoce la
calidad: un movimiento solo se acepta si mejora.

### 5.1 Garantía real, verificada (no la misma que el Laplaciano)

Sobre las 12 geometrías del catálogo: la optimización **nunca empeora
el `minSJ` respecto a su propia entrada**, y nunca crea elementos
inválidos. Esta es una garantía que el suavizado Laplaciano explícitamente
NO tiene (ver Sección 3).

### 5.2 Pero no es la solución universal — tres investigaciones a fondo

**Esquina cóncava aguda**: la optimización sola dejó la malla **sin
ningún cambio** (minSJ 0.4488→0.4488, ni un solo punto se movió en toda
la malla de 847 puntos). Investigación: el peor elemento tiene 7 de 8
vértices en la frontera (nunca se mueven) — solo 1 vértice interior
disponible. Se probó exhaustivamente si ESE único vértice tenía alguna
mejora posible: 6 direcciones cartesianas (todas peores), 26
direcciones del cubo 3×3×3 (todas peores), y 12,000 muestras aleatorias
en 6 escalas de radio distintas (ninguna mejor). **Conclusión
verificada, no asumida**: 0.4488 ya es el óptimo real para ese punto —
no existe ninguna reparación posible sin mover la frontera.

**Pared delgada junto a barreno**: sorpresa distinta. Aquí los
elementos pobres tienen en promedio 5 de 8 vértices interiores
(movibles) — no están bloqueados por la frontera. Y sin embargo, la
optimización sola **tampoco encontró ninguna mejora**, ni con 3 sweeps
ni con 60. La explicación: la distorsión del squeeze oblicuo afecta a
muchos puntos vecinos de forma correlacionada — cualquier punto
individual, visto en aislamiento, ya está en un óptimo local, porque
todos sus vecinos están igual de desplazados. La corrección real
necesitaría mover **varios puntos a la vez, coordinadamente** — algo
que una búsqueda punto-por-punto, sin importar cuántas rondas se le
den, no puede descubrir por construcción.

**Superficies casi tangentes**: aquí SÍ mejora (264→53 elementos
pobres), aunque menos que el Laplaciano en el mismo caso (264→28).

### 5.3 Tabla comparativa completa

| Caso | Original (pobres) | Laplaciano | Optimización | Combinado (Lap.→Opt.) |
|---|---|---|---|---|
| Esquina cóncava aguda | 6 | 6 (peor minSJ: 0.449→0.130) | 6 (sin cambio) | 21 (peor: hereda el daño de Laplaciano) |
| Pared delgada junto a barreno | 72 | **32** | 72 (sin cambio) | — |
| Superficies casi tangentes | 264 | **28** | 53 | — |

**Conclusión honesta**: en estos 3 casos concretos, el Laplaciano
simple logra más reducción absoluta de elementos pobres que la
optimización local de un solo punto — pero la optimización ofrece algo
que el Laplaciano no puede prometer nunca: la garantía de no empeorar.
Encadenar Laplaciano→Optimización **no ayuda** cuando Laplaciano ya
dañó el peor elemento, porque la optimización solo evita daño
*adicional* desde donde la deja Laplaciano, no repara el daño ya hecho.

**Matiz adicional** (visible en `make repair-report`, que compara por
`minSJ` en vez de por conteo de pobres): por la métrica del **peor
elemento único**, la optimización empata o gana en las 12 geometrías
del catálogo, sin excepción — es la garantía de diseño funcionando.
Pero por **cantidad total de elementos pobres**, el Laplaciano gana en
`superficies_casi_tangentes` (28 vs 53). Son métricas distintas que
pueden favorecer técnicas distintas: "optimización" para proteger el
peor caso, "Laplaciano" para minimizar cuántos elementos quedan mal.
Cuál importa depende de qué le vaya a pasar a esa malla despues (un
solver FEM suele ser tan sensible al peor elemento como al promedio).

**Recomendación práctica para el pipeline**: no hay una técnica
universalmente mejor; ambas se complementan por sus garantías
distintas, no por ser intercambiables. Un pipeline razonable corre
ambas por separado sobre la malla ORIGINAL (nunca encadenadas a
ciegas) y se queda con el resultado de mejor `minSJ` para cada caso —
o, si se necesita la garantía de "nunca empeora" sobre lo que ya se
tiene, usa la optimización como paso final.

**Lo que ninguna de las dos puede resolver**: cuando el elemento
pobre está dominado por vértices de frontera (esquina cóncava) o
necesita corrección coordinada multi-punto (pared delgada), hace falta
una tercera técnica genuinamente distinta — mover la frontera misma de
forma controlada (manteniendo la geometría real, p.ej. reubicación
tangencial a lo largo de la superficie), o resolver un problema de
optimización conjunto sobre varios puntos a la vez en vez de uno por
uno. Queda fuera del alcance de esta sesión, documentado para quien
continúe.

## 6. Siguiente paso

Dos técnicas de reparación implementadas, medidas y comparadas
honestamente — ninguna resuelve todos los casos, y ahora se entiende
*por qué* en cada caso (dominado por frontera vs. necesita corrección
coordinada). La continuación natural es una tercera técnica que ataque
esas dos limitaciones específicas: optimización conjunta multi-punto
(no secuencial) para el caso de pared delgada, y reubicación tangencial
de frontera (preservando la geometría real) para el caso de esquina
cóncava.
