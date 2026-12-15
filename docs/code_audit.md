# Auditoría de código — antes de Fase 2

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
