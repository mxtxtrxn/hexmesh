// vtk_export.hpp
//
// Exporta una Mesh a formato VTK legacy ASCII: texto plano, bien
// documentado publicamente, leible por ParaView/VisIt sin ninguna
// libreria de nuestro lado (ni siquiera la propia VTK). Esto cierra un
// hueco real: hasta ahora no habia ninguna forma de inspeccionar
// visualmente ninguna de las 12 geometrias del catalogo, solo los
// numeros de QualityReport.
//
// Incluye, opcionalmente, el Scaled Jacobian de cada elemento como
// campo escalar (CELL_DATA) -- asi se puede colorear la malla en el
// visor por calidad y VER donde estan los elementos pobres/invalidos,
// no solo contarlos.
//
// Dependencias: SOLO libreria estandar (<fstream>, <stdexcept>, <string>).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include <fstream>
#include <stdexcept>
#include <string>

namespace meshqual {

// VTK_HEXAHEDRON = 12 en la enumeracion de tipos de celda de VTK.
inline constexpr int kVtkHexahedronType = 12;

// Escribe `mesh` en `path` como VTK legacy ASCII (DATASET UNSTRUCTURED_GRID).
// Lanza std::runtime_error si el archivo no se puede abrir o escribir
// (nunca falla en silencio: un archivo de malla corrupto/incompleto es
// peor que un error claro).
inline void writeVTK(const Mesh& mesh, const std::string& path,
                      const std::string& title = "hexmesh-toolkit mesh",
                      bool includeQuality = true) {
    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("writeVTK: no se pudo abrir para escritura: " + path);
    }

    out << "# vtk DataFile Version 3.0\n";
    out << title << "\n";
    out << "ASCII\n";
    out << "DATASET UNSTRUCTURED_GRID\n";

    out << "POINTS " << mesh.points.size() << " double\n";
    for (const auto& p : mesh.points) {
        out << p.x << " " << p.y << " " << p.z << "\n";
    }

    // Formato CELLS de VTK legacy: por celda, "N i0 i1 ... i(N-1)" donde
    // N=8 para un hexaedro. El tamanio total declarado cuenta tambien
    // ese N por celda (de ahi el *9, no *8).
    out << "CELLS " << mesh.hexes.size() << " " << (mesh.hexes.size() * 9) << "\n";
    for (const auto& h : mesh.hexes) {
        out << "8";
        for (int i = 0; i < 8; ++i) {
            out << " " << h.at(static_cast<std::size_t>(i));
        }
        out << "\n";
    }

    out << "CELL_TYPES " << mesh.hexes.size() << "\n";
    for (std::size_t i = 0; i < mesh.hexes.size(); ++i) {
        out << kVtkHexahedronType << "\n";
    }

    if (includeQuality) {
        out << "CELL_DATA " << mesh.hexes.size() << "\n";
        out << "SCALARS scaled_jacobian double 1\n";
        out << "LOOKUP_TABLE default\n";
        for (const auto& h : mesh.hexes) {
            HexVerts v{};
            for (int i = 0; i < 8; ++i) {
                // Cast anidado completo (consistente con evaluateMesh en
                // mesh_quality.hpp) -- faltaba el cast del resultado de
                // h.at() antes de usarlo como indice de mesh.points.at(),
                // detectado con -Wsign-conversion.
                v[static_cast<std::size_t>(i)] =
                    mesh.points.at(static_cast<std::size_t>(h.at(static_cast<std::size_t>(i))));
            }
            out << elementScaledJacobian(v) << "\n";
        }
    }

    if (!out.good()) {
        throw std::runtime_error("writeVTK: error al escribir en: " + path);
    }
}

}  // namespace meshqual
