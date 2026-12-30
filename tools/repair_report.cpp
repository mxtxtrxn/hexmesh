// repair_report.cpp
//
// Corre AMBAS tecnicas de reparacion (suavizado Laplaciano y
// optimizacion local de nodo) sobre las 12 geometrias del catalogo y
// reporta el minSJ de cada una lado a lado -- el contraparte de
// benchmark_report.cpp, pero para la Fase 2.
//
// Por que reporta las dos por separado (no una sola "mejor"): medido
// en docs/phase2_report.md, ninguna tecnica domina a la otra -- el
// Laplaciano logra mas reduccion absoluta cuando funciona, pero puede
// empeorar el peor elemento; la optimizacion nunca empeora, pero se
// atasca en distorsion concentrada en la frontera o que necesita
// correccion coordinada multi-punto. Mostrar ambas es la recomendacion
// real del proyecto, no una simplificacion de la herramienta.

#include "meshqual/benchmark_geometries.hpp"
#include "meshqual/mesh_repair.hpp"
#include "meshqual/mesh_optimization.hpp"
#include <cmath>
#include <cstdio>

using namespace meshqual;

int main() {
    auto cases = allBenchmarkCases();
    std::printf("%-32s %8s %8s %8s %8s\n",
                "nombre", "minSJ_0", "minSJ_L", "minSJ_O", "mejor");
    std::printf("-------------------------------------------------------------------------------\n");
    for (const auto& c : cases) {
        QualityReport before = evaluateMesh(c.mesh);
        QualityReport afterLap = evaluateMesh(laplacianSmooth(c.mesh, 10));
        QualityReport afterOpt = evaluateMesh(optimizeNodePositions(c.mesh, 3, 15));
        const char* mejor = (afterLap.minSJ >= afterOpt.minSJ) ? "Laplac." : "Optim.";
        if (std::fabs(afterLap.minSJ - afterOpt.minSJ) < 1e-9) mejor = "igual";
        std::printf("%-32s %8.4f %8.4f %8.4f %8s\n",
                    c.name.c_str(), before.minSJ, afterLap.minSJ, afterOpt.minSJ, mejor);
    }
    std::printf("\nminSJ_0 = original, minSJ_L = tras Laplaciano (10 iter),\n");
    std::printf("minSJ_O = tras optimizacion local (3 sweeps x 15 iter).\n");
    std::printf("Ver docs/phase2_report.md para por que ninguna domina a la otra,\n");
    std::printf("y por que NO se deben encadenar a ciegas (Laplaciano->Optimizacion\n");
    std::printf("puede heredar el dano que Laplaciano ya hizo).\n");
    return 0;
}
