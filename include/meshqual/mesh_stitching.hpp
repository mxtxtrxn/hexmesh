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
#include "meshqual/hash_utils.hpp"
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

// Usa el mezclador de 64 bits compartido en hash_utils.hpp.
// HALLAZGO REAL, no teorico (ver docs/code_audit.md): std::hash<int64_t>
// en libstdc++ es la funcion IDENTIDAD, el peor caso posible para
// coordenadas de grilla secuenciales. Sin mezcla de bits, el rendimiento
// de stitchMeshes() se media degradando de forma super-lineal con el
// tamanio. (Nota de rendimiento: ese mismo hallazgo mostro que a escala
// extrema -- millones de puntos -- el cuello de botella real termino
// siendo efectos de cache/memoria, no la calidad del hash; aun asi, un
// buen mezclador es la practica correcta y se reutiliza aqui y en
// mesh_repair.hpp en vez de duplicarlo.)
struct GridKeyHash {
    std::size_t operator()(const GridKey& k) const {
        std::uint64_t h = combineHash(0, static_cast<std::uint64_t>(k.x));
        h = combineHash(h, static_cast<std::uint64_t>(k.y));
        h = combineHash(h, static_cast<std::uint64_t>(k.z));
        return static_cast<std::size_t>(h);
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

    // reserve() a proposito -- mismo hallazgo que en findBoundaryPoints
    // (mesh_repair.hpp): sin esto, unordered_map re-hashea varias veces
    // conforme crece, y ese costo puede superar el beneficio de O(1) vs
    // O(log n). Cota superior barata de calcular: la suma de puntos de
    // entrada (sobreestima el numero real de celdas distintas, ya que
    // varios puntos pueden caer en la misma celda, pero evitar
    // rehashes vale mas que el espacio de mas).
    {
        std::size_t totalPoints = 0;
        for (const auto& b : blocks) totalPoints += b.points.size();
        grid.reserve(totalPoints);
    }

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
