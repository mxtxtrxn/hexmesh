# Fase 1 - Metricas de calidad completas y reporte del catalogo

## 1. Objetivo

Completar el modulo de metricas de calidad que la Fase 0 dejo pendiente
(ver `docs/phase0_report.md`, seccion 5: "Pendiente: solo Scaled Jacobian
esta implementado"). El objetivo es poder evaluar una malla con las
cuatro metricas estandar de Verdict/CUBIT, no solo con Scaled Jacobian,
antes de aplicar reparacion (Fase 2).

## 2. Metricas implementadas

Todas en `include/meshqual/mesh_quality.hpp`, sin dependencias externas.

| Metrica | Definicion usada (verificable a mano) | Rango | Aceptable |
|---|---|---|---|
| Scaled Jacobian (SJ) | Minimo por elemento del Jacobiano escalado en las 8 esquinas (producto triple normalizado por longitudes). Definicion Verdict. | [-1, 1] | >= 0.5 (y > 0 para no invalido) |
| Shape (mean-ratio) | Minimo por esquina de `3 * |det(J)|^(2/3) / (|e1|^2+|e2|^2+|e3|^2)`. Mide distorsion angular + anisotropia local. | [0, 1] | >= 0.3 |
| Skew | Maximo `|cos(angulo)|` entre los 3 pares de aristas en cada esquina (0 = ortogonal, 1 = colapsado). | [0, 1] | <= 0.5 |
| Aspect Ratio (AR) | `max(longitud arista) / min(longitud arista)` sobre las 12 aristas del hexaedro. | [1, +inf) | <= 4 |

Notas de implementacion:
- Para elementos invertidos (`det(J) <= 0`) la Shape se reporta como 0.0
  (no se asigna forma "buena" a un elemento con orientacion invalida).
- Arista degenerada (longitud ~0) => AR infinito, Skew 1.0.
- Las 12 aristas canonicas (`kHexEdges`) se movieron a `mesh_quality.hpp`
  para compartir definicion con `mesh_repair.hpp` (se elimino la
  duplicacion).

## 3. Integracion en el flujo existente

- `QualityReport` extendido: min/avg/max para SJ/Shape/Skew/AR, mas
  contadores `nShapePoor`, `nSkewPoor`, `nARPoor`.
- `evaluateMesh()` calcula las 4 metricas en una sola pasada por elemento.
- `vtk_export.hpp` exporta ahora 4 campos CELL_DATA: `scaled_jacobian`,
  `shape`, `skew`, `aspect_ratio` (inspeccion visual en ParaView/VisIt).
- `tools/benchmark_report.cpp` muestra las 4 metricas para las 12 geometrias.
- `tests/test_phase1_metrics.cpp` verifica valores conocidos a mano
  (cubo perfecto, caja anisotropa, elemento invertido, esquina sesgada,
  arista degenerada) y coherencia sobre las 12 geometrias del catalogo.

## 4. Resultados medidos sobre el catalogo (12 geometrias)

Valores obtenidos con `benchmark_report` (build O2, g++ MinGW):

| Geometria | Cat. | Elem | Inv | Pobres SJ | minSJ | avgSJ | minShape | maxSkew | maxAR | avgAR |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| cubo_unitario | simple | 216 | 0 | 0 | 1.0000 | 1.0000 | 1.0000 | 0.0000 | 1.0000 | 1.0000 |
| caja_rectangular | simple | 96 | 0 | 0 | 1.0000 | 1.0000 | 1.0000 | 0.0000 | 1.0000 | 1.0000 |
| cilindro | simple | 500 | 0 | 20 | 0.1831 | 0.8671 | 0.2412 | 0.9831 | 2.8213 | 2.3757 |
| esfera | simple | 1000 | 0 | 232 | 0.1007 | 0.7078 | 0.2151 | 0.9831 | 1.6413 | 1.3279 |
| caja_con_fillet | simple | 400 | 0 | 4 | 0.4041 | 0.9834 | 0.4913 | 0.9147 | 1.7771 | 1.6738 |
| eje_con_cunero | simple | 1024 | 0 | 72 | 0.1085 | 0.8606 | 0.0382 | 0.9941 | 75.0000 | 4.2141 |
| engranaje_simple | simple | 576 | 0 | 0 | 0.5764 | 0.7273 | 0.5947 | 0.8171 | 2.8668 | 2.1411 |
| brida_con_barreno | mecanica_tipica | 576 | 0 | 0 | 0.7071 | 0.9078 | 0.5065 | 0.7071 | 5.0966 | 2.7216 |
| soporte_en_L | mecanica_tipica | 168 | 0 | 0 | 1.0000 | 1.0000 | 0.9620 | 0.0000 | 1.3333 | 1.3333 |
| pared_delgada_junto_a_barreno | nasty | 600 | 0 | 72 | 0.3109 | 0.9041 | 0.3260 | 0.9505 | 2.3276 | 1.7182 |
| esquina_concava_aguda | nasty | 600 | 0 | 6 | 0.4488 | 0.9618 | 0.0349 | 0.8936 | 28.1532 | 2.1545 |
| superficies_casi_tangentes | nasty | 864 | 0 | 264 | 0.1084 | 0.7538 | 0.1346 | 0.7408 | 5.1983 | 2.4096 |

## 5. Lectura de los resultados (hallazgos)

- Las metricas son coherentes entre si: los casos con minSJ bajo tambien
  muestran Shape baja y/o Skew alta.
- El **eje con cunero** y la **esquina concava aguda** exponen un problema
  que SJ solo no mostraba tan claramente: Shape minima extremadamente baja
  (0.038 / 0.035) y AR maxima muy alta (75 / 28), senal de distorsion
  local severa concentrada (anisotropia/corte), no solo de calidad media.
- La **brida con barreno** tiene SJ aceptable en minimo (0.7071) pero su
  AR maxima supera el umbral tipico (5.10 > 4), lo que justifica reportar
  AR ademas de SJ.
- El **soporte en L** confirma el caso ideal multi-bloque: SJ/Shape ~1,
  Skew 0, AR bajo.

## 6. Estado

Fase 1 completada: las 4 metricas de calidad estan implementadas,
probadas, integradas al reporte/VTK y medidas sobre las 12 geometrias.
