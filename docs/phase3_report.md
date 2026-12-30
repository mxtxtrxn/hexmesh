# Fase 3 — Hacia un mallador general (la "ruta ambiciosa")

## 0. Por qué existe esta fase, y qué NO promete

Esta fase arranca de una pregunta directa: ¿se puede resolver el
problema **completo** de generación automática de malla hexaédrica?
La respuesta, verificada con fuentes de 2026 (incluyendo una tesis
doctoral de la Universidad de Paderborn defendida en febrero de 2026,
dedicada enteramente a este problema): **no** — sigue siendo, según su
propia conclusión, un problema notoriamente difícil sin solución
algorítmica plenamente satisfactoria a la fecha. Equipos con
financiamiento dedicado (el proyecto AlgoHex del ERC, 5.5 años; grupos
de Carnegie Mellon publicando en noviembre de 2026) avanzan el estado
del arte sin resolverlo de forma general.

Esta fase **no** pretende lograr lo que esos equipos no han logrado.
Persigue la ruta más ambiciosa *realista* dentro de nuestras
restricciones (sin internet, solo librería estándar): extender el
alcance del proyecto más allá de nuestras 12 geometrías paramétricas,
hacia poder aceptar geometría de entrada real y, eventualmente,
generar una malla gruesa de verdad general (no mapeos hechos a mano
por forma) sobre la cual aplicar nuestras técnicas de reparación ya
construidas.

**Las 4 piezas de la ruta:**
1. Lector de frontera triangulada real (STL) — esta sesión.
2. Mallador de grilla/octree general para frontera arbitraria —
   pendiente, la pieza más grande (ver Sección 4).
3. Reusar `mesh_repair.hpp` / `mesh_optimization.hpp` como
   post-procesamiento sobre la malla gruesa de (2).
4. Validación contra casos reales.

## 1. Infraestructura nueva de esta sesión

- **`point_welding.hpp`**: la lógica de fusión de puntos por hashing
  espacial, antes solo dentro de `stitchMeshes()`, se extrajo a una
  clase reutilizable (`PointWelder`) porque el lector de STL necesita
  exactamente lo mismo (un STL nunca comparte vértices entre
  triángulos vecinos). `mesh_stitching.hpp` se refactorizó para usarla
  — verificado que no cambia ningún resultado de las 12 geometrías del
  catálogo.
- **`stl_io.hpp`**: lectura y escritura de STL, ASCII y binario, con
  detección automática de formato.
- **`surface_mesh.hpp`**: suelda los vértices crudos de un STL en una
  malla conexa (`TriangleMesh`), y verifica hermeticidad (`isWatertight`)
  — requisito indispensable antes de intentar clasificar "adentro/afuera"
  en el siguiente paso.

## 2. Verificación: contra bytes conocidos, no solo contra nosotros mismos

El caso de prueba más importante no usa nuestro propio escritor: es un
archivo STL binario construido **byte a byte**, con los patrones
IEEE-754 de precisión simple calculados independientemente
(`0.0f = 0x00000000`, `1.0f = 0x3F800000`, verificados a mano antes de
escribirlos). Si solo hubiéramos probado "escribir con nuestro código,
leer con nuestro código", un malentendido compartido entre ambos
(p. ej. el orden de bytes al revés en los dos) habría pasado
desapercibido. Esto SÍ confirma que entendemos el formato, no solo que
somos consistentes con nosotros mismos.

También se probó el round-trip completo (escribir → leer → soldar →
verificar hermeticidad) sobre un tetraedro conocido, en ambos formatos,
y una malla incompleta (le falta una cara) para confirmar que
`isWatertight` detecta el hueco correctamente (3 aristas con
`count=1`, el borde exacto del hueco).

## 3. Dos hallazgos reales en el camino

**El entorno se reinició a mitad de esta sesión** (comportamiento
documentado del sistema: el filesystem de trabajo no persiste entre
turnos). Se perdió todo el trabajo no comprometido a git de este
archivo — se recuperó restaurando desde el último `.zip` ya entregado
y rehaciendo el trabajo de esta fase sobre esa base. Vale la pena
tenerlo presente como práctica: **comitear con frecuencia**, no dejar
cambios grandes sin empaquetar.

**Un intento de detección de archivo corrupto, descartado por medición
real**: la primera versión intentaba detectar un STL binario truncado
comparando el tamaño de archivo que *debería* tener (según su propio
contador de triángulos) contra el tamaño real, fallando de inmediato si
no coincidían. Al probarlo, **rompió la lectura de un STL ASCII
legítimo**: interpretar texto ASCII como si fueran los 4 bytes de un
contador binario casi siempre da un número gigantesco (son bytes de
texto, no una cuenta real), haciendo que cualquier ASCII válido
pareciera "binario truncado". Se corrigió con una señal más simple y
confiable: si ni el intento de lectura binaria (tamaño no coincide) ni
el de ASCII (no se encuentra ningún `vertex`) producen triángulos, *esa*
combinación sí es una señal confiable de archivo corrupto.

## 4. Siguiente paso: la pieza grande

El mallador de grilla/octree general. Confirmado por la literatura
(Sección 0): es el único enfoque que ha pasado de la academia a
software industrial, y es, con mucho, la pieza más grande de esta
ruta — no se espera cerrarla en una sola sesión. Arquitectura prevista:
octree de fondo sobre la caja envolvente del `TriangleMesh`,
clasificación adentro/afuera por conteo de intersecciones rayo-triángulo,
extracción de celdas interiores como hexaedros, y pillowing/ajuste de
frontera para conectar con la superficie real — reusando
`mesh_quality.hpp` y las dos técnicas de reparación ya construidas para
la etapa final de pulido.
