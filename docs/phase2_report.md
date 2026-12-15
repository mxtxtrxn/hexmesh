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

## 3. Resultado real sobre los 3 casos nasty — con el hallazgo negativo incluido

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

## 4. Completitud adicional en esta misma sesión (antes de empezar la Fase 2)

Antes de este módulo se hizo una auditoría completa del código
existente — ver `docs/code_audit.md` para el detalle completo
(hallazgos de robustez, el hallazgo real de rendimiento en
`mesh_stitching.hpp`, y las decisiones explícitas de no tocar ciertas
cosas que una herramienta marcó pero que resultaron ser falsos
positivos o decisiones de diseño correctas). También se cerró un hueco
de completitud detectado ahí: no existía ninguna forma de exportar una
malla para inspección visual. `vtk_export.hpp` exporta a VTK legacy
ASCII (sin dependencias), incluyendo el Scaled Jacobian por elemento
como campo de color — `make export-catalog` exporta las 12 geometrías
del catálogo de un tiro a `vtk_output/*.vtk`.

## 5. Siguiente paso

Implementar la segunda técnica (optimización local de posiciones de
nodo, maximizando el Scaled Jacobian mínimo local en vez de solo
promediar posiciones) específicamente para resolver el tipo de caso
que el suavizado Laplaciano no pudo: distorsión concentrada alrededor
de una sola característica geométrica.
