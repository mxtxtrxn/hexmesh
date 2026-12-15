// benchmark_report.cpp
//
// Corre TODO el catalogo de geometrias de benchmark y reporta calidad.
// Fase 1: reporta las 4 metricas (SJ, Shape, Skew, Aspect Ratio).

#include "meshqual/benchmark_geometries.hpp"
#include <cstdio>

using namespace meshqual;

int main() {
    auto cases = allBenchmarkCases();
    std::printf("%-32s %-8s %5s %5s %5s %8s %8s %8s %8s %8s %8s\n",
                "nombre", "categ.", "elem", "inv", "pobres", "minSJ", "avgSJ", "minShp", "maxSkew", "maxAR", "avgAR");
    std::printf("---------------------------------------------------------------------------------------------------------------------------\n");
    for (const auto& c : cases) {
        QualityReport r = evaluateMesh(c.mesh);
        std::printf("%-32s %-8s %5d %5d %5d %8.4f %8.4f %8.4f %8.4f %8.4f %8.4f\n",
                    c.name.c_str(), c.category.c_str(),
                    r.nTotal, r.nInvalid, r.nPoor,
                    r.minSJ, r.avgSJ, r.minShape, r.maxSkew, r.maxAR, r.avgAR);
    }
    return 0;
}
