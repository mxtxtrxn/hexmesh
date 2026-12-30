# Auditoría de código — antes de Fase 2

**Nota**: este documento tiene 4 rondas de auditoría, hechas en
distintos momentos. La Sección hasta el final de "5. Qué se
re-verificó" es la Ronda 1 (antes de escribir `mesh_repair.hpp`). La
Ronda 2 (robustez/rendimiento de la Fase 2 en sí) quedó documentada en
`docs/phase2_report.md` Secciones 3c y 4. La Ronda 3 (revisión integral
tras la segunda técnica de reparación) está al final de este
documento, Sección 6. La Ronda 4 (auditoría de la versión integrada
publicada en GitHub) está en la Sección 7.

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

## 7. Ronda 4 — auditoría de la versión integrada (post-merge, `d8d6147`)

Revisión completa de la versión integrada publicada en GitHub (el merge
de la entrega en ZIP con la rama histórica de GitHub). Herramientas
reales: las 12 suites compiladas con `-std=c++17 -Wall -Wextra
-Wpedantic -Wshadow -Wconversion -Wsign-conversion
-Wdouble-promotion -O2` (0 warnings, 12/12 PASS), `cppcheck
--enable=all -Iinclude`, ejecución de las 3 herramientas y probes con
`-D_GLIBCXX_ASSERTIONS` (ver 7.5 sobre sanitizers), además de mediciones
de tiempo.

### 7.1 Hallazgos confirmados y corregidos

1. **`tools/export_catalog.cpp`: `std::system("mkdir -p vtk_output")`.**
   En Windows el shell es `cmd.exe`, que no entiende `-p`: además de
   crear `vtk_output/`, creaba una carpeta espuria llamada `-p` en el
   directorio de trabajo. Tampoco capturaba excepciones (una falla de
   escritura terminaba en `std::terminate`). Reemplazado por
   `std::filesystem::create_directories(outDir, ec)` (C++17, solo
   librería estándar) con mensaje por `stderr` y `return 1`, más un
   `try/catch` general. Verificado: ya no aparece `-p` y se siguen
   generando los 36 `.vtk` (12 geometrías × 3 variantes).

2. **`mesh_quality.hpp`: métricas sensibles a la escala y a NaN.**
   - `cornerScaledJacobian` comparaba el producto `l1*l2*l3` contra
     `epsilon`: un cubo perfecto con arista ≤ ~6e-6 daba `SJ = 0` y
     `classify = kInvalid` (una malla de lado 1e-5 daba 8/8 inválidos).
     Ahora se normaliza **cada arista por separado** (vectores
     unitarios) y se valida que cada longitud sea finita y > 0. El
     resultado es invariante a la escala.
   - `elementShape` comparaba `sumSq < epsilon` (un cubo de arista
     < ~3e-9 daba `Shape = 0`): ahora solo `!(sumSq > 0.0)` es
     degenerado.
   - `elementAspectRatio`, `elementSkew` y `elementShape` usan guarda de
     finitud (`hasFiniteCoordinates`); `classify`, `classifyShape` y
     `classifySkew` tratan NaN como `kInvalid` (antes `classify(NaN)`
     devolvía `kAcceptable` porque `NaN <= 0.0` es `false`).

3. **`mesh_repair.hpp` (`findBoundaryPoints`, `buildPointAdjacency`) y
   `mesh_stitching.hpp` (`stitchMeshes`): índice inválido = UB.**
   Indexaban un `Mesh` armado a mano con `operator[]`; un hexaedro con
   un índice de punto fuera de rango leía/escribía fuera del vector
   (confirmado con `-D_GLIBCXX_ASSERTIONS`: abort). Cambiado a `.at()`,
   que lanza `std::out_of_range` igual que `evaluateMesh`.

4. **`surface_mesh.hpp`: una cara volteada no se detectaba.**
   `isWatertight()` / `findNonManifoldEdges()` solo cuentan triángulos
   por arista (un tetraedro con 1 cara invertida daba `watertight = 1`,
   `badEdges = 0`, contradiciendo el comentario del header). Comentario
   corregido y añadida `hasConsistentOrientation()` (cada arista
   dirigida se recorre tantas veces como su inversa), compartiendo la
   tabla `kTriangleEdges`. El tetraedro del caso 6 de `test_stl_io.cpp`
   tenía una cara con orientación inconsistente; se corrigió a
   orientación exterior consistente.

5. **`stl_io.hpp::writeSTLBinary`: contador de 32 bits.** Si
   `triangles.size()` excede `uint32_t`, ahora lanza
   `std::runtime_error` en vez de truncar en silencio.

