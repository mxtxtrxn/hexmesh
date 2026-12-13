// benchmark_report.cpp
//
// Corre TODO el catalogo de geometrias de benchmark (simples + nasty) y
// reporta su calidad. Este es el "harness de benchmarking basico" que
// la Fase 0/1 pedia -- ahora opera sobre datos reales, no sobre una
// promesa en una tabla.

#include "meshqual/benchmark_geometries.hpp"
#include <cstdio>

using namespace meshqual;

int main() {
    auto cases = allBenchmarkCases();
    std::printf("%-32s %-8s %6s %6s %6s %8s %8s %8s\n",
                "nombre", "categ.", "elem", "inval", "pobres", "minSJ", "maxSJ", "avgSJ");
    std::printf("---------------------------------------------------------------------------------\n");
    for (const auto& c : cases) {
        QualityReport r = evaluateMesh(c.mesh);
        std::printf("%-32s %-8s %6d %6d %6d %8.4f %8.4f %8.4f\n",
                    c.name.c_str(), c.category.c_str(),
                    r.nTotal, r.nInvalid, r.nPoor,
                    r.minSJ, r.maxSJ, r.avgSJ);
    }
    return 0;
}
