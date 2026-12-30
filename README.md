# hexmesh-toolkit

Herramientas de pre-procesamiento y reparación de mallas hexaédricas
para análisis por elemento finito (FEM) — proyecto de tesis.

La generación automática de mallas hexaédricas de alta calidad para
geometrías arbitrarias sigue siendo, después de más de 30 años, uno de
los problemas abiertos de la mecánica computacional (ver
`docs/phase0_report.md` para las referencias). Este proyecto no
pretende resolverlo por completo — ataca una porción acotada y
honesta: dado que los malladores basados en grilla/octree son robustos
pero producen calidad pobre cerca de ciertas características
geométricas (esquinas cóncavas, paredes delgadas, superficies casi
tangentes), este repositorio construye (1) métricas de calidad
rigurosas, (2) un generador de malla estructurado propio con un
catálogo de geometrías de benchmark graduadas por severidad, (3) dos
técnicas de reparación que mejoran esa calidad de forma medible y
(4) la base de I/O para aceptar geometría real (STL).

## Restricción de diseño: cero dependencias externas

Todo el código usa **únicamente la librería estándar de C++17**. Nada
de Eigen, Boost, CGAL, libigl, Gmsh, OpenCASCADE. Esto fue una
restricción deliberada del proyecto (pensado para correr en un entorno
sin acceso a internet), no una limitación técnica — ver
`docs/phase0_report.md`, Sección 1, para el detalle. Como consecuencia,
compilar este proyecto no requiere descargar nada: solo un compilador
C++17 (`g++` o `clang++`) y `make`.

## Estado del proyecto

- **Fase 0** (cimentación: literatura, métricas, generador de malla
  estructurada, multi-bloque y catálogo de 12 geometrías de benchmark)
  completa — `docs/phase0_report.md`.
- **Fase 1** (métricas de calidad completas) completa:
  Scaled Jacobian, Shape (mean-ratio), Skew y Aspect Ratio en
  `mesh_quality.hpp`; `QualityReport`/`evaluateMesh()` extendidos;
  VTK exporta los 4 campos; pruebas en `tests/test_phase1_metrics.cpp`;
  resultados medidos en `docs/phase1_report.md`.
- **Auditoría de código** (3 rondas: robustez, rendimiento, redundancia,
  conflictos de variables y coherencia) documentada en
  `docs/code_audit.md`.
- **Fase 2** (reparación de malla): dos técnicas implementadas y
  comparadas con datos reales, no solo una. Suavizado Laplaciano
  (`mesh_repair.hpp`) funciona bien en distorsión difusa (hasta 10x
  menos elementos pobres) pero puede empeorar el peor elemento.
  Optimización local por búsqueda de patrón (`mesh_optimization.hpp`)
  nunca empeora, pero se queda atascada cuando el problema está en la
  frontera (verificado exhaustivamente: 6 direcciones, 26 direcciones,
  12 mil muestras aleatorias — 0.4488 ya es el óptimo real) o necesita
  corrección coordinada multi-punto (verificado con hasta 60 rondas, sin
  cambio). Ninguna técnica domina a la otra — se documenta cuál usar
  según el tipo de distorsión; el pipeline `repairMesh()` corre varios
  candidatos y devuelve el mejor sin degradar el original. Ver
  `docs/phase2_report.md` para la comparación completa, con los tres
  resultados negativos incluidos, no ocultados.
- **Fase 3** (hacia un mallador general) en progreso: lectura/escritura
  de STL (ASCII y binario, verificado contra bytes IEEE-754 construidos
  a mano, no solo contra nuestro propio escritor) y soldadura de
  superficie con chequeo de hermeticidad. Primera de 4 piezas de la
  "ruta ambiciosa" — ver `docs/phase3_report.md` para por qué el
  problema completo de hex-meshing no se puede resolver aquí (ni en
  ningún lado, según la literatura de 2026), y qué sí es realista.

Cada fase documenta no solo lo que funcionó, sino los errores reales
encontrados en el camino y por qué se tomó cada decisión — eso es
`docs/` en este repositorio: una bitácora de ingeniería, no solo un
resumen de éxitos.

