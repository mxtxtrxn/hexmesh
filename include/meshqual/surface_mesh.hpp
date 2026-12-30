// surface_mesh.hpp
//
// Convierte un TriangleSoup crudo (de stl_io.hpp) en una malla de
// superficie CONEXA (vertices compartidos entre triangulos vecinos), y
// verifica que sea "watertight" (hermetica: toda arista compartida por
// EXACTAMENTE 2 triangulos, sin huecos ni costuras rotas).
//
// Por que esto es un requisito, no un detalle: el siguiente paso de la
// ruta ambiciosa (un mallador de grilla/octree general) necesita
// clasificar puntos del espacio como "adentro" o "afuera" de la
// superficie -- eso solo esta bien definido si la superficie es una
// frontera cerrada de verdad. Un STL con un triangulo faltante o una
// arista duplicada produce una superficie que NO es hermetica, y hay
// que saberlo ANTES de intentar generar una malla volumetrica a partir
// de ella, no descubrirlo a medias.
//
// OJO: el conteo de aristas por si solo NO detecta una normal volteada
// (un triangulo invertido en una malla cerrada sigue dejando 2
// triangulos por arista, asi que isWatertight() sigue dando true). Para
// ese caso esta hasConsistentOrientation(), que verifica que cada arista
// se recorra una vez en cada direccion.
//
// Dependencias: SOLO libreria estandar (via point_welding.hpp, mas
// <map>, <array>, <vector>, <algorithm>).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include "meshqual/point_welding.hpp"
#include "meshqual/stl_io.hpp"
#include <map>
#include <array>
#include <vector>
#include <algorithm>

namespace meshqual {

struct TriangleMesh {
    std::vector<Vec3> points;
    std::vector<std::array<int, 3>> triangles;
};

// Suelda los vertices de `soup` que coincidan dentro de `tolerance`,
// produciendo una malla con indices compartidos. El orden de los
// triangulos se conserva.
inline TriangleMesh weldTriangleSoup(const TriangleSoup& soup, double tolerance = 1e-6) {
    PointWelder welder(tolerance, soup.triangles.size() * 3);
    TriangleMesh mesh;
    mesh.triangles.reserve(soup.triangles.size());
    for (const auto& tri : soup.triangles) {
        std::array<int, 3> idx{};
        for (int v = 0; v < 3; ++v) {
            idx[static_cast<std::size_t>(v)] = welder.findOrInsert(tri[static_cast<std::size_t>(v)]);
        }
        mesh.triangles.push_back(idx);
    }
    mesh.points = welder.points();
    return mesh;
}

// Resultado de verificar hermeticidad: por cada arista problematica,
// sus 2 puntos y cuantos triangulos la usan (1 = hueco en la
// superficie; 3+ = no-manifold, triangulos superpuestos o mal
// orientados).
struct NonManifoldEdge {
    int p0, p1;
    int count;
};

// Aristas de un triangulo en indices locales (0-2), con el mismo
// sentido de recorrido que usan sus vertices (0->1->2->0).
inline constexpr std::array<std::array<int, 2>, 3> kTriangleEdges = {{
    {0, 1}, {1, 2}, {2, 0}
}};

// Revisa, para cada arista de la malla (par de vertices de un
// triangulo), cuantos triangulos la comparten. En una superficie
// hermetica, SIEMPRE son exactamente 2 (cada arista separa el
// triangulo de "este lado" del de "el otro lado"). Devuelve la lista
// de aristas que NO cumplen eso -- vacia significa hermetica.
inline std::vector<NonManifoldEdge> findNonManifoldEdges(const TriangleMesh& mesh) {
    auto canonical = [](int a, int b) {
        return a < b ? std::array<int, 2>{a, b} : std::array<int, 2>{b, a};
    };
    std::map<std::array<int, 2>, int> edgeCount;
    for (const auto& tri : mesh.triangles) {
        for (const auto& e : kTriangleEdges) {
            int a = tri[static_cast<std::size_t>(e[0])];
            int b = tri[static_cast<std::size_t>(e[1])];
            edgeCount[canonical(a, b)]++;
        }
    }
    std::vector<NonManifoldEdge> bad;
    for (const auto& [edge, count] : edgeCount) {
        if (count != 2) {
            bad.push_back({edge[0], edge[1], count});
        }
    }
    return bad;
}

inline bool isWatertight(const TriangleMesh& mesh) {
    return findNonManifoldEdges(mesh).empty();
}

// Orientacion consistente: cada arista dirigida (a->b) debe aparecer
// tantas veces como su inversa (b->a). En una malla cerrada, orientable
// y con 2 triangulos por arista eso equivale a que cada arista se
// recorra una vez en cada sentido -- un triangulo con la normal
// volteada hace que su arista se recorra dos veces en el mismo sentido
// y esta funcion devuelve false (isWatertight() por si sola no lo ve).
inline bool hasConsistentOrientation(const TriangleMesh& mesh) {
    std::map<std::array<int, 2>, int> directedCount;
    for (const auto& tri : mesh.triangles) {
        for (const auto& e : kTriangleEdges) {
            int a = tri[static_cast<std::size_t>(e[0])];
            int b = tri[static_cast<std::size_t>(e[1])];
            directedCount[{a, b}]++;
        }
    }
    for (const auto& [edge, count] : directedCount) {
        auto rev = directedCount.find({edge[1], edge[0]});
        int revCount = (rev == directedCount.end()) ? 0 : rev->second;
        if (count != revCount) {
            return false;
        }
    }
    return true;
}

}  // namespace meshqual
