// point_welding.hpp
//
// Fusion de puntos coincidentes por hashing espacial -- extraido de
// mesh_stitching.hpp (que lo necesitaba para pegar bloques
// estructurados) porque ahora el lector de STL (stl_io.hpp,
// surface_mesh.hpp) necesita EXACTAMENTE la misma operacion: un STL no
// comparte vertices entre triangulos vecinos (cada triangulo trae sus
// 3 vertices propios, aunque coincidan en el espacio con los de su
// vecino), asi que hay que soldarlos para obtener una malla conexa.
// Antes de este archivo, la logica vivia solo dentro de stitchMeshes();
// duplicarla para el STL habria sido exactamente el tipo de redundancia
// que el proyecto ha evitado en cada ronda de auditoria.
//
// Misma tecnica de antes, sin cambios: celdas de tamanio = tolerance;
// dos puntos a distancia euclidiana <= tolerance siempre caen en la
// misma celda o en una de las 26 vecinas, asi que revisar esas 27
// celdas basta.
//
// Dependencias: SOLO libreria estandar (<vector>, <unordered_map>,
// <cmath>, <cstdint>, <cassert>).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include "meshqual/hash_utils.hpp"
#include <vector>
#include <unordered_map>
#include <cmath>
#include <cstdint>
#include <cassert>

namespace meshqual {

namespace detail {

struct GridKey {
    std::int64_t x, y, z;
    bool operator==(const GridKey& o) const { return x == o.x && y == o.y && z == o.z; }
};

struct GridKeyHash {
    std::size_t operator()(const GridKey& k) const {
        std::uint64_t h = combineHash(0, static_cast<std::uint64_t>(k.x));
        h = combineHash(h, static_cast<std::uint64_t>(k.y));
        h = combineHash(h, static_cast<std::uint64_t>(k.z));
        return static_cast<std::size_t>(h);
    }
};

}  // namespace detail

// Fusiona puntos a distancia <= tolerance, asignando el MISMO indice a
// los que coinciden. Uso tipico: llamar findOrInsert() una vez por
// cada punto de entrada (de una o varias fuentes distintas); points()
// devuelve la lista final, ya fusionada, en el orden en que se crearon.
class PointWelder {
public:
    explicit PointWelder(double tolerance, std::size_t expectedPoints = 0)
        : tolerance_(tolerance) {
        // tolerance<=0 divide por cero al calcular la celda de la
        // grilla espacial -- ver cellOf().
        assert(tolerance > 0.0 && "PointWelder: tolerance debe ser > 0");
        if (expectedPoints > 0) {
            // reserve() a proposito -- hallazgo real documentado en
            // docs/code_audit.md: sin esto, unordered_map re-hashea
            // varias veces conforme crece, y ese costo puede superar
            // el beneficio de O(1) vs O(log n).
            grid_.reserve(expectedPoints);
            points_.reserve(expectedPoints);
        }
    }

    // Devuelve el indice fusionado para `p`: el de un punto ya
    // existente a distancia <= tolerance, o uno nuevo si no hay ninguno.
    int findOrInsert(const Vec3& p) {
        detail::GridKey base = cellOf(p);
        for (std::int64_t dx = -1; dx <= 1; ++dx) {
            for (std::int64_t dy = -1; dy <= 1; ++dy) {
                for (std::int64_t dz = -1; dz <= 1; ++dz) {
                    detail::GridKey k{base.x + dx, base.y + dy, base.z + dz};
                    auto it = grid_.find(k);
                    if (it == grid_.end()) continue;
                    for (int idx : it->second) {
                        const Vec3& q = points_[static_cast<std::size_t>(idx)];
                        double d2 = (p.x - q.x) * (p.x - q.x)
                                  + (p.y - q.y) * (p.y - q.y)
                                  + (p.z - q.z) * (p.z - q.z);
                        if (d2 <= tolerance_ * tolerance_) {
                            return idx;
                        }
                    }
                }
            }
        }
        int newIdx = static_cast<int>(points_.size());
        points_.push_back(p);
        grid_[base].push_back(newIdx);
        return newIdx;
    }

    const std::vector<Vec3>& points() const { return points_; }
    std::size_t size() const { return points_.size(); }

private:
    detail::GridKey cellOf(const Vec3& p) const {
        return {
            static_cast<std::int64_t>(std::floor(p.x / tolerance_)),
            static_cast<std::int64_t>(std::floor(p.y / tolerance_)),
            static_cast<std::int64_t>(std::floor(p.z / tolerance_))
        };
    }

    double tolerance_;
    std::vector<Vec3> points_;
    std::unordered_map<detail::GridKey, std::vector<int>, detail::GridKeyHash> grid_;
};

}  // namespace meshqual
