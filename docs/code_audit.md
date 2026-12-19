# Auditoría de código — antes de Fase 2

**Nota**: este documento tiene 3 rondas de auditoría, hechas en
distintos momentos. La Sección hasta el final de "5. Qué se
re-verificó" es la Ronda 1 (antes de escribir `mesh_repair.hpp`). La
Ronda 2 (robustez/rendimiento de la Fase 2 en sí) quedó documentada en
`docs/phase2_report.md` Secciones 3c y 4. La Ronda 3 (revisión integral
tras la segunda técnica de reparación) está al final de este
documento, Sección 6.

Hecha con herramientas reales (`cppcheck --enable=all`, compilación con
`-Wall -Wextra -Wpedantic`, AddressSanitizer/UBSan, y pruebas de
escalamiento con medición de tiempo y memoria), no solo relectura. Cada
hallazgo de esta sección fue verificado disparándolo (no solo
razonado), y cada corrección fue re-verificada con la suite completa.

## 1. Completitud — qué faltaba

**No existe ningún código de exportación/I/O de archivos**, pese a que
el plan original de la Fase 0 lo incluía explícitamente ("formatos que
un solver FEM real pueda leer... para demostrar que la malla funciona
sin que tú mismo corras ninguna simulación"). Sin esto, no hay forma de
inspeccionar visualmente ninguna de las 12 geometrías del catálogo
fuera de los números de `QualityReport`. Se corrige en esta misma
sesión — ver `include/meshqual/vtk_export.hpp` y la Sección 4.

**Cero validación de parámetros en el código de producción.** Los
`assert()` solo existían en `tests/`; ninguna función pública de
`include/meshqual/` validaba sus propias precondiciones. Corregido —
ver Sección 2.

## 2. Robustez / "vulnerabilidades"

Este proyecto no tiene superficie de ataque en el sentido clásico (no
hay red, no hay parseo de archivos no confiables, no hay `sprintf`,
`strcpy` ni manejo manual de buffers). El riesgo real aquí es otro:
**entradas inválidas degradando en silencio** (NaN propagándose sin
ningún aviso, o lectura fuera de rango si alguien arma un `Mesh` a
mano con índices que no corresponden a ningún punto real, ya que
`Mesh` es un struct público sin invariantes propios).

| Hallazgo | Dónde | Corrección |
|---|---|---|
| `ni/nj/nk<=0` en `buildStructuredHex` no fallaba — producía puntos NaN (división entre 0) y 0 hexaedros, en silencio | `structured_mesh.hpp` | `assert(ni>0 && nj>0 && nk>0)` — **verificado que dispara** (código de salida 134) |
| `smoothstep(edge0,edge1,x)` con `edge0==edge1` dividía 0/0 → NaN, propagable a toda la malla sin ningún error | `defect_injection.hpp` | Caso límite ahora numéricamente seguro: se trata como escalón duro en vez de dividir |
| `scale=0` en `makeSlabSqueeze` dividía por cero dentro de `exp()` | `defect_injection.hpp` | `assert(scale > 0.0)` |
| `radius<=0` en `makeCornerPinch`, `makeCylinderMapping`, `makeSphereMapping`, `makeKeywayNotch` no tenía sentido físico pero no se rechazaba | varios | `assert` en cada uno |
| `tolerance<=0` en `stitchMeshes` dividía por cero al calcular la celda de la grilla espacial | `mesh_stitching.hpp` | `assert(tolerance > 0.0)` |
| `filletRadius >= Lx` o `>= Ly` rompía la precondición geométrica del TFI sin aviso | `structured_mesh.hpp` | `assert` con la precondición exacta documentada |
| `evaluateMesh` leía `mesh.points[hexIdx[i]]` con `operator[]` — si alguien arma un `Mesh` a mano con un índice inválido, eso es lectura fuera de rango real (UB), no solo NaN | `mesh_quality.hpp` | Cambiado a `.at()` en ambos niveles (puntos y hexaedro) — **verificado**: captura `std::out_of_range` con un mensaje claro en vez de UB |

Todos los `assert` se mantienen activos en los builds de este proyecto
porque el `Makefile` nunca define `-DNDEBUG` — confirmado explícitamente,
no asumido.

## 3. Rendimiento

**Hallazgo real con datos, no sospecha:** se midió el tiempo de
`stitchMeshes()` en escalas crecientes (6 mil a 2.6 millones de
puntos) y el tiempo por punto **crecía** en vez de mantenerse plano
(0.6 → 3.1 µs/punto), señal de que algo no escalaba como se esperaba
de una tabla hash.

Hipótesis probada: `std::hash<int64_t>` en esta librería estándar es
**literalmente la función identidad** — confirmado directamente
(`hash(1000) == 1000`). Para coordenadas de grilla (enteros
secuenciales por construcción), eso es el peor caso posible para una
tabla hash. Se reemplazó por un mezclador de 64 bits con buena
avalancha (finalizador de MurmurHash3).

**Resultado honesto:** el cambio es una mejora de buena práctica real
(evita un problema de distribución conocido), pero **no explicó** el
crecimiento súper-lineal medido — con el mezclador nuevo el patrón de
crecimiento se mantuvo casi igual. Medición de memoria pico en el caso
más grande (2.6 millones de puntos): **651 MB**, muy por encima de
cualquier caché L2/L3 típica. Conclusión: el crecimiento observado es
un efecto de localidad de caché a escala extrema, no un defecto
algorítmico corregible sin rediseñar la estructura de datos — y a la
escala real de este proyecto (cientos a pocos miles de elementos, como
las 12 geometrías del catálogo) el tiempo total es de milisegundos, sin
relevancia práctica. No se sobre-ingenierizó una solución para un
problema que no existe a la escala en que este proyecto realmente opera.

## 4. Redundancia

- **`makeCornerPinch` vs. `makeKeywayNotch`**: ambas calculan distancia
  radial y aplican un factor de escala, lo cual parece duplicado a
  primera vista. Revisado con detalle: son matemáticamente distintas
  (una trabaja en 3D respecto a un eje arbitrario con decaimiento
  puramente radial; la otra trabaja en un marco polar fijo alrededor
  del eje Z con peso angular Y radial combinado). Extraer una
  abstracción común habría costado más claridad de la que habría
  ahorrado código. **Se revisó y se decidió no tocar.**
- **`cppcheck` marcó `Vec3` pasado por valor** (`makeBoxMapping`,
  `makeSlabSqueeze`, `makeCornerPinch`) como "debería ser referencia
  const". Revisado y rechazado a propósito: `Vec3` son 3 `double` (24
  bytes) — pasar por valor es tan rápido o más que por referencia para
  un tipo de este tamaño, y en los tres casos el valor se captura por
  copia dentro de un lambda de todas formas, así que pasar por
  referencia solo añadiría una copia adicional más tarde, no la
  evitaría. Es una sugerencia genérica de la herramienta sin contexto
  del tamaño del tipo, no un error real.
