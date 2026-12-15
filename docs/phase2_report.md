# Fase 2 - Reparacion de malla

## 1. Infraestructura nueva: topologia de frontera

Para saber que puntos se pueden mover sin alterar la geometria real de
la pieza, hizo falta construir algo que ningun modulo anterior
necesitaba: la topologia de caras. Una cara es de **frontera** si
pertenece a exactamente un hexaedro; es **interior** si la comparten
dos. Un punto es de frontera si toca al menos una cara de frontera.

Verificado con numeros calculables a mano antes de confiar en nada mas:
un cubo estructurado 6x6x6 tiene una grilla de puntos 7x7x7 = 343; los
interiores son 5x5x5 = 125; la frontera, 343-125 = 218. `findBoundaryPoints()`
da exactamente esos tres numeros. Tambien se verifico que todo punto
interior de una grilla regular tiene exactamente 6 vecinos (arriba,
abajo, y los 4 laterales).

## 2. Tecnica 1: suavizado Laplaciano restringido

Cada punto interior se mueve hacia el promedio de sus vecinos, varias
iteraciones. Los puntos de frontera **nunca se mueven** (verificado bit
a bit: tras 20 iteraciones sobre un caso real, las coordenadas quedan
identicas). Implementado en `laplacianSmooth()` (`mesh_repair.hpp`).

## 3. Resultado real de Laplaciano sobre los 3 casos nasty (medicion original)

| Caso | minSJ antes->despues | avgSJ antes->despues | pobres antes->despues |
|---|---|---|---|
| Esquina concava aguda | 0.449 -> **0.126** (empeoro) | 0.962 -> 0.958 | 6 -> 6 |
| Pared delgada junto a barreno | 0.311 -> 0.303 (casi igual) | 0.904 -> 0.944 | 72 -> 32 |
| Superficies casi tangentes | 0.108 -> 0.203 | 0.754 -> 0.935 | 264 -> 28 |

En ningun caso aparecieron elementos invalidos nuevos (garantia del
algoritmo: desplazamiento acotado al promedio de vecinos). Pero la mejora
**no es uniforme**, y uno de los tres casos empeora en su peor elemento.

Se confirmo que no es falta de iteraciones: hasta 200 iteraciones la
esquina concava converge a minSJ ~0.126 estable. La causa: distorsion
muy concentrada y espacialmente correlacionada; promediar con vecinos
igual de deformados redistribuye el defecto pero no lo corrige.

Esto motivo la segunda tecnica planificada desde Fase 0.

## 4. Tecnica 2: optimizacion local de posiciones de nodo (completitud Fase 2)

Implementada en `optimizeNodePositions()` (`mesh_repair.hpp`).

Estrategia: para cada nodo interior, busqueda por patron (coordinate
search) en +/-paso sobre (x,y,z), aceptando solo movimientos que mejoran
el **Scaled Jacobian minimo** entre los hexaedros que tocan ese nodo.
No mueve frontera. El paso inicial se deriva de la longitud promedio de
arista local (10%), y se reduce cuando no hay mejora.

Pipeline `repairMesh()`:
- ejecuta candidatos (solo optimizacion, solo Laplaciano, Laplaciano+optimizacion,
  optimizacion+Laplaciano+optimizacion);
- selecciona el mejor resultado por criterio lexicografico (minSJ, luego avgSJ,
  luego menos elementos pobres);
- nunca devuelve un resultado peor que el original segun ese criterio.

Razon del selector: como mostro la medicion de la seccion 3, Laplaciano
puede degradar minSJ en distorsion concentrada; el selector evita
regresiones.

## 5. Resultado real del pipeline completo (medido)

Medicion con `test_phase2_optimization` (build O2, g++ MinGW):

| Caso | minSJ antes->despues | avgSJ antes->despues | pobres antes->despues | invalidos antes->despues |
|---|---|---|---|---|
| Esquina concava aguda | 0.4488 -> 0.4488 | 0.9618 -> 0.9618 | 6 -> 6 | 0 -> 0 |
| Pared delgada junto a barreno | 0.3109 -> 0.3109 | 0.9041 -> 0.9041 | 72 -> 72 | 0 -> 0 |
| Superficies casi tangentes | 0.1084 -> 0.2464 | 0.7538 -> 0.8097 | 264 -> 108 | 0 -> 0 |

Comparacion especifica esquina concava (el caso dificil de la Tecnica 1):
- base: minSJ = 0.4488
- solo Laplaciano: minSJ = 0.1296 (empeora)
- Laplaciano + optimizacion (pipeline con selector): minSJ = 0.4488 (no degrada; evita la regresion)

## 6. Lectura honesta

- La Tecnica 2 + selector **elimina la regresion** que Laplaciano producia
  en la esquina concava y **mejora claramente** el caso de superficies
  casi tangentes (minSJ +128% relativo, pobres -59%).
- En pared delgada y esquina concava el minimo global no sube respecto al
  original con este esquema local simple; la distorsion concentrada sigue
  siendo dificil. El resultado se mantiene seguro (0 invalidos, sin
  degradacion) pero la mejora de minSJ queda como trabajo futuro
  (p. ej. optimizacion con paso adaptativo por elemento, o untangling
  dirigido por gradiente de calidad).
- La frontera permanece intacta en todos los casos (verificado por test).

## 7. Estado

Fase 2 completada a nivel funcional:
- Topologia de frontera + Laplaciano restringido implementados y probados.
- Optimizacion local de nodos implementada y probada.
- Pipeline `repairMesh()` combina tecnicas y evita regresiones.
- Pruebas: `tests/test_mesh_repair.cpp` y `tests/test_phase2_optimization.cpp`.
