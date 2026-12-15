// mesh_repair.hpp
//
// Fase 2: reparacion de malla.
// Tecnica 1: suavizado Laplaciano restringido a nodos interiores.
// Tecnica 2: optimizacion local de posiciones de nodo (maximiza el
// Scaled Jacobian minimo local) -- complementa al Laplaciano en casos
// de distorsion concentrada donde promediar con vecinos no basta
// (ver docs/phase2_report.md).
//
// Para saber que es "interior" hace falta primero construir la
// topologia de caras de la malla. Una cara es de FRONTERA si pertenece
// a exactamente UN hexaedro; es INTERIOR si la comparten exactamente 2.
// Un punto es de frontera si toca al menos una cara de frontera.
//
// Los puntos de frontera NUNCA se mueven: moverlos cambiaria la
// geometria real de la pieza. Esa restriccion es central en ambas
// tecnicas.
//
// Dependencias: SOLO libreria estandar.

#pragma once
#include "meshqual/mesh_quality.hpp"
#include <array>
#include <map>
#include <set>
#include <vector>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

namespace meshqual {

// Las 6 caras de un hexaedro, en indices LOCALES (0-7), con la misma
// convencion de orden de vertices documentada en mesh_quality.hpp.
inline constexpr std::array<std::array<int, 4>, 6> kHexFaces = {{
    {0, 1, 2, 3},  // inferior
    {4, 5, 6, 7},  // superior
    {0, 1, 5, 4},  // frente (y=0)
    {1, 2, 6, 5},  // derecha (x=max)
    {2, 3, 7, 6},  // atras (y=max)
    {3, 0, 4, 7}   // izquierda (x=0)
}};

// NOTA: kHexEdges se define en mesh_quality.hpp (compartido).

inline std::vector<bool> findBoundaryPoints(const Mesh& mesh) {
    auto canonical = [](std::array<int, 4> f) {
        std::sort(f.begin(), f.end());
        return f;
    };
    std::map<std::array<int, 4>, int> faceCount;
    for (const auto& hex : mesh.hexes) {
        for (const auto& faceLocal : kHexFaces) {
            std::array<int, 4> face{};
            for (int i = 0; i < 4; ++i) {
                face[static_cast<std::size_t>(i)] = hex.at(static_cast<std::size_t>(faceLocal[static_cast<std::size_t>(i)]));
            }
            faceCount[canonical(face)]++;
        }
    }

    std::vector<bool> isBoundary(mesh.points.size(), true);  // huerfanos -> frontera por defecto
    for (const auto& hex : mesh.hexes) {
        for (int i = 0; i < 8; ++i) {
            isBoundary[static_cast<std::size_t>(hex.at(static_cast<std::size_t>(i)))] = false;
        }
    }
    for (const auto& hex : mesh.hexes) {
        for (const auto& faceLocal : kHexFaces) {
            std::array<int, 4> face{};
            for (int i = 0; i < 4; ++i) {
                face[static_cast<std::size_t>(i)] = hex.at(static_cast<std::size_t>(faceLocal[static_cast<std::size_t>(i)]));
            }
            if (faceCount.at(canonical(face)) == 1) {
                for (int idx : face) {
                    isBoundary[static_cast<std::size_t>(idx)] = true;
                }
            }
        }
    }
    return isBoundary;
}

// Lista de adyacencia punto-punto (vecinos conectados por una arista de
// algun hexaedro) -- lo que necesita el suavizado Laplaciano.
inline std::vector<std::vector<int>> buildPointAdjacency(const Mesh& mesh) {
    std::vector<std::set<int>> adjSet(mesh.points.size());
    for (const auto& hex : mesh.hexes) {
        for (const auto& e : kHexEdges) {
            int a = hex.at(static_cast<std::size_t>(e[0]));
            int b = hex.at(static_cast<std::size_t>(e[1]));
            adjSet[static_cast<std::size_t>(a)].insert(b);
            adjSet[static_cast<std::size_t>(b)].insert(a);
        }
    }
    std::vector<std::vector<int>> adjacency(mesh.points.size());
    for (std::size_t i = 0; i < adjSet.size(); ++i) {
        adjacency[i].assign(adjSet[i].begin(), adjSet[i].end());
    }
    return adjacency;
}

// Para cada punto, lista de indices de hexaedros que lo usan.
inline std::vector<std::vector<int>> buildPointToHexes(const Mesh& mesh) {
    std::vector<std::vector<int>> p2h(mesh.points.size());
    for (int h = 0; h < static_cast<int>(mesh.hexes.size()); ++h) {
        for (int i = 0; i < 8; ++i) {
            int pid = mesh.hexes[static_cast<std::size_t>(h)].at(static_cast<std::size_t>(i));
            p2h[static_cast<std::size_t>(pid)].push_back(h);
        }
    }
    return p2h;
}

// Suavizado Laplaciano restringido: cada punto INTERIOR se mueve hacia
// el promedio de sus vecinos, `iterations` veces. `relaxation` en
// (0,1] controla que fraccion del movimiento hacia el promedio se
// aplica por iteracion (1.0 = movimiento completo cada vez; valores
// menores son mas conservadores/estables).
inline Mesh laplacianSmooth(const Mesh& mesh, int iterations, double relaxation = 1.0) {
    assert(iterations >= 0 && "laplacianSmooth: iterations no puede ser negativo");
    assert(relaxation > 0.0 && relaxation <= 1.0 && "laplacianSmooth: relaxation debe estar en (0,1]");

    Mesh out = mesh;
    std::vector<bool> isBoundary = findBoundaryPoints(mesh);
    std::vector<std::vector<int>> adjacency = buildPointAdjacency(mesh);

    for (int iter = 0; iter < iterations; ++iter) {
        std::vector<Vec3> newPoints = out.points;
        for (std::size_t i = 0; i < out.points.size(); ++i) {
            if (isBoundary[i] || adjacency[i].empty()) {
                continue;  // la frontera nunca se mueve
            }
            Vec3 avg{0, 0, 0};
            for (int nb : adjacency[i]) {
                avg = avg + out.points[static_cast<std::size_t>(nb)];
            }
            avg = avg * (1.0 / static_cast<double>(adjacency[i].size()));
            Vec3 delta = avg - out.points[i];
            newPoints[i] = out.points[i] + delta * relaxation;
        }
        out.points = std::move(newPoints);
    }
    return out;
}

inline double minSJOfHexes(const Mesh& mesh, const std::vector<int>& hexIds) {
    double m = std::numeric_limits<double>::infinity();
    for (int h : hexIds) {
        m = std::min(m, elementScaledJacobian(hexFromMesh(mesh, mesh.hexes[static_cast<std::size_t>(h)])));
    }
    return m;
}

// Tecnica 2 (Fase 2): optimizacion local de posiciones de nodo.
// Para cada nodo interior, hace busqueda por patron (coordinate search)
// sobre (x,y,z) intentando maximizar el Scaled Jacobian MINIMO entre
// los hexaedros que tocan ese nodo. Solo acepta movimientos que
// mejoran ese minimo local (no degrada el peor elemento del entorno).
// Los nodos de frontera nunca se mueven.
//
// Esta tecnica ataca el caso que Laplaciano no resuelve bien: cuando
// la distorsion esta concentrada y los vecinos tambien estan mal
// posicionados, promediar no ayuda; mover el nodo concreto para subir
// el peor SJ local si.
inline Mesh optimizeNodePositions(const Mesh& mesh, int maxSweeps = 10, double initialStep = 0.0) {
    assert(maxSweeps >= 0 && "optimizeNodePositions: maxSweeps no puede ser negativo");
    Mesh out = mesh;
    if (out.points.empty() || out.hexes.empty() || maxSweeps == 0) return out;

    std::vector<bool> isBoundary = findBoundaryPoints(out);
    std::vector<std::vector<int>> p2h = buildPointToHexes(out);

    // Paso inicial: fraccion de la arista local promedio (evita paso
    // absoluto arbitrario). Si el usuario pasa initialStep>0 se usa ese.
    double step = initialStep;
    if (step <= 0.0) {
        // estimar escala local: longitud promedio de arista
        double sumLen = 0.0;
        std::size_t count = 0;
        for (const auto& hex : out.hexes) {
            for (const auto& e : kHexEdges) {
                sumLen += (out.points[static_cast<std::size_t>(hex[e[0]])] - out.points[static_cast<std::size_t>(hex[e[1]])]).norm();
                ++count;
            }
        }
        double avgLen = (count > 0) ? (sumLen / static_cast<double>(count)) : 1.0;
        step = avgLen * 0.1; // 10% de la arista promedio
    }
    const double minStep = step * 1e-4;

    for (int sweep = 0; sweep < maxSweeps; ++sweep) {
        bool improved = false;
        for (std::size_t i = 0; i < out.points.size(); ++i) {
            if (isBoundary[i]) continue;
            const auto& adjHexes = p2h[i];
            if (adjHexes.empty()) continue;

            double currentMin = minSJOfHexes(out, adjHexes);
            Vec3 best = out.points[i];
            double bestMin = currentMin;

            // coordinate search: +/- step en cada eje
            const double dirs[3] = {-1.0, 1.0};
            for (int axis = 0; axis < 3; ++axis) {
                for (double dir : dirs) {
                    Vec3 cand = out.points[i];
                    if (axis == 0) cand.x += dir * step;
                    if (axis == 1) cand.y += dir * step;
                    if (axis == 2) cand.z += dir * step;
                    Vec3 old = out.points[i];
                    out.points[i] = cand;
                    double candMin = minSJOfHexes(out, adjHexes);
                    if (candMin > bestMin + 1e-12) {
                        bestMin = candMin;
                        best = cand;
                    }
                    out.points[i] = old;
                }
            }

            if (bestMin > currentMin + 1e-12) {
                out.points[i] = best;
                improved = true;
            }
        }
        if (!improved) {
            step *= 0.5;
            if (step < minStep) break;
        }
    }
    return out;
}

// Pipeline combinado (recomendado): primero Laplaciano para difundir
// la distorsion globalmente, luego optimizacion local para atacar los
// minimos restantes concentrados. Se elige el mejor resultado entre
// estrategias (solo Laplaciano, solo optimizacion, combinado) segun
// minSJ global y luego promedio, para no degradar casos donde una
// tecnica sola funciona peor (ver phase2_report.md: Laplaciano puede
// empeorar el minSJ en distorsion muy concentrada).
inline Mesh repairMesh(const Mesh& mesh, int laplacianIters = 10, int optimizeSweeps = 10) {
    auto score = [](const Mesh& m) {
        QualityReport r = evaluateMesh(m);
        // tupla lexicografica: prioriza minSJ, luego avgSJ, luego menos pobres
        return std::array<double,3>{r.minSJ, r.avgSJ, -static_cast<double>(r.nPoor)};
    };
    auto better = [&](const Mesh& a, const Mesh& b) {
        auto sa = score(a); auto sb = score(b);
        if (sa[0] != sb[0]) return sa[0] > sb[0];
        if (sa[1] != sb[1]) return sa[1] > sb[1];
        return sa[2] > sb[2];
    };

    Mesh best = mesh;
    // candidato: solo optimizacion
    Mesh optOnly = optimizeNodePositions(mesh, optimizeSweeps);
    if (better(optOnly, best)) best = optOnly;
    // candidato: solo laplaciano
    Mesh lapOnly = laplacianSmooth(mesh, laplacianIters);
    if (better(lapOnly, best)) best = lapOnly;
    // candidato: laplaciano + optimizacion
    Mesh combo = optimizeNodePositions(lapOnly, optimizeSweeps);
    if (better(combo, best)) best = combo;
    // candidato: optimizacion + laplaciano (por si ayuda en algun caso)
    Mesh combo2 = laplacianSmooth(optOnly, laplacianIters);
    // re-optimizar un poco despues
    combo2 = optimizeNodePositions(combo2, std::max(1, optimizeSweeps/2));
    if (better(combo2, best)) best = combo2;
    return best;
}

}  // namespace meshqual

