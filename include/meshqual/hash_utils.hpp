// hash_utils.hpp
//
// Mezclador de 64 bits compartido por las tablas hash del proyecto.
// Vive aparte de point_welding.hpp (su unico usuario actual: las claves
// de la grilla espacial x,y,z) para no duplicarlo si otro modulo
// necesita lo mismo. Nota: mesh_repair.hpp probo unordered_map con este
// mezclador para su tabla de caras y se revirtio a std::map (ver el
// comentario en findBoundaryPoints); hash_utils.hpp no lo usa.
//
// Por que existe esto: std::hash<int64_t> en esta libstdc++ es
// practicamente la funcion IDENTIDAD (confirmado: hash(1000)==1000),
// lo cual es pesimo cuando las claves son enteros secuenciales o
// estructurados (coordenadas de grilla, indices de punto ordenados) --
// causa mala distribucion en unordered_map. Este mezclador (finalizador
// de MurmurHash3) si tiene buena avalancha: cambiar 1 bit de entrada
// cambia ~la mitad de los bits de salida.
//
// Dependencias: SOLO libreria estandar (<cstdint>).

#pragma once
#include <cstdint>

namespace meshqual {

inline std::uint64_t mix64(std::uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

// Combina un hash acumulado (`seed`) con un valor nuevo. Llamar una vez
// por componente de una clave compuesta (coordenadas x,y,z; indices de
// una cara; etc.), empezando con seed=0.
inline std::uint64_t combineHash(std::uint64_t seed, std::uint64_t value) {
    std::uint64_t h = mix64(value);
    return seed ^ (h + 0x9e3779b97f4a7c15ULL + (seed << 6) + (seed >> 2));
}

}  // namespace meshqual
