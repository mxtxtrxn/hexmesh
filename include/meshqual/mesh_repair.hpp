// mesh_repair.hpp
//
// Fase 2: reparacion de malla. Primera tecnica (la mas fundamental):
// suavizado Laplaciano restringido a nodos interiores.
//
// Para saber que es "interior" hace falta primero construir la
// topologia de caras de la malla -- algo que ningun modulo anterior
// necesitaba. Una cara es de FRONTERA si pertenece a exactamente UN
// hexaedro (nadie la comparte del otro lado); es INTERIOR si la
// comparten exactamente 2 hexaedros. Un punto es de frontera si
// pertenece a al menos una cara de frontera.
//
// Los puntos de frontera NUNCA se mueven durante el suavizado: mover
// un punto de frontera cambiaria la geometria real de la pieza (por
// ejemplo, borraria el cunero o aplanaria el fillet), no solo
// mejoraria la calidad de la malla. Esa restriccion es el requisito
// central de esta tecnica, no un detalle.
//
// Dependencias: SOLO libreria estandar (<array>, <map>, <set>,
// <vector>, <algorithm>, <cassert>).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include <array>
#include <map>
#include <set>
#include <vector>
#include <algorithm>
#include <cassert>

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

// NOTA: kHexEdges se define en mesh_quality.hpp (compartido entre
// modulos, Fase 1) -- no duplicarlo aqui.

// Devuelve, por cada punto de la malla, si es de frontera (true) o
// interior (false). Un punto sin ningun hexaedro que lo use (indice
// huerfano) queda marcado como frontera por seguridad (nunca se mueve
// algo cuya conectividad no se entiende).
//
// NOTA sobre la eleccion de std::map (no unordered_map): se intento
// cambiar a unordered_map con un hash propio (el mismo mezclador que
// arreglo el rendimiento de mesh_stitching.hpp), esperando la misma
// mejora. Medido con cuidado (no solo asumido): en una caja
// estructurada de 68 mil y 227 mil puntos, unordered_map+hash+reserve
// resulto 15-50% MAS LENTO que std::map, no mas rapido -- el costo de
// mezclar 4 enteros con un buen mezclador supera, en este caso, lo que
// se ahorra pasando de O(log n) a O(1) amortizado, porque comparar un
// array<int,4> (la operacion que usa std::map) es barato. A la escala
// real del proyecto (cientos a pocos miles de elementos) la diferencia
// es de microsegundos, irrelevante de cualquier forma -- se revirtio a
// std::map por ser igual de rapido o mas, y mas simple.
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

    // .at() en los indices de punto (no operator[]): Mesh es un struct
    // publico sin invariantes, y un hexaedro con un indice fuera de rango
    // debe lanzar std::out_of_range igual que evaluateMesh(), no ser UB.
    std::vector<bool> isBoundary(mesh.points.size(), true);  // huerfanos -> frontera por defecto
    for (const auto& hex : mesh.hexes) {
        for (int i = 0; i < 8; ++i) {
            isBoundary.at(static_cast<std::size_t>(hex.at(static_cast<std::size_t>(i)))) = false;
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
                    isBoundary.at(static_cast<std::size_t>(idx)) = true;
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
            adjSet.at(static_cast<std::size_t>(a)).insert(b);
            adjSet.at(static_cast<std::size_t>(b)).insert(a);
        }
    }
    std::vector<std::vector<int>> adjacency(mesh.points.size());
    for (std::size_t i = 0; i < adjSet.size(); ++i) {
        adjacency[i].assign(adjSet[i].begin(), adjSet[i].end());
    }
    return adjacency;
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

}  // namespace meshqual
