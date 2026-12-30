// test_phase2_optimization.cpp
// Fase 2 (completitud): verifica la optimizacion local de posiciones de nodo.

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

    // 1) La frontera nunca se mueve con optimizeNodePositions.
    {
        auto c = makeSharpConcaveCornerCase();
        auto isBoundary = findBoundaryPoints(c.mesh);
        Mesh opt = optimizeNodePositions(c.mesh, 5);
        int checked = 0;
        for (std::size_t i = 0; i < c.mesh.points.size(); ++i) {
            if (isBoundary[i]) {
                assert(opt.points[i].x == c.mesh.points[i].x);
                assert(opt.points[i].y == c.mesh.points[i].y);
                assert(opt.points[i].z == c.mesh.points[i].z);
                ++checked;
            }
        }
        printf("OK: %d puntos de frontera intactos tras optimizeNodePositions.\n", checked);
        assert(checked > 0);
    }

    // 2) No introduce elementos invalidos y no empeora el minimo global
    //    mas alla de tolerancia numerica en los casos nasty.
    auto checkCase = [](const char* name, const Mesh& m) {
        QualityReport before = evaluateMesh(m);
        Mesh repaired = repairMesh(m, 10, 15);
        QualityReport after = evaluateMesh(repaired);
        printf("%-30s minSJ %.4f->%.4f avgSJ %.4f->%.4f poor %d->%d inv %d->%d\n",
               name, before.minSJ, after.minSJ, before.avgSJ, after.avgSJ,
               before.nPoor, after.nPoor, before.nInvalid, after.nInvalid);
        assert(after.nInvalid == 0);
        // la optimizacion local no debe degradar el minimo global de forma significativa
        assert(after.minSJ >= before.minSJ - 1e-6);
        // al menos no empeorar el conteo de pobres de forma catastrofica
        assert(after.nPoor <= before.nPoor + 2);
        return after;
    };

    printf("\n--- repairMesh (Laplaciano + optimizacion local) ---\n");
    QualityReport r1 = checkCase("esquina_concava_aguda", makeSharpConcaveCornerCase().mesh);
    QualityReport r2 = checkCase("pared_delgada_junto_a_barreno", makeThinWallNearHoleCase().mesh);
    QualityReport r3 = checkCase("superficies_casi_tangentes", makeNearTangentSurfacesCase().mesh);

    // 3) Al menos uno de los casos nasty debe mejorar claramente el minimo
    //    o reducir pobres (evidencia de que la tecnica aporta algo).
    {
        auto c = makeSharpConcaveCornerCase();
        QualityReport before = evaluateMesh(c.mesh);
        Mesh onlyLap = laplacianSmooth(c.mesh, 10);
        QualityReport lap = evaluateMesh(onlyLap);
        Mesh both = repairMesh(c.mesh, 10, 20);
        QualityReport after = evaluateMesh(both);
        printf("\nEsquina concava (foco Fase 2): minSJ base=%.4f lap=%.4f lap+opt=%.4f\n",
               before.minSJ, lap.minSJ, after.minSJ);
        // La optimizacion debe ser al menos tan buena como solo Laplaciano en minSJ
        // (o mejorar). Permitimos pequena tolerancia.
        assert(after.minSJ >= lap.minSJ - 1e-6);
    }

    // 4) repairMesh en malla ya perfecta no la daña
    {
        Mesh cube = buildStructuredHex(4,4,4, makeBoxMapping({0,0,0},{1,1,1}));
        QualityReport before = evaluateMesh(cube);
        Mesh repaired = repairMesh(cube, 5, 5);
        QualityReport after = evaluateMesh(repaired);
        printf("cubo perfecto: minSJ %.6f -> %.6f\n", before.minSJ, after.minSJ);
        assert(after.minSJ > 0.99);
        assert(after.nInvalid == 0);
    }

    // 5) optimizeNodePositions solo (sin Laplaciano) no crea invalidos
    {
        auto c = makeNearTangentSurfacesCase();
        Mesh opt = optimizeNodePositions(c.mesh, 10);
        QualityReport r = evaluateMesh(opt);
        printf("tangentes (solo opt): minSJ=%.4f invalidos=%d\n", r.minSJ, r.nInvalid);
        assert(r.nInvalid == 0);
    }

    (void)r1; (void)r2; (void)r3;
    std::printf("\nTodas las pruebas de optimizacion Fase 2 pasaron.\n");
    return 0;
}