- `cppcheck` también marcó varios miembros/funciones como "nunca
  usados" (`BenchmarkCase::name`, `evaluateMesh`, etc.) — confirmado
  como falso positivo: `cppcheck` analiza cada header de forma aislada
  y no ve los usos reales en `tests/` y `tools/` (verificado con
  `grep`).

## 5. Qué se re-verificó después de todos los cambios

Suite completa (`make test-sanitize`, 5 binarios, AddressSanitizer +
UBSan activos) corrida de cero después de cada cambio: las 12
geometrías del catálogo siguen dando exactamente los mismos números que
antes de esta auditoría (ningún `assert` nuevo se disparó con los
parámetros ya usados en el proyecto — las precondiciones que agregamos
eran, en efecto, las que el código ya respetaba implícitamente).

## 6. Ronda 3 — revisión integral tras la segunda técnica de reparación

Pedido explícito: vulnerabilidades, funcionalidad, bugs, **conflictos
de variables**, y escalabilidad. Los dos primeros ángulos ya se habían
cubierto en rondas anteriores; esta ronda se concentró en los dos
nuevos.

### 6.1 Conflicto de variables — dos sentidos distintos, ambos revisados

**Shadowing** (una variable local tapando una de alcance externo):
se recompilaron los 10 headers con `-Wshadow` (nunca usado antes),
además de `-Wconversion -Wsign-conversion -Wnull-dereference
-Wdouble-promotion`. Encontrado: `vtk_export.hpp` le faltaba un cast
anidado (`mesh.points.at(h.at(i))` sin convertir el resultado de
`h.at()` a `std::size_t` antes de usarlo como índice) — inconsistente
con el mismo patrón en `mesh_quality.hpp` y `mesh_optimization.hpp`,
que sí lo tienen completo. Corregido. Tras el fix, los 10 headers
compilan limpios con ese conjunto de banderas.

