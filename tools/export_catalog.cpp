// export_catalog.cpp
//
// Exporta las 12 geometrias del catalogo a archivos .vtk individuales,
// para abrirlas en ParaView/VisIt y ver -- no solo medir con numeros --
// donde esta la calidad pobre en cada una.

#include "meshqual/benchmark_geometries.hpp"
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
        printf("escrito: %s (%zu elementos)\n", path.c_str(), c.mesh.hexes.size());
    }
    printf("\n%zu archivos escritos en %s/\n", cases.size(), outDir.c_str());
    printf("El campo 'scaled_jacobian' (CELL_DATA) permite colorear por calidad en ParaView/VisIt.\n");
    return 0;
}
