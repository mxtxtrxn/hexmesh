// mesh_stitching.hpp
//
// Fusiona varias mallas estructuradas independientes en UNA sola,
// uniendo los puntos coincidentes (dentro de una tolerancia) para que
// los hexaedros de bloques distintos compartan nodos reales en la
// interfaz -- no solo coordenadas iguales por coincidencia, sino el
// MISMO indice de punto. Esto es lo que hace falta para geometrias que
// un solo bloque estructurado no puede representar bien (una esquina
// reentrante como un soporte en L, o la transicion de un circulo a un
// cuadrado alrededor de un barreno).
//
// Dependencias: SOLO libreria estandar (<vector>, <unordered_map>,
// <cmath>, <array>, <functional>).
//
// Tecnica: hashing espacial con celdas de tamanio = tolerance. Dos
// puntos a distancia euclidiana <= tolerance SIEMPRE caen en la misma
// celda o en una de las 26 celdas vecinas (propiedad estandar de esta
// tecnica), asi que revisar esas 27 celdas es suficiente y correcto,
// sin necesitar comparar contra todos los puntos ya insertados.
//
// REQUISITO para que la fusion de verdad conecte los bloques: las
// mallas que se van a pegar deben tener la MISMA resolucion (mismo
// numero de divisiones) a lo largo de la cara compartida, para que sus
// puntos de grilla caigan exactamente en las mismas posiciones. Si las
// resoluciones no coinciden, stitchMeshes() no truena, pero el
// resultado queda con una interfaz "no conforme" (puntos que deberian
// coincidir pero no lo hacen) -- verificar esto es responsabilidad del
// codigo que arma cada bloque, no de esta funcion.

#pragma once
#include "meshqual/mesh_quality.hpp"
#include <vector>
#include <unordered_map>
#include <cmath>
#include <array>
#include <cstdint>
#include <cassert>

namespace meshqual {

namespace detail {

struct GridKey {
    std::int64_t x, y, z;
    bool operator==(const GridKey& o) const { return x == o.x && y == o.y && z == o.z; }
};

// Mezclador de 64 bits (finalizador de MurmurHash3 / splitmix64):
// HALLAZGO REAL, no teorico -- std::hash<int64_t> en libstdc++ es
// practicamente la funcion IDENTIDAD (lo confirme: hash(1000)==1000).
// Para coordenadas de grilla, que son enteros secuenciales por
// construccion, eso es el peor caso posible para una tabla hash: sin
// mezcla de bits, claves cercanas producen buckets cercanos, y el
// rendimiento de stitchMeshes() se media degradando de forma super-
// lineal con el tamanio (medido: ~0.6 us/punto a 6 mil puntos,~3.1
// us/punto a 2.6 millones -- debia mantenerse plano). Este mezclador
// sí tiene buena avalancha (cambiar 1 bit de entrada cambia ~la mitad
// de los bits de salida) y es solo aritmetica entera, sin dependencias.
inline std::uint64_t mix64(std::uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

struct GridKeyHash {
    std::size_t operator()(const GridKey& k) const {
        std::uint64_t h1 = mix64(static_cast<std::uint64_t>(k.x));
        std::uint64_t h2 = mix64(static_cast<std::uint64_t>(k.y) + 0x9e3779b97f4a7c15ULL);
        std::uint64_t h3 = mix64(static_cast<std::uint64_t>(k.z) + 0xc2b2ae3d27d4eb4fULL);
        return static_cast<std::size_t>(h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2))
                                            ^ (h3 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2)));
    }
};

}  // namespace detail

// Combina `blocks` en una sola Mesh, fusionando puntos a distancia
// <= tolerance. El orden de los hexaedros en el resultado sigue el
// orden de los bloques de entrada (bloque 0 primero, etc.).
inline Mesh stitchMeshes(const std::vector<Mesh>& blocks, double tolerance = 1e-6) {
    // tolerance=0 divide por cero al calcular la celda de la grilla
    // espacial (p.x/tolerance); tolerance<0 invierte el sentido de
    // floor() de forma que ya no corresponde a ninguna nocion valida de
    // "cerca". Ambos casos degradarian en silencio a una fusion
    // incorrecta (o ningun punto fusionado) sin ningun aviso.
    assert(tolerance > 0.0 && "stitchMeshes: tolerance debe ser > 0");
    Mesh out;
    std::unordered_map<detail::GridKey, std::vector<int>, detail::GridKeyHash> grid;

    auto cellOf = [tolerance](const Vec3& p) -> detail::GridKey {
        return {
            static_cast<std::int64_t>(std::floor(p.x / tolerance)),
            static_cast<std::int64_t>(std::floor(p.y / tolerance)),
            static_cast<std::int64_t>(std::floor(p.z / tolerance))
        };
    };

    auto findOrInsert = [&](const Vec3& p) -> int {
        detail::GridKey base = cellOf(p);
        for (std::int64_t dx = -1; dx <= 1; ++dx) {
            for (std::int64_t dy = -1; dy <= 1; ++dy) {
                for (std::int64_t dz = -1; dz <= 1; ++dz) {
                    detail::GridKey k{base.x + dx, base.y + dy, base.z + dz};
                    auto it = grid.find(k);
                    if (it == grid.end()) continue;
                    for (int idx : it->second) {
                        const Vec3& q = out.points[static_cast<std::size_t>(idx)];
                        double d2 = (p.x - q.x) * (p.x - q.x)
                                  + (p.y - q.y) * (p.y - q.y)
                                  + (p.z - q.z) * (p.z - q.z);
                        if (d2 <= tolerance * tolerance) {
                            return idx;
                        }
                    }
                }
            }
        }
        int newIdx = static_cast<int>(out.points.size());
        out.points.push_back(p);
        grid[base].push_back(newIdx);
        return newIdx;
    };

    for (const auto& block : blocks) {
        std::vector<int> remap(block.points.size());
        for (std::size_t i = 0; i < block.points.size(); ++i) {
            remap[i] = findOrInsert(block.points[i]);
        }
        for (const auto& hex : block.hexes) {
            std::array<int, 8> newHex{};
            for (int i = 0; i < 8; ++i) {
                newHex[static_cast<std::size_t>(i)] = remap[static_cast<std::size_t>(hex[static_cast<std::size_t>(i)])];
            }
            out.hexes.push_back(newHex);
        }
    }
    return out;
}

}  // namespace meshqual