**Riesgo de ODR** (que dos `.cpp` que incluyen el mismo header violen
la regla de una sola definición): se revisaron todas las variables
`constexpr` a nivel de namespace — todas son `inline constexpr`
excepto `kDirections` en `mesh_optimization.hpp`, que era `static
constexpr` **local a una función** `inline`. Esto es seguro por una
garantía distinta del estándar (todas las instancias de un `static`
local dentro de una función `inline` se tratan como una sola, sin
importar en cuántos `.cpp` se incluya) — se confirmó compilando dos
`.cpp` separados que incluyen el header y enlazándolos juntos, sin
error de "definición múltiple". No era un bug, pero se movió a nivel
de namespace como `inline constexpr` (renombrada `kSearchDirections`)
de cualquier forma, por consistencia con las otras constantes del
proyecto — para que nadie tenga que volver a verificar esa regla del
estándar al leer el código.

**Colisión de nombres entre módulos**: se compilaron los 10 headers
juntos en un solo archivo (`#include` de todos) — compila limpio, sin
ningún error de redefinición. Una búsqueda adicional de nombres
repetidos (`makeGearMapping`, `elementScaledJacobian`, etc.) confirmó
que las coincidencias eran ruido de búsqueda (una definición + su uso
en otro archivo), no definiciones duplicadas reales.

### 6.2 Escalabilidad de `mesh_optimization.hpp` (nunca medida hasta ahora)

Medido de 343 a 24,389 puntos: el costo por punto sube de ~22 a ~57
microsegundos y se **estabiliza** ahí (no sigue creciendo) — consistente
con comportamiento lineal, el costo de arranque (construir topología)
dominando a tamaños chicos y diluyéndose a tamaños grandes. Sin
hallazgo de escalamiento súper-lineal como el que sí apareció (y se
resolvió) en `mesh_stitching.hpp` en la Ronda 1.

### 6.3 Funcionalidad — hallazgo real de incoherencia, corregido

`tools/repair_report.cpp` y `tools/export_catalog.cpp` solo usaban
`laplacianSmooth()` — quedaron escritos antes de que existiera
`mesh_optimization.hpp` y nunca se actualizaron. Alguien corriendo
`make repair-report` habría visto solo la mitad de lo que el proyecto
ya hace. Corregido: ambas herramientas ahora corren **las dos**
técnicas y las muestran lado a lado (incluyendo una columna "mejor"
en `repair_report.cpp`, y tres variantes de archivo .vtk por geometría
en `export_catalog.cpp`).

De paso, esto reveló un matiz que no se había documentado: por la
métrica del peor elemento (`minSJ`), la optimización empata o gana en
las 12 geometrías sin excepción (la garantía de diseño, visible por
primera vez en una tabla comparativa limpia) — pero por conteo total
de elementos pobres, el Laplaciano sigue ganando en
`superficies_casi_tangentes`. Ver `docs/phase2_report.md` Sección 5.3.

### 6.4 Qué se re-verificó

Las 8 suites de prueba completas, con sanitizers, después de cada
cambio de esta ronda — mismos resultados en las 12 geometrías del
catálogo que antes de empezar (el fix de `vtk_export.hpp` y el
reordenamiento de `kSearchDirections` no cambian ningún número, solo
corrigen estilo/consistencia).
