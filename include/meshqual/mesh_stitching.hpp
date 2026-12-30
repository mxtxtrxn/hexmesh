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
// La fusion de puntos en si (hashing espacial) vive en
// point_welding.hpp -- la misma logica que necesita el lector de STL
// para soldar vertices duplicados, factorizada una sola vez.
//
// REQUISITO para que la fusion de verdad conecte los bloques: las
// mallas que se van a pegar deben tener la MISMA resolucion (mismo
// numero de divisiones) a lo largo de la cara compartida, para que sus
// puntos de grilla caigan exactamente en las mismas posiciones. Si las
// resoluciones no coinciden, stitchMeshes() no truena, pero el
// resultado queda con una interfaz "no conforme" (puntos que deberian
// coincidir pero no lo hacen) -- verificar esto es responsabilidad del
// codigo que arma cada bloque, no de esta funcion.
//
// Dependencias: SOLO libreria estandar (via point_welding.hpp).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include "meshqual/point_welding.hpp"
#include <vector>
#include <array>
#include <cassert>

namespace meshqual {

// Combina `blocks` en una sola Mesh, fusionando puntos a distancia
// <= tolerance. El orden de los hexaedros en el resultado sigue el
// orden de los bloques de entrada (bloque 0 primero, etc.).
inline Mesh stitchMeshes(const std::vector<Mesh>& blocks, double tolerance = 1e-6) {
    std::size_t totalPoints = 0;
    for (const auto& b : blocks) totalPoints += b.points.size();
    PointWelder welder(tolerance, totalPoints);

    Mesh out;
    for (const auto& block : blocks) {
        std::vector<int> remap(block.points.size());
        for (std::size_t i = 0; i < block.points.size(); ++i) {
            remap[i] = welder.findOrInsert(block.points[i]);
        }
        for (const auto& hex : block.hexes) {
            std::array<int, 8> newHex{};
            for (int i = 0; i < 8; ++i) {
                // .at(): indice de punto invalido => std::out_of_range (no UB)
                newHex[static_cast<std::size_t>(i)] =
                    remap.at(static_cast<std::size_t>(hex[static_cast<std::size_t>(i)]));
            }
            out.hexes.push_back(newHex);
        }
    }
    out.points = welder.points();
    return out;
}

}  // namespace meshqual
