// export_catalog.cpp
//
// Exporta las 12 geometrias del catalogo a archivos .vtk individuales,
// para abrirlas en ParaView/VisIt y ver -- no solo medir con numeros --
// donde esta la calidad pobre en cada una.

#include "meshqual/benchmark_geometries.hpp"
#include "meshqual/mesh_repair.hpp"
#include "meshqual/vtk_export.hpp"
#include <cstdio>
#include <string>

using namespace meshqual;

int main() {
    auto cases = allBenchmarkCases();
    const std::string outDir = "vtk_output";
    std::system(("mkdir -p " + outDir).c_str());

    for (const auto& c : cases) {
        std::string path = outDir + "/" + c.name + ".vtk";
        writeVTK(c.mesh, path, c.name);

        // Version reparada (10 iteraciones de suavizado Laplaciano),
        // para comparar visualmente antes/despues en el mismo visor.
        Mesh repaired = laplacianSmooth(c.mesh, 10);
        std::string pathRepaired = outDir + "/" + c.name + "_repaired.vtk";
        writeVTK(repaired, pathRepaired, c.name + " (reparada)");

        printf("escrito: %s y %s (%zu elementos)\n",
               path.c_str(), pathRepaired.c_str(), c.mesh.hexes.size());
    }
    printf("\n%zu pares de archivos escritos en %s/\n", cases.size(), outDir.c_str());
    printf("El campo 'scaled_jacobian' (CELL_DATA) permite colorear por calidad en ParaView/VisIt.\n");
    printf("Abre <nombre>.vtk y <nombre>_repaired.vtk lado a lado para comparar.\n");
    return 0;
}
