// repair_report.cpp
//
// Corre suavizado Laplaciano (10 iteraciones) sobre las 12 geometrias
// del catalogo y reporta el antes/despues -- el contraparte de
// benchmark_report.cpp, pero para la Fase 2 (reparacion).

#include "meshqual/benchmark_geometries.hpp"
#include "meshqual/mesh_repair.hpp"
#include <cstdio>

using namespace meshqual;

int main() {
    auto cases = allBenchmarkCases();
    std::printf("%-32s %7s %6s %14s %14s\n",
                "nombre", "inval.", "elem", "pobres (a->d)", "avgSJ (a->d)");
    std::printf("-------------------------------------------------------------------------------\n");
    for (const auto& c : cases) {
        QualityReport before = evaluateMesh(c.mesh);
        Mesh repaired = laplacianSmooth(c.mesh, 10);
        QualityReport after = evaluateMesh(repaired);
        char poorCol[32], avgCol[32];
        std::snprintf(poorCol, sizeof(poorCol), "%d->%d", before.nPoor, after.nPoor);
        std::snprintf(avgCol, sizeof(avgCol), "%.3f->%.3f", before.avgSJ, after.avgSJ);
        std::printf("%-32s %7d %6d %14s %14s\n",
                    c.name.c_str(), after.nInvalid, after.nTotal, poorCol, avgCol);
    }
    std::printf("\n'a->d' = antes->despues de 10 iteraciones de suavizado Laplaciano.\n");
    std::printf("Ver docs/phase2_report.md: funciona bien en la mayoria, pero no en\n");
    std::printf("casos de distorsion muy concentrada (esquina_concava_aguda).\n");
    return 0;
}
