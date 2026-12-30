// mesh_optimization.hpp
//
// Segunda tecnica de reparacion: reposicionamiento local por
// optimizacion (busqueda de patron / Hooke-Jeeves), pensada
// especificamente para el caso que el suavizado Laplaciano
// (mesh_repair.hpp) no pudo resolver: distorsion concentrada, donde
// promediar con vecinos igual de malos no ayuda.
//
// Diferencia clave con Laplaciano: esta tecnica SI conoce la calidad.
// Para cada punto interior, busca localmente (sin gradientes, solo
// evaluando la funcion) la posicion que maximiza la calidad MINIMA
// (Scaled Jacobian) entre los hexaedros que lo usan como vertice. Un
// movimiento solo se acepta si mejora esa calidad minima -- nunca se
// acepta un movimiento que la empeore.
//
// Dependencias: SOLO libreria estandar (<array>, <vector>, <cmath>,
// <algorithm>, <limits>, <cassert>).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include "meshqual/mesh_repair.hpp"  // reusa findBoundaryPoints, buildPointAdjacency
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>
#include <limits>
#include <cassert>

namespace meshqual {

// Las 6 direcciones cartesianas de busqueda. Movida a nivel de
// namespace (inline constexpr) por consistencia con kHexNeighbors,
// kHexFaces, kHexEdges y kVtkHexahedronType en los demas modulos --
// antes vivia como 'static constexpr' local dentro de
// optimizeNodePositions, lo cual tambien es seguro ante ODR (garantia
// del estandar para statics locales en funciones inline, confirmado
// enlazando dos .cpp que incluyen este header), pero esta forma es mas
// facil de verificar de un vistazo sin tener que recordar esa regla.
inline constexpr std::array<Vec3, 6> kSearchDirections = {{
    {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}
}};

// Para cada punto, la lista de hexaedros (por indice) que lo usan como
// vertice. Necesario para saber que elementos se ven afectados al
// mover un punto -- y, por construccion, SOLO esos: un hexaedro que no
// aparece aqui no tiene a este punto como vertice, asi que moverlo no
// puede cambiar su calidad.
inline std::vector<std::vector<int>> buildIncidentHexes(const Mesh& mesh) {
    std::vector<std::vector<int>> incident(mesh.points.size());
    for (std::size_t h = 0; h < mesh.hexes.size(); ++h) {
        for (int i = 0; i < 8; ++i) {
            std::size_t p = static_cast<std::size_t>(mesh.hexes[h].at(static_cast<std::size_t>(i)));
            incident.at(p).push_back(static_cast<int>(h));
        }
    }
    return incident;
}

// Calidad minima (Scaled Jacobian) entre un conjunto de hexaedros,
// usando las posiciones ACTUALES de mesh.points.
inline double minQualityAmong(const Mesh& mesh, const std::vector<int>& hexIndices) {
    double minQ = std::numeric_limits<double>::infinity();
    for (int h : hexIndices) {
        const auto& hex = mesh.hexes.at(static_cast<std::size_t>(h));
        HexVerts v{};
        for (int i = 0; i < 8; ++i) {
            v[static_cast<std::size_t>(i)] = mesh.points.at(static_cast<std::size_t>(hex.at(static_cast<std::size_t>(i))));
        }
        minQ = std::min(minQ, elementScaledJacobian(v));
    }
    return minQ;
}

// Reposicionamiento local por busqueda de patron. Para cada punto
// interior, en cada "sweep" (pasada completa sobre todos los puntos):
// prueba moverlo una distancia `step` en las 6 direcciones cartesianas,
// se queda con la mejor si mejora la calidad minima local, y si
// ninguna mejora, reduce el paso (`stepShrinkFactor`) y reintenta,
// hasta `innerIterations` veces o hasta que el paso caiga por debajo
// de `minStepFraction` de la distancia promedio a sus vecinos.
//
// Garantia real (no asumida): el UNICO efecto de mover el punto i son
// los hexaedros en incident[i] (ningun otro hexaedro lo contiene como
// vertice), y un movimiento solo se acepta si la calidad minima entre
// esos hexaedros mejora o se queda igual -- nunca empeora
// unilateralmente. Lo que NO se garantiza (y se documenta, no se
// esconde): al procesar los puntos en secuencia dentro de un mismo
// sweep, el movimiento de un punto puede alterar la calidad de
// hexaedros que tambien toca un punto ya procesado en ese sweep --
// por eso varios sweeps completos ayudan a converger mejor que uno solo.
inline Mesh optimizeNodePositions(const Mesh& mesh, int sweeps = 3,
                                   int innerIterations = 15,
                                   double initialStepFraction = 0.5,
                                   double stepShrinkFactor = 0.5,
                                   double minStepFraction = 0.01) {
    assert(sweeps >= 0 && "optimizeNodePositions: sweeps no puede ser negativo");
    assert(innerIterations >= 0 && "optimizeNodePositions: innerIterations no puede ser negativo");
    assert(initialStepFraction > 0.0 && initialStepFraction <= 1.0
           && "optimizeNodePositions: initialStepFraction debe estar en (0,1]");
    assert(stepShrinkFactor > 0.0 && stepShrinkFactor < 1.0
           && "optimizeNodePositions: stepShrinkFactor debe estar en (0,1)");
    assert(minStepFraction > 0.0 && minStepFraction < initialStepFraction
           && "optimizeNodePositions: minStepFraction debe ser > 0 y < initialStepFraction");

    Mesh out = mesh;
    std::vector<bool> isBoundary = findBoundaryPoints(mesh);
    std::vector<std::vector<int>> incident = buildIncidentHexes(mesh);
    std::vector<std::vector<int>> adjacency = buildPointAdjacency(mesh);

    for (int sweep = 0; sweep < sweeps; ++sweep) {
        for (std::size_t i = 0; i < out.points.size(); ++i) {
            if (isBoundary[i] || incident[i].empty() || adjacency[i].empty()) {
                continue;
            }

            // Escala local: distancia promedio a los vecinos. Usar un
            // paso proporcional a esto (no un valor fijo) para que
            // funcione igual de bien en mallas finas o gruesas.
            double avgNeighborDist = 0.0;
            for (int nb : adjacency[i]) {
                avgNeighborDist += (out.points[static_cast<std::size_t>(nb)] - out.points[i]).norm();
            }
            avgNeighborDist /= static_cast<double>(adjacency[i].size());
            if (avgNeighborDist < std::numeric_limits<double>::epsilon()) {
                continue;  // vecinos coincidentes -- nada sensato que optimizar
            }

            double step = initialStepFraction * avgNeighborDist;
            const double minStep = minStepFraction * avgNeighborDist;
            double currentQuality = minQualityAmong(out, incident[i]);

            for (int iter = 0; iter < innerIterations && step > minStep; ++iter) {
                Vec3 original = out.points[i];
                Vec3 best = original;
                double bestQuality = currentQuality;
                bool improved = false;

                for (const auto& dir : kSearchDirections) {
                    out.points[i] = original + dir * step;
                    double q = minQualityAmong(out, incident[i]);
                    if (q > bestQuality) {
                        bestQuality = q;
                        best = out.points[i];
                        improved = true;
                    }
                }
                out.points[i] = best;
                currentQuality = bestQuality;

                if (!improved) {
                    step *= stepShrinkFactor;
                }
            }
        }
    }
    return out;
}

// Pipeline combinado (comodidad): corre varios candidatos (solo
// optimizacion, solo Laplaciano, Laplaciano + optimizacion, y
// optimizacion + Laplaciano + re-optimizacion) y devuelve el mejor segun
// una tupla lexicografica (minSJ, luego avgSJ, luego menos elementos
// pobres). Nunca devuelve un resultado peor que la malla original segun
// ese criterio. OJO: como documenta docs/phase2_report.md, encadenar
// Laplaciano -> optimizacion no recupera el daño que el Laplaciano ya
// hizo al peor elemento; este pipeline lo evita comparando contra el
// original, pero no sustituye elegir la tecnica segun el caso.
inline Mesh repairMesh(const Mesh& mesh, int laplacianIters = 10, int optimizeSweeps = 10,
                       int optimizeInnerIterations = 15) {
    auto score = [](const Mesh& m) {
        QualityReport r = evaluateMesh(m);
        return std::array<double, 3>{r.minSJ, r.avgSJ, -static_cast<double>(r.nPoor)};
    };
    auto better = [&](const Mesh& a, const Mesh& b) {
        auto sa = score(a);
        auto sb = score(b);
        if (sa[0] != sb[0]) return sa[0] > sb[0];
        if (sa[1] != sb[1]) return sa[1] > sb[1];
        return sa[2] > sb[2];
    };

    Mesh best = mesh;
    // candidato: solo optimizacion
    Mesh optOnly = optimizeNodePositions(mesh, optimizeSweeps, optimizeInnerIterations);
    if (better(optOnly, best)) best = optOnly;
    // candidato: solo Laplaciano
    Mesh lapOnly = laplacianSmooth(mesh, laplacianIters);
    if (better(lapOnly, best)) best = lapOnly;
    // candidato: Laplaciano + optimizacion
    Mesh combo = optimizeNodePositions(lapOnly, optimizeSweeps, optimizeInnerIterations);
    if (better(combo, best)) best = combo;
    // candidato: optimizacion + Laplaciano + re-optimizacion
    Mesh combo2 = laplacianSmooth(optOnly, laplacianIters);
    combo2 = optimizeNodePositions(combo2, std::max(1, optimizeSweeps / 2), optimizeInnerIterations);
    if (better(combo2, best)) best = combo2;
    return best;
}

}  // namespace meshqual
