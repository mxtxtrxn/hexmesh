// test_mesh_optimization.cpp

#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include "meshqual/mesh_repair.hpp"
#include "meshqual/mesh_optimization.hpp"
#include "meshqual/benchmark_geometries.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>

using namespace meshqual;

int main() {
    std::setbuf(stdout, nullptr);

    // --- buildIncidentHexes: un punto interior de una grilla regular
    // debe tocar EXACTAMENTE 8 hexaedros (el bloque 2x2x2 a su alrededor) ---
    {
        Mesh cube = buildStructuredHex(6, 6, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        auto incident = buildIncidentHexes(cube);
        auto isBoundary = findBoundaryPoints(cube);
        bool found = false;
        for (std::size_t i = 0; i < cube.points.size(); ++i) {
            if (!isBoundary[i]) {
                assert(incident[i].size() == 8);
                found = true;
            }
        }
        assert(found);
        printf("OK: todo punto interior de una grilla regular toca exactamente 8 hexaedros.\n");
    }

    // --- Un cubo perfecto ya esta en su optimo: no deberia cambiar
    // (o cambiar de forma insignificante) ---
    {
        Mesh cube = buildStructuredHex(6, 6, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        QualityReport before = evaluateMesh(cube);
        Mesh optimized = optimizeNodePositions(cube, 3, 15);
        QualityReport after = evaluateMesh(optimized);
        printf("cubo perfecto: avgSJ antes=%.6f despues=%.6f\n", before.avgSJ, after.avgSJ);
        assert(std::fabs(after.avgSJ - before.avgSJ) < 1e-6);
    }

    // --- La frontera nunca se mueve (misma garantia que Laplaciano) ---
    {
        auto c = makeSharpConcaveCornerCase();
        auto isBoundary = findBoundaryPoints(c.mesh);
        Mesh optimized = optimizeNodePositions(c.mesh, 3, 15);
        int checked = 0;
        for (std::size_t i = 0; i < c.mesh.points.size(); ++i) {
            if (isBoundary[i]) {
                assert(optimized.points[i].x == c.mesh.points[i].x);
                assert(optimized.points[i].y == c.mesh.points[i].y);
                assert(optimized.points[i].z == c.mesh.points[i].z);
                ++checked;
            }
        }
        printf("OK: los %d puntos de frontera quedaron bit-identicos.\n", checked);
    }

    // --- LA PRUEBA REAL: el caso que el Laplaciano NO pudo resolver.
    // minSJ original=0.4488; Laplaciano lo empeoraba a 0.1296. La
    // optimizacion local, que SI conoce la calidad, debe hacerlo mejor. ---
    {
        auto c = makeSharpConcaveCornerCase();
        QualityReport before = evaluateMesh(c.mesh);
        Mesh viaLaplacian = laplacianSmooth(c.mesh, 10);
        QualityReport afterLaplacian = evaluateMesh(viaLaplacian);
        Mesh viaOptimization = optimizeNodePositions(c.mesh, 3, 15);
        QualityReport afterOptimization = evaluateMesh(viaOptimization);
        printf("esquina_concava_aguda:\n");
        printf("  original:              minSJ=%.4f avgSJ=%.4f pobres=%d\n",
               before.minSJ, before.avgSJ, before.nPoor);
        printf("  tras Laplaciano:       minSJ=%.4f avgSJ=%.4f pobres=%d\n",
               afterLaplacian.minSJ, afterLaplacian.avgSJ, afterLaplacian.nPoor);
        printf("  tras optimizacion:     minSJ=%.4f avgSJ=%.4f pobres=%d\n",
               afterOptimization.minSJ, afterOptimization.avgSJ, afterOptimization.nPoor);
        assert(afterOptimization.nInvalid == 0);
        assert(afterOptimization.minSJ >= before.minSJ);  // esto SI se exige -- es la garantia de diseno
        assert(afterOptimization.minSJ > afterLaplacian.minSJ);  // debe superar al Laplaciano en este caso
    }

    // --- Pipeline combinado: Laplaciano primero, optimizacion despues.
    // SIN asumir que esto ayuda -- se descubrio midiendo que NO: cuando
    // Laplaciano ya daño el peor elemento, la optimizacion solo evita
    // que empeore MAS desde ahi, no recupera lo que Laplaciano ya
    // perdio. La unica garantia real de optimizeNodePositions() es
    // "nunca empeora respecto a su PROPIA entrada" -- no respecto al
    // original de la malla, si la entrada ya viene danada por otra
    // tecnica anterior. Ver docs/phase2_report.md para el analisis
    // completo de por que (7 de 8 vertices del peor elemento son de
    // frontera; se confirmo con busqueda aleatoria en 6 escalas que el
    // optimo real para el unico vertice movible YA es la posicion
    // original, sin margen de mejora posible).
    {
        auto c = makeSharpConcaveCornerCase();
        Mesh viaLaplacianOnly = laplacianSmooth(c.mesh, 10);
        QualityReport afterLaplacianOnly = evaluateMesh(viaLaplacianOnly);
        Mesh combined = optimizeNodePositions(viaLaplacianOnly, 3, 15);
        QualityReport afterCombined = evaluateMesh(combined);
        printf("  Laplaciano + optimizacion combinados: minSJ=%.4f avgSJ=%.4f pobres=%d\n",
               afterCombined.minSJ, afterCombined.avgSJ, afterCombined.nPoor);
        assert(afterCombined.nInvalid == 0);
        // La garantia real: la optimizacion nunca empeora respecto a SU
        // propia entrada (el resultado de Laplaciano), aunque esa
        // entrada ya este peor que el original.
        assert(afterCombined.minSJ >= afterLaplacianOnly.minSJ - 1e-9);
    }

    // --- Regresion sobre las 12 geometrias del catalogo: nunca debe
    // aparecer un elemento invalido nuevo, y el minSJ nunca debe
    // empeorar respecto al original (a diferencia del Laplaciano, que
    // SI podia empeorar el peor elemento -- esta es la garantia de
    // diseno que la optimizacion local si ofrece) ---
    {
        auto cases = allBenchmarkCases();
        int ok = 0;
        for (const auto& c : cases) {
            QualityReport before = evaluateMesh(c.mesh);
            Mesh optimized = optimizeNodePositions(c.mesh, 3, 15);
            QualityReport after = evaluateMesh(optimized);
            if (after.nInvalid != 0 || after.minSJ < before.minSJ - 1e-9) {
                printf("FALLO en %s: minSJ %.4f -> %.4f, invalidos=%d\n",
                       c.name.c_str(), before.minSJ, after.minSJ, after.nInvalid);
            }
            assert(after.nInvalid == 0);
            assert(after.minSJ >= before.minSJ - 1e-9);
            ++ok;
        }
        printf("OK: las %d geometrias del catalogo nunca empeoraron su minSJ ni crearon invalidos.\n", ok);
    }

    printf("\nTodas las pruebas de optimizacion de nodos pasaron.\n");
}