## Estructura del repositorio

```
hexmesh-toolkit/
├── include/meshqual/       # Todo el código, header-only
│   ├── mesh_quality.hpp        # Métricas de calidad (SJ, Shape, Skew, AR)
│   ├── structured_mesh.hpp     # Generador de malla estructurada + mapeos
│   ├── defect_injection.hpp    # Inyección de defectos controlados
│   ├── feature_synthesis.hpp   # Síntesis de features geométricas (cuñero)
│   ├── mesh_stitching.hpp      # Fusión multi-bloque (nodos compartidos)
│   ├── benchmark_geometries.hpp # Catálogo de las 12 geometrías de benchmark
│   ├── mesh_repair.hpp         # Topología de frontera + suavizado Laplaciano
│   ├── mesh_optimization.hpp   # Optimización local + pipeline repairMesh()
│   ├── hash_utils.hpp          # Mezclador de hash compartido (ver code_audit.md)
│   ├── vtk_export.hpp          # Exportación a VTK legacy (4 campos de calidad)
│   ├── point_welding.hpp       # Fusión de puntos por hashing espacial (compartido)
│   ├── stl_io.hpp              # Lectura/escritura de STL (ASCII y binario)
│   └── surface_mesh.hpp        # Soldadura de triángulos STL + chequeo de hermeticidad
├── tests/                   # Una suite de pruebas por módulo (con aserciones)
├── tools/
│   ├── benchmark_report.cpp # Reporte de consola del catálogo completo
│   ├── repair_report.cpp    # Antes/después de ambas técnicas de reparación
│   └── export_catalog.cpp   # Exporta original, Laplaciano y optimizada de cada geometría
├── docs/
│   ├── phase0_report.md    # Bitácora técnica: literatura, decisiones, hallazgos
│   ├── code_audit.md       # Auditoría de robustez/rendimiento (3 rondas)
│   ├── phase1_report.md    # Métricas de calidad: definiciones y mediciones
│   ├── phase2_report.md    # Módulo de reparación: resultados reales, incluyendo
│   │                       #   el caso donde la técnica NO funciona bien
│   └── phase3_report.md    # La "ruta ambiciosa": por qué NO se puede resolver
│                           #   el problema completo, y qué sí es realista
├── Makefile
├── LICENSE                 # Apache-2.0
└── README.md
```

## Compilar y probar

```bash
make test              # build optimizado + corre todas las suites
make test-sanitize     # igual, pero con AddressSanitizer/UBSan activos
make report            # tabla de calidad de las 12 geometrías (4 métricas)
make repair-report     # tabla antes/después de las dos técnicas de reparación
make export-catalog    # exporta las 12 a vtk_output/*.vtk (original, _laplacian, _optimized)
make clean
```

Todas las pruebas usan aserciones reales (`assert`) sobre valores
medidos, no sobre valores asumidos — varios de los parámetros de este
proyecto se calibraron por barrido numérico después de que la primera
intuición resultara incorrecta (documentado en `docs/phase0_report.md`
en vez de ocultado).

## Catálogo de geometrías de benchmark

`meshqual::allBenchmarkCases()` devuelve las 12 geometrías, cada una
con nombre, categoría y malla ya construida:

| Categoría | Geometrías |
|---|---|
| Simple | cubo, caja rectangular, cilindro, esfera, caja con fillet, eje con cuñero, engranaje |
| Mecánica típica | brida con barreno, soporte en L |
| Nasty (calidad deliberadamente mala, pero siempre válida) | esquina cóncava aguda, pared delgada junto a barreno, superficies casi tangentes |

Las 12 tienen **cero elementos inválidos** (Scaled Jacobian > 0); las
tres "nasty" están calibradas para tener una fracción medible de
elementos "pobres" (< 0.5) de severidad creciente — son el material de
prueba para el módulo de reparación.

## Licencia

Apache-2.0 — ver `LICENSE` (Copyright 2026 mxtxtrxn).
