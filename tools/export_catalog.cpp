// export_catalog.cpp
//
// Exporta las 12 geometrias del catalogo a archivos .vtk individuales,
// para abrirlas en ParaView/VisIt y ver -- no solo medir con numeros --
// donde esta la calidad pobre en cada una.

#include "meshqual/benchmark_geometries.hpp"
#include "meshqual/mesh_repair.hpp"
#include "meshqual/mesh_optimization.hpp"
#include "meshqual/vtk_export.hpp"
#include <cstdio>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>

using namespace meshqual;

int main() {
    try {
        auto cases = allBenchmarkCases();
        const std::string outDir = "vtk_output";

        // std::filesystem (C++17, solo libreria estandar) en vez de
        // std::system("mkdir -p ..."): en Windows el shell es cmd.exe,
        // que no entiende "-p" y creaba una carpeta espuria llamada
        // "-p" junto a vtk_output; ademas evita invocar un shell.
        std::error_code ec;
        std::filesystem::create_directories(outDir, ec);
        if (ec) {
            std::fprintf(stderr, "export_catalog: no se pudo crear '%s': %s\n",
                         outDir.c_str(), ec.message().c_str());
            return 1;
        }

        for (const auto& c : cases) {
            std::string path = outDir + "/" + c.name + ".vtk";
            writeVTK(c.mesh, path, c.name);

            // Dos variantes reparadas (Laplaciano y optimizacion local),
            // para comparar las TRES versiones en el mismo visor -- ninguna
            // tecnica domina a la otra (ver docs/phase2_report.md), asi que
            // la herramienta no elige una por el usuario.
            Mesh viaLaplacian = laplacianSmooth(c.mesh, 10);
            std::string pathLaplacian = outDir + "/" + c.name + "_laplacian.vtk";
            writeVTK(viaLaplacian, pathLaplacian, c.name + " (Laplaciano)");

            Mesh viaOptimization = optimizeNodePositions(c.mesh, 3, 15);
            std::string pathOptimization = outDir + "/" + c.name + "_optimized.vtk";
            writeVTK(viaOptimization, pathOptimization, c.name + " (optimizada)");

            printf("escrito: %s, %s, %s (%zu elementos)\n",
                   path.c_str(), pathLaplacian.c_str(), pathOptimization.c_str(), c.mesh.hexes.size());
        }
        printf("\n%zu trios de archivos escritos en %s/\n", cases.size(), outDir.c_str());
        printf("El campo 'scaled_jacobian' (CELL_DATA) permite colorear por calidad en ParaView/VisIt.\n");
        printf("Abre <nombre>.vtk, <nombre>_laplacian.vtk y <nombre>_optimized.vtk lado a lado.\n");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "export_catalog: error: %s\n", e.what());
        return 1;
    }
}