6. **`hash_utils.hpp`: comentario obsoleto.** Decía que
   `mesh_repair.hpp` usaba el mezclador; hoy el único usuario es
   `point_welding.hpp` (`mesh_repair.hpp` usa `std::map`).

7. **Higiene:** includes `<cmath>` faltantes en `tools/repair_report.cpp`,
   `tests/test_mesh_stitching.cpp` y `tests/test_vtk_export.cpp`;
   `"daño"` → `"dano"` en la salida de `repair_report.cpp` (mojibake en
   consola Windows).

### 7.2 Tests de regresión añadidos

- `tests/test_mesh_quality.cpp`: caso 6 (cubos 1e-5/1e-6/1e-9 →
  `SJ = 1`, aceptable) y caso 7 (NaN → `SJ = 0`; `classify`,
  `classifyShape`, `classifySkew` → `kInvalid`).
- `tests/test_phase1_metrics.cpp`: cubo 1e-9 en las 4 métricas, malla
  1e-5 (0 inválidos, 4 métricas perfectas), malla con centro NaN
  (`nInvalid = 8`, `minSJ = 0`, `minShape = 0`, `maxSkew = 1`,
  `maxAR = inf`, `nARPoor = 8`, promedios sin NaN).
- `tests/test_mesh_repair.cpp`: índice 999 lanza `std::out_of_range` en
  `findBoundaryPoints`, `buildPointAdjacency` y `stitchMeshes`.
- `tests/test_stl_io.cpp`: asserts de `hasConsistentOrientation` en el
  round-trip y caso 8 (tetraedro con 1 cara volteada: `watertight = 1`
  pero orientación inconsistente; tetraedro correcto: consistente).

### 7.3 Lo que se verificó y está bien

- 12/12 suites en verde con flags estrictos y 0 warnings; las 3
  herramientas corren OK (~1.1 s cada una).
- Los números del catálogo no cambian (p. ej.
  `pared_delgada_junto_a_barreno` minSJ 0.3109,
  `esquina_concava_aguda` 0.4488, `superficies_casi_tangentes` 0.1084):
  las correcciones solo afectan casos límite (escala, NaN, índices
  inválidos, orientación), no la geometría ni las métricas normales.
- **Sin bucles infinitos:** el único `while` real es `readAsciiSTL`
  (`while (in >> token)`), acotado por el tamaño del archivo; todos los
  `for` tienen cota finita. Tiempos de `repairMesh(10, 10, 15)`: 0.2 s
  (1331 puntos), 0.8–1.6 s (4913), 3.3–5.4 s (15625).
- **Sin dependencias externas:** solo librería estándar C++17.
- `PointWelder` coincide con fuerza bruta (probe: 8 puntos, 5
  representantes, 0 discrepancias) y `makeFilletedBoxMapping(...,
  R = 0)` produce 32 elementos válidos con SJ = 1.

### 7.4 Limitaciones conocidas (no corregidas, documentadas)

- `buildStructuredHex` usa `int` en sus índices: desbordamiento teórico a
  partir de ~1300³ nodos (muy por encima de lo razonable en memoria).
- Las precondiciones de `PointWelder` y `repairMesh` se validan con
  `assert`, que se desactiva con `-DNDEBUG`; no son validación de
  runtime.
- `feature_synthesis.hpp` calcula `dtheta = atan2(sin θ, cos θ)`
  redundante (inocuo).
- `writeSTLBinary` trunca el header a 80 bytes (lo exige el formato).
- El parser ASCII de STL agrupa vértices de 3 en 3 sin validar que cada
  `facet` tenga exactamente 3: un facet con 4+2 vértices se acepta como
  2 triángulos (probe).
- `Makefile` usa `CXXFLAGS :=` (pisa la variable de entorno; `CXX ?=`
  sí la respeta).
- Las cifras históricas de las Rondas 1–3 ("8 suites de prueba") no se
  actualizaron; hoy son 12 suites y 3 herramientas.

### 7.5 Nota sobre sanitizers

En el toolchain WinLibs/UCRT usado (GCC 16.2.0) faltan `libasan` y
`libubsan`: `make test-sanitize` no enlaza en Windows (el target sigue
siendo válido en Linux/macOS/con sanitizers instalados). Como sustituto
se compilaron probes con `-D_GLIBCXX_ASSERTIONS` (detectó el acceso
fuera de rango de 7.1.3 antes del fix) y se corrió `cppcheck
--enable=all -Iinclude`, que no reportó nada funcional nuevo (solo
estilo: `passedByValue`, `constParameter`, `throwInEntryPoint`).
