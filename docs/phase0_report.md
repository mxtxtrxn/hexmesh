# Fase 0 — Reporte de cimentación del proyecto

Estado: en progreso. Este documento se actualiza cada vez que cambia una
decisión o se completa un entregable. No se borra historial: lo que
queda obsoleto se marca como **[SUPERADO]**, no se elimina.

Ubicación de archivos en este repositorio: todos los `.hpp` referidos
por nombre en este documento están en `include/meshqual/`, las pruebas
en `tests/`, la herramienta de reporte en `tools/`.

## 1. Restricciones vigentes del proyecto

- Sin simulación física (el proyecto es pre-procesamiento de malla, no
  resuelve ninguna EDP).
- Entorno de desarrollo **sin acceso a internet**.
- **Solo librería estándar** del lenguaje elegido (sin Eigen, Boost,
  CGAL, libigl, Gmsh, OpenCASCADE, pybind11, numpy, etc.).
- Lenguaje: C++17 estándar. Build con `g++`/`clang++` + `make` (sin
  CMake ni gestor de paquetes).

## 2. Mapa de familias de métodos (hex meshing)

| Familia | Idea central | Trade-off conocido |
|---|---|---|
| Octree / grid-based | Grilla cartesiana recortada en el borde | Robusto y automático; calidad pobre en el contorno |
| Polycube | Deformar la geometría a cubos, mallar, mapear de regreso | Bueno en formas simples; la descomposición en polycube válida sigue siendo semi-manual en geometrías complejas |
| Frame-field guided | Campo de direcciones que guía singularidades | Estado del arte conceptual; la parametrización que induce malla puramente hexaédrica sigue siendo un problema abierto |
| Sweeping / submapping | Extruir malla 2D o bloques estructurados manuales | Excelente calidad cuando aplica; no generaliza a formas arbitrarias |

## 3. Papers ancla (leídos o por leer completos, no solo abstract)

1. Gao, X.; Jakob, W.; Tarini, M.; Panozzo, D. (2017). *Robust
   Hex-Dominant Mesh Generation using Field-Guided Polyhedral
   Agglomeration.* ACM Transactions on Graphics, 36(4).
2. *Hex-Mesh Generation and Processing: A Survey.* ACM Transactions on
   Graphics, 42(2), 2023 (arXiv:2202.12670). Es el índice/mapa de
   referencias cruzadas del campo — usarlo para encontrar más papers
   según se necesiten, no releer entero de una sola vez.
3. *Hex Me If You Can* / benchmark HEXME (arXiv:2111.10295). Define la
   taxonomía de geometrías "simple / nasty / industrial" que usamos
   como base para nuestro propio set de benchmark (Sección 5).
4. Armstrong, C. G. et al. *Common themes in multi-block structured
   quad/hex mesh generation.* 24th International Meshing Roundtable
   (IMR24), 2015.
