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
   (`<nombre>_repaired.vtk` junto a cada `<nombre>.vtk`, para comparar
   antes/después en el mismo visor).

## 5. Siguiente paso

Implementar la segunda técnica (optimización local de posiciones de
nodo, maximizando el Scaled Jacobian mínimo local en vez de solo
promediar posiciones) específicamente para resolver el tipo de caso
que el suavizado Laplaciano no pudo: distorsión concentrada alrededor
de una sola característica geométrica.
