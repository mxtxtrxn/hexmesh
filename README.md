# hexmesh

Toolkit en C++17 (header-only, sin dependencias externas) para **evaluacion y reparacion de calidad de mallas hexaedricas** usadas en analisis por elementos finitos (FEM).

## 1. Para que es el proyecto

La generacion automatica de mallas hexaedricas de alta calidad para geometrias arbitrarias sigue siendo un problema abierto en mecanica computacional. Los malladores robustos (grilla/octree) suelen producir elementos de baja calidad cerca de esquinas concavas, paredes delgadas o superficies casi tangentes.

Este proyecto ataca una parte concreta y medible de ese problema:
- medir la calidad de mallas hexaedricas con metricas estandar,
- generar un catalogo reproducible de geometrias de benchmark (incluyendo casos "nasty" con defectos controlados),
- reparar la malla para mejorar su calidad sin mover la frontera geometrica.

Todo el codigo usa unicamente la libreria estandar de C++17 (sin Eigen, Boost, CGAL, Gmsh, etc.), para poder compilarse y ejecutarse en entornos sin dependencias externas.

## 2. Que se ha hecho hasta ahora

### Fase 0 - Cimentacion (completa)
- Revision de literatura/familias de metodos y decisiones de diseno documentadas (`docs/phase0_report.md`).
- Generador de malla estructurada por mapeos parametricos (`include/meshqual/structured_mesh.hpp`).
- Inyeccion controlada de defectos (`include/meshqual/defect_injection.hpp`).
- Fusion multi-bloque por tolerancia (`include/meshqual/mesh_stitching.hpp`).
- Catalogo de 12 geometrias de benchmark (`include/meshqual/benchmark_geometries.hpp`): simples, mecanicas tipicas y "nasty".
- Exportacion VTK legacy para inspeccion visual (`include/meshqual/vtk_export.hpp`).

### Fase 1 - Metricas de calidad completas (completa)
- Metricas implementadas en `include/meshqual/mesh_quality.hpp`:
  - Scaled Jacobian (SJ)
  - Shape (mean-ratio)
  - Skew
  - Aspect Ratio
- `QualityReport`/`evaluateMesh()` calculan las 4 metricas por malla (min/avg/max y conteos).
- Reporte de benchmark (`tools/benchmark_report.cpp`) y exportacion VTK con campos de calidad.
- Pruebas con aserciones numericas (`tests/test_phase1_metrics.cpp`).
- Resultados medidos documentados en `docs/phase1_report.md`.

### Auditoria de codigo (completa)
- Auditoria de robustez/rendimiento/redundancia y correcciones documentadas en `docs/code_audit.md`.

### Fase 2 - Reparacion de malla (funcional, con limitaciones documentadas)
- Topologia de frontera/interior (`findBoundaryPoints`, `buildPointAdjacency`) en `include/meshqual/mesh_repair.hpp`.
- Tecnica 1: suavizado Laplaciano restringido (`laplacianSmooth`), sin mover frontera.
- Tecnica 2: optimizacion local de posiciones de nodo (`optimizeNodePositions`) maximizando el minSJ local.
- Pipeline `repairMesh()` que combina tecnicas y selecciona el mejor resultado (evita regresiones).
- Pruebas: `tests/test_mesh_repair.cpp`, `tests/test_phase2_optimization.cpp`.
- Resultados reales (incluyendo casos donde no mejora) en `docs/phase2_report.md`.

### Validacion actual
- Compila con `g++` (C++17) y se ejecutan las suites de `tests/` (calidad, malla estructurada, defectos, stitching, benchmark, VTK, reparacion, metricas fase 1, optimizacion fase 2).

## 3. Que se busca hacer en la siguiente etapa y que falta por acabar de la etapa actual

### Falta por acabar / mejorar de la etapa actual (Fase 2)
- **Mejorar el minimo SJ en casos de distorsion muy concentrada** (p. ej. `esquina_concava_aguda`, `pared_delgada_junto_a_barreno`): el pipeline actual evita regresiones y mejora `superficies_casi_tangentes`, pero no logra subir el minSJ global en esos dos casos.
- Probar/implementar una estrategia mas fuerte para ese caso: optimizacion guiada por gradiente/line-search del minSJ, untangling dirigido, o paso adaptativo por elemento.
- Agregar metricas de calidad objetivo en la reparacion (hoy optimiza principalmente SJ; falta considerar Shape/Skew/AR en la funcion objetivo).
- Hacer portable al 100% la prueba/ruta de error VTK en entornos MinGW/MSYS (pequeno ajuste de test, no de la funcionalidad).
- Pulir codificacion/acentuacion historica en algunos documentos antiguos para mantener formato uniforme.

### Siguiente etapa (propuesta)
- **Fase 3 - Reparacion avanzada y validacion**:
  - optimizacion de calidad mas robusta (minSJ/Shape con restricciones de no-inversion),
  - soporte de reporte antes/despues por caso (tabla automatizada de reparacion),
  - mas casos "nasty" y criterios de aceptacion por metrica,
  - exportacion/reporte comparativo (VTK antes/despues) para inspeccion visual sistematica.

## Estructura

```text
include/meshqual/   # headers (calidad, generacion, defectos, stitching, reparacion, VTK)
tests/              # pruebas por modulo
tools/              # benchmark_report, export_catalog
docs/               # reportes tecnicos por fase/auditoria
```

## Compilar y probar

```bash
make test
make report
make export-catalog
```

## Licencia

Apache-2.0. Ver `LICENSE` (Copyright 2026 mxtxtrxn).
