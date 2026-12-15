# hexmesh-toolkit

Herramientas de pre-procesamiento y reparacion de mallas hexaedricas
para analisis por elemento finito (FEM) - proyecto de tesis.

La generacion automatica de mallas hexaedricas de alta calidad para
geometrias arbitrarias sigue siendo, despues de mas de 30 anos, uno de
los problemas abiertos del campo de la mecanica computacional (ver
`docs/phase0_report.md` para las referencias). Este proyecto no
pretende resolverlo por completo - ataca una porcion acotada y
honesta: dado que los malladores basados en grilla/octree son robustos
pero producen calidad pobre cerca de ciertas caracteristicas
geometricas (esquinas concavas, paredes delgadas, superficies casi
tangentes), este repositorio construye (1) metricas de calidad
rigurosas, (2) un generador de malla estructurado propio con un
catalogo de geometrias de benchmark graduadas por severidad, (3)
evaluacion completa de calidad (SJ/Shape/Skew/Aspect Ratio) y (4) un
modulo de reparacion que mejora la calidad de forma medible.

## Restriccion de diseno: cero dependencias externas

Todo el codigo usa **unicamente la libreria estandar de C++17**. Nada
de Eigen, Boost, CGAL, libigl, Gmsh, OpenCASCADE. Esto fue una
restriccion deliberada del proyecto (pensado para correr en un entorno
sin acceso a internet), no una limitacion tecnica - ver
`docs/phase0_report.md`, Seccion 1, para el detalle. Como consecuencia,
compilar este proyecto no requiere descargar nada: solo un compilador
C++17 (`g++` o `clang++`) y `make`.

## Estructura del repositorio

```
hexmesh-toolkit/
├── include/meshqual/        # Todo el codigo, header-only
│   ├── mesh_quality.hpp        # Metricas de calidad (SJ, Shape, Skew, AR)
│   ├── structured_mesh.hpp     # Generador de malla estructurada + mapeos
│   ├── defect_injection.hpp    # Inyeccion de defectos controlados
│   ├── feature_synthesis.hpp   # Sintesis de features geometricas (cunero)
│   ├── mesh_stitching.hpp      # Fusion multi-bloque (nodos compartidos)
│   ├── benchmark_geometries.hpp # Catalogo de las 12 geometrias de benchmark
│   ├── mesh_repair.hpp         # Topologia de frontera + Laplaciano + optimizacion local
│   └── vtk_export.hpp          # Exportacion a VTK legacy (para visualizar)
├── tests/                   # Una suite de pruebas por modulo (con aserciones)
├── tools/
│   ├── benchmark_report.cpp # Reporte de consola del catalogo completo (4 metricas)
│   └── export_catalog.cpp  # Exporta las 12 geometrias a vtk_output/*.vtk
├── docs/
│   ├── phase0_report.md    # Bitacora tecnica: literatura, decisiones, hallazgos
│   ├── phase1_report.md    # Metricas completas (Shape/Skew/AR) y resultados
│   ├── code_audit.md       # Auditoria de robustez/rendimiento antes de Fase 2
│   └── phase2_report.md    # Reparacion de malla: resultados reales (incluye negativos)
└── Makefile
```

## Compilar y probar

```bash
make test             # build optimizado + corre todas las suites
make test-sanitize    # igual, pero con AddressSanitizer/UBSan activos
make report           # tabla de calidad de las 12 geometrias del catalogo
make export-catalog   # exporta las 12 a vtk_output/*.vtk (abrir con ParaView/VisIt)
make clean
```

Todas las pruebas usan aserciones reales (`assert`) sobre valores
medidos, no sobre valores asumidos.

## Catalogo de geometrias de benchmark

`meshqual::allBenchmarkCases()` devuelve las 12 geometrias, cada una
con nombre, categoria y malla ya construida:

| Categoria | Geometrias |
|---|---|
| Simple | cubo, caja rectangular, cilindro, esfera, caja con fillet, eje con cunero, engranaje |
| Mecanica tipica | brida con barreno, soporte en L |
| Nasty (calidad deliberadamente mala, pero siempre valida) | esquina concava aguda, pared delgada junto a barreno, superficies casi tangentes |

Las 12 tienen **cero elementos invalidos** (Scaled Jacobian > 0); las
tres "nasty" estan calibradas para tener una fraccion medible de
elementos "pobres" (< 0.5) de severidad creciente - son el material de
prueba para el modulo de reparacion.

## Estado del proyecto

- **Fase 0** (cimentacion: literatura, metricas, 12 geometrias de
  benchmark) completa - `docs/phase0_report.md`.
- **Fase 1** (metricas completas SJ/Shape/Skew/Aspect Ratio, reporte y
  exportacion VTK enriquecida) completa - `docs/phase1_report.md`.
- **Auditoria de codigo** (robustez, rendimiento, redundancia) hecha
  antes de continuar - `docs/code_audit.md`.
- **Fase 2** (reparacion de malla) completa a nivel funcional:
  suavizado Laplaciano restringido + optimizacion local de posiciones
  de nodo (coordinate search maximizando minSJ local) + pipeline
  `repairMesh()` con seleccion segura de mejor resultado. Funciona bien
  en superficies casi tangentes y evita regresiones en el caso de
  distorsion concentrada; la mejora de minSJ en esquinas concavas
  queda documentada como limitacion/hallazgo - `docs/phase2_report.md`.

Cada fase documenta no solo lo que funciono, sino los errores reales
encontrados en el camino y por que se tomo cada decision.

## Licencia

MIT - ver `LICENSE`.