5. Blacker, T. (2000). *Meeting the challenge for automated conformal
   hexahedral meshing.* Proceedings of the International Meshing
   Roundtable. (Origen citado del término "holy grail of mesh
   generation", referenciado por casi todo el campo posterior.)
6. Reporte técnico de Sandia National Labs sobre **Sculpt** (mallador
   grid-based/overlay de Sandia): identifica y colapsa aristas/caras
   para mejorar calidad, seguido de suavizado por optimización local —
   es el precedente directo de nuestra estrategia de reparación
   (Fase 2), con una métrica de Jacobiano escalado modificada para
   elementos degenerados.
7. Proyecto HEXTREME (ERC, grupo de J.-F. Remacle / Gmsh): reporta
   haber resuelto parcialmente el "problema abierto de Schneiders"
   (sin solución por más de 10 años) para hexahedrizar ciertas
   cavidades pequeñas. Evidencia de que el campo sigue avanzando de
   forma incremental, no estancado.

## 4. Decisión de método base de generación

### 4.1 Decisión original — **[SUPERADA]**

Usar Gmsh (API de Python) para generar la malla "cruda" de mala
calidad conocida, y FreeCAD para modelar las 12 geometrías de
benchmark, exportadas a STEP.

**Por qué quedó superada**: ambas son herramientas externas que
requieren instalación; bajo la restricción de "sin internet, solo
librería estándar" no se pueden usar si no están ya presentes, y
parsear STEP sin un kernel como OpenCASCADE es inviable escribirlo
desde cero en tiempo razonable.

### 4.2 Decisión vigente

- Las geometrías del benchmark se definen **paramétricamente en
  código** (sin pasar por ningún archivo CAD): una función
  `(u, v, w) ∈ [0,1]³ → Vec3` por geometría.
- Un **generador de malla estructurada propio**
  (`structured_mesh.hpp`) evalúa esa función en una grilla uniforme y
  construye los hexaedros. Ver `buildStructuredHex()`.
- Para recrear los defectos de calidad que la literatura reporta en
  malladores octree reales (mala calidad en esquinas cóncavas,
  paredes delgadas), se usa **inyección de deformación controlada**
  sobre estas mallas estructuradas, en vez de depender de un mallador
  octree genérico real (ese sería, en sí mismo, un proyecto de años).
  ✅ Implementado en `defect_injection.hpp` (jitter aleatorio, slab
  squeeze, corner pinch) — ver Sección 6 y 8 para hallazgos y
  limitaciones conocidas.

**Justificación metodológica** (no es solo un parche por la
restricción): aísla el algoritmo de reparación de las idiosincrasias
de una herramienta externa específica, y hace que cada caso de prueba
sea 100% reproducible con una sola función matemática documentada.

## 5. Métricas de calidad y umbrales (vigente, sin cambios)

Fuente: librería Verdict (estándar de facto, usada por VTK, Cubit).

| Métrica | Rango completo | Rango aceptable |
|---|---|---|
| Scaled Jacobian | [-1, 1] | [0.5, 1] |
| Shape | [0, 1] | [0.3, 1] |
| Skew | [0, 1] | [0, 0.5] |
| Aspect Ratio | [1, ∞) | [1, 4] |

Regla dura: scaled Jacobian ≤ 0 ⇒ elemento inválido (mapeo no
inyectivo). Implementado y probado en `mesh_quality.hpp`.

**Pendiente**: solo Scaled Jacobian está implementado. Shape, Skew y
Aspect Ratio quedan para cuando se necesiten (no bloquean el criterio
de éxito actual, que se define únicamente sobre Scaled Jacobian).

## 6. Set de geometrías de benchmark — estado

Taxonomía adoptada de HEXME: simple / mecánica típica / "nasty".

| # | Geometría | Categoría | Estado |
|---|---|---|---|
| 1 | Cubo unitario | Simple | ✅ Implementado y probado (`makeBoxMapping`) |
| 2 | Caja rectangular (dimensiones arbitrarias) | Simple | ✅ Implementado y probado |
| 3 | Cilindro sólido | Simple | ✅ Implementado y probado (mapeo elíptico; ver limitación conocida documentada en `structured_mesh.hpp`) |
| 4 | Esfera | Simple | ✅ `makeSphereCase()` — mapeo cubo→bola (generalización 3D del mapeo elíptico). minSJ=0.10, 0 inválidos |
| 5 | Caja con fillet (redondeo de arista) | Simple | ✅ `makeBoxWithFilletCase()` — vía TFI/Coons patch. avgSJ=0.98, 0 inválidos |
| 6 | Brida con barreno | Mecánica típica | ✅ `makeFlangeWithHoleCase()` — mapeo polar directo circulo→cuadrado. minSJ=0.71, 0 inválidos, 0 pobres (simplificado a un barreno central, ver nota en el código) |
| 7 | Eje con cuñero (keyway) | Mecánica típica | ✅ `makeShaftWithKeywayCase()` — notch localizado sobre el cilindro base. 0 inválidos |
| 8 | Soporte en L | Mecánica típica | ✅ `makeLBracketCase()` — 2 bloques fusionados (`mesh_stitching.hpp`). avgSJ=1.0 exacto, 0 inválidos |
| 9 | Engranaje simple | Mecánica típica | ✅ `makeGearCase()` — anular, mapeo polar directo, 12 dientes. 0 inválidos, 0 pobres |
| 10 | Pared delgada junto a barreno | Nasty | ✅ `makeThinWallNearHoleCase()` — minSJ=0.31, 12% pobres, 0 inválidos |
| 11 | Esquina cóncava aguda | Nasty | ✅ `makeSharpConcaveCornerCase()` — minSJ=0.45, 1% pobres, 0 inválidos |
| 12 | Superficies casi tangentes | Nasty | ✅ `makeNearTangentSurfacesCase()` — minSJ=0.11, 31% pobres, 0 inválidos (el más severo, a propósito) |

## 7b. Módulo de inyección de defectos — hallazgos (medidos, no asumidos)

`defect_injection.hpp` ofrece tres generadores sobre un campo de
desplazamiento aplicado a una malla ya válida: `makeRandomJitter`
(ruido genérico), `makeSlabSqueeze` (compresión hacia un plano, simula
pared delgada) y `makeCornerPinch` (atracción hacia un eje, simula
esquina cóncava). Dos hallazgos relevantes salieron de probarlos, no de
diseñarlos:

1. **Un `slab squeeze` alineado con un eje de la grilla estructurada no
   degrada nada** (Scaled Jacobian se queda en 1.0 exacto): comprimir a
   lo largo del propio eje de la malla solo reespacía capas, cada
   hexaedro se queda como caja perfecta. Para simular una pared delgada
   real hace falta un plano **oblicuo** respecto a la grilla — así sí
   aparece corte (shear) real y la calidad cae de forma medible
   (verificado: avgSJ 1.0 → 0.60 con un plano oblicuo de prueba).
2. **`makeCornerPinch` con `pullStrength` entre 0 y 1 nunca invierte
   elementos**, sin importar qué tan alto sea dentro de ese rango — el
   campo es radialmente monótono y nunca cruza el eje. Para generar
   elementos inválidos de verdad (útil como caso de estrés del futuro
   módulo de reparación) hace falta `pullStrength > 1.0`, que sí dobla
   la malla sobre el eje.

Ambos quedan documentados como comentarios en el propio código, no solo
aquí, para que no se repita la sorpresa la próxima vez que alguien use
estas funciones.

### 7c. Integración: las 3 geometrías "nasty" ya existen (`benchmark_geometries.hpp`)

Calibradas por barrido de parámetros (no a ojo), con un perfil de
severidad graduado a propósito:

| Caso | minSJ | % elementos pobres | Inválidos |
|---|---|---|---|
| Esquina cóncava aguda | 0.45 | 1.0% | 0 |
| Pared delgada junto a barreno | 0.31 | 12.0% | 0 |
| Superficies casi tangentes | 0.11 | 30.6% | 0 |

Dos hallazgos adicionales de esta calibración:

1. En `makeSlabSqueeze`, el parámetro `scale` necesita ser **comparable
   al espaciado de la grilla local**, no mucho menor: con `scale`
   bastante por debajo del tamaño de elemento, el campo decae tan rápido
   que casi ningún punto de la malla cae dentro de la zona de efecto
   significativo, y el defecto prácticamente desaparece.
2. En `makeCornerPinch`, con `pullStrength <= 1.0` el campo (puramente
   radial, sin variación angular) nunca baja de `minSJ ≈ 0.57–0.6`, sin
   importar el radio ni la resolución — no genera corte angular local.
   Para la esquina cóncava se usó `pullStrength = 1.05` (apenas por
   encima de 1.0): esto es defendible, no solo conveniente, porque una
   esquina cóncava aguda real a veces sí produce elementos invertidos
   que requieren destrabado ("untangling"), no solo suavizado.

`allBenchmarkCases()` devuelve las 10 geometrías (7 simples + 3 nasty)
en un solo catálogo; `benchmark_report.cpp` (`make report`) imprime la
tabla de calidad de las 10 de un tiro.

### 7d. Geometrías "simples" restantes — cerradas en esta revisión

| Caso | Técnica | minSJ | avgSJ | Inválidos |
|---|---|---|---|---|
| Esfera | Mapeo cubo→bola (generalización 3D del mapeo elíptico) | 0.10 | 0.71 | 0 |
| Caja con fillet | TFI / Coons patch | 0.40 | 0.98 | 0 |
| Eje con cuñero | Notch localizado sobre cilindro base | 0.11 | 0.86 | 0 |
| Engranaje simple | Mapeo polar directo, anular | 0.58 | 0.73 | 0 |

Tres hallazgos reales de esta ronda:

1. **El engranaje NO debe reusar `makeCylinderMapping`.** El primer
   intento (modular por ángulo sobre el cilindro ya construido) dio
   hasta 252 elementos inválidos: el mapeo elíptico del cilindro tiene
   líneas de grilla que siguen el cuadrado original, no círculos
   concéntricos, así que modular un patrón periódico por ángulo sobre
   esas líneas lo rompe. La solución fue un mapeo **polar directo**,
   sin singularidad porque el engranaje es anular (tiene buje central,
   nunca llega a r=0) — esto es además más realista que un disco sólido.
2. **El cuñero sí necesita calibración por barrido**: `depth > ~0.13`
   (con la resolución de referencia) empieza a invertir elementos;
   `depth = 0.12` es el máximo que se mantiene 100% válido.
3. **El TFI de la caja con fillet tenía un bug real de orientación**,
   detectado ANTES de construir la malla 3D: la curva `top()` iba en
   sentido contrario al que la fórmula TFI exige (debe recorrerse
   P01→P11, igual que `bottom()` recorre P00→P10). El síntoma fue que
   `tfi(0,t)` no reproducía `left(t)` — se verificó explícitamente esa
   igualdad antes de construir nada en 3D, que es como se encontró el
   error con una fracción del esfuerzo que hubiera costado depurar una
   malla ya distorsionada.

### 7e. [SUPERADO] Lo que quedaba pendiente tras la ronda anterior

Esta sección documentaba por qué #6 y #8 no estaban en el alcance de
esa ronda (ambas necesitaban multi-bloque, que no existía todavía). Se
deja el razonamiento por historial; ambas quedaron resueltas en la
ronda siguiente — ver 7f y 7g.

### 7f. `mesh_stitching.hpp` — multi-bloque (nueva infraestructura)

Fusiona varias mallas estructuradas en una sola, uniendo por hashing
espacial (celdas de tamaño = tolerancia) los puntos que coinciden
dentro de una tolerancia, para que los hexaedros de bloques distintos
compartan el MISMO índice de nodo en la interfaz, no solo coordenadas
iguales por casualidad.

**Requisito que no es opcional**: los bloques a pegar deben tener la
misma resolución (mismo número de divisiones) a lo largo de la cara
compartida — si no, la interfaz queda "no conforme" (huecos/T-junctions)
y `stitchMeshes()` no lo detecta por sí solo. Verificado con el caso más
simple posible (2 cajas 1×1×1 pegadas) antes de usarlo en algo complejo:
se fusionaron exactamente los 25 puntos de la cara compartida, cero
elementos perdidos, y se confirmó que el nodo compartido conecta
hexaedros de ambos bloques (no solo que están cerca).

### 7g. Las últimas 2 geometrías — cerradas con la nueva infraestructura

| Caso | Técnica | minSJ | avgSJ | Inválidos |
|---|---|---|---|---|
| Brida con barreno | Mapeo polar directo (igual familia que el engranaje, pero con la fórmula de distancia al borde de un cuadrado `L/max(\|cos θ\|,\|sin θ\|)` en vez de modulación de dientes) | 0.71 | 0.91 | 0 |
| Soporte en L | 2 bloques (`makeBoxMapping`) fusionados con `stitchMeshes()` | 1.00 | 1.00 | 0 |

Simplificación deliberada en la brida: **un solo barreno central**, no
varios barrenos de perno en patrón circular como tendría una brida
real — modelar varios agujeros discretos en una sola malla estructurada
necesitaría un bloque anular por cada barreno, multi-bloque bastante
más elaborado. Se documenta la simplificación en el propio código
(`makeFlangeWithHoleMapping`), no se oculta.

**Con esto, las 12 geometrías del benchmark original quedan completas**
(7 simples + 2 "mecánica típica" + 3 nasty). `allBenchmarkCases()` las
trae todas; `make report` imprime la tabla completa de un tiro.

## 7. Entregables de la Fase 0 — estado real (auditado)

| Entregable | Estado |
|---|---|
| Revisión de literatura por familias + papers ancla | ✅ Este documento, Secciones 2–3 |
| Acta de decisión del método base | ✅ Este documento, Sección 4 (actualizada tras el pivote) |
| Módulo de métricas de calidad (Scaled Jacobian) | ✅ `mesh_quality.hpp` + `test_mesh_quality.cpp`, probado con sanitizers |
| Evaluación agregada de una malla completa | ✅ `evaluateMesh()` / `QualityReport` en `mesh_quality.hpp` — **faltaba, se añadió en esta revisión** |
| Generador de malla base (reemplazo de Gmsh) | ✅ `structured_mesh.hpp` — **faltaba, se añadió en esta revisión** |
| 3 de 12 geometrías de benchmark | ✅ Cubo, caja, cilindro |
| Módulo de inyección de defectos controlados | ✅ `defect_injection.hpp` + `test_defect_injection.cpp` (jitter, slab squeeze, corner pinch), probado con sanitizers |
| Integrar inyección de defectos en las geometrías "nasty" (#10–12) | ✅ `benchmark_geometries.hpp` + `test_benchmark_geometries.cpp` |
| Infraestructura multi-bloque (`mesh_stitching.hpp`) | ✅ Sección 7f |
| Esfera, caja con fillet, eje con cuñero, engranaje simple (#4,5,7,9) | ✅ Sección 7d |
| Brida con barreno, soporte en L (#6, #8) | ✅ Sección 7g |

**La Fase 0, tal como se definió originalmente, queda completa, y las
12 geometrías del benchmark también.** No quedan pendientes de
geometría — el siguiente trabajo natural es el módulo de reparación
(Fase 2), usando las 3 geometrías "nasty" (y, si hace falta más
variedad, defectos inyectados sobre cualquiera de las 9 geometrías
"simples"/"mecánica típica") como material de prueba.
