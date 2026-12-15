// test_mesh_repair.cpp

#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include "meshqual/mesh_repair.hpp"
#include "meshqual/benchmark_geometries.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>

using namespace meshqual;

int main() {
    std::setbuf(stdout, nullptr);
    // --- findBoundaryPoints: numero exacto y verificable a mano ---
    // Cubo estructurado 6x6x6 -> grilla de puntos 7x7x7 = 343.
    // Interiores: los que NO estan en ninguna cara externa = 5x5x5=125.
    // Frontera: 343-125=218.
    {
        Mesh cube = buildStructuredHex(6, 6, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        auto isBoundary = findBoundaryPoints(cube);
        assert(isBoundary.size() == cube.points.size());
        int nBoundary = 0, nInterior = 0;
        for (bool b : isBoundary) { if (b) ++nBoundary; else ++nInterior; }
        printf("cubo 6x6x6: puntos=%zu frontera=%d interior=%d (esperado 343, 218, 125)\n",
               cube.points.size(), nBoundary, nInterior);
        assert(cube.points.size() == 343);
        assert(nBoundary == 218);
        assert(nInterior == 125);
    }

    // --- buildPointAdjacency: un punto interior de una grilla regular
    // debe tener EXACTAMENTE 6 vecinos (arriba/abajo/izq/der/frente/atras) ---
    {
        Mesh cube = buildStructuredHex(6, 6, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        auto adjacency = buildPointAdjacency(cube);
        auto isBoundary = findBoundaryPoints(cube);
        bool foundInteriorWith6 = false;
        for (std::size_t i = 0; i < cube.points.size(); ++i) {
            if (!isBoundary[i]) {
                assert(adjacency[i].size() == 6);
                foundInteriorWith6 = true;
            }
        }
        assert(foundInteriorWith6);
        printf("OK: todo punto interior de una grilla regular tiene exactamente 6 vecinos.\n");
    }

    // --- Suavizar un cubo perfecto no debe cambiar casi nada (ya esta
    // en equilibrio) ---
    {
        Mesh cube = buildStructuredHex(6, 6, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        Mesh smoothed = laplacianSmooth(cube, 5);
        QualityReport before = evaluateMesh(cube);
        QualityReport after = evaluateMesh(smoothed);
        printf("cubo perfecto: avgSJ antes=%.6f despues=%.6f\n", before.avgSJ, after.avgSJ);
        assert(std::fabs(after.avgSJ - before.avgSJ) < 1e-9);
    }

    // --- La frontera NUNCA se mueve, ni un bit, sin importar cuantas
    // iteraciones se pidan ---
    {
        auto c = makeSharpConcaveCornerCase();
        auto isBoundary = findBoundaryPoints(c.mesh);
        Mesh smoothed = laplacianSmooth(c.mesh, 20);
        int checked = 0;
        for (std::size_t i = 0; i < c.mesh.points.size(); ++i) {
            if (isBoundary[i]) {
                assert(smoothed.points[i].x == c.mesh.points[i].x);
                assert(smoothed.points[i].y == c.mesh.points[i].y);
                assert(smoothed.points[i].z == c.mesh.points[i].z);
                ++checked;
            }
        }
        printf("OK: los %d puntos de frontera quedaron bit-identicos tras 20 iteraciones.\n", checked);
        assert(checked > 0);
    }

    // --- Medicion honesta sobre los 3 casos nasty, SIN asumir de
    // antemano que la calidad mejora -- eso es precisamente lo que hay
    // que medir, no suponer. La unica garantia que SI se exige es la
    // que el algoritmo puede dar por construccion: nunca producir un
    // elemento invalido donde no lo habia (el desplazamiento Laplaciano
    // acerca puntos al promedio de sus vecinos, un movimiento acotado,
    // pero no hay garantia teorica de que el PEOR elemento mejore).
    auto probar = [](const char* nombre, const Mesh& mesh) {
        QualityReport before = evaluateMesh(mesh);
        Mesh repaired = laplacianSmooth(mesh, 10);
        QualityReport after = evaluateMesh(repaired);
        printf("%s: minSJ %.4f->%.4f avgSJ %.4f->%.4f pobres %d->%d invalidos %d->%d\n",
               nombre, before.minSJ, after.minSJ, before.avgSJ, after.avgSJ,
               before.nPoor, after.nPoor, before.nInvalid, after.nInvalid);
        assert(after.nInvalid == 0);  // esto SI es una garantia real, ver docs/phase2_report.md
    };
    probar("esquina_concava_aguda", makeSharpConcaveCornerCase().mesh);
    probar("pared_delgada_junto_a_barreno", makeThinWallNearHoleCase().mesh);
    probar("superficies_casi_tangentes", makeNearTangentSurfacesCase().mesh);

    printf("\nTodas las pruebas de reparacion de malla pasaron.\n");
}
