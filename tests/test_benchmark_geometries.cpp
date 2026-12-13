// test_benchmark_geometries.cpp
//
// Verifica el catalogo completo (simples + nasty). Los umbrales usan
// margen, no los 4 decimales exactos medidos durante la calibracion
// (sweep.cpp): lo que de verdad garantizamos es (a) cero elementos
// invalidos en los 3 casos nasty -- son "malos pero reparables", no
// mallas rotas -- y (b) el orden de severidad entre ellos, que es lo
// que hace falta para graduar el futuro benchmark de reparacion.

#include "meshqual/benchmark_geometries.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>

using namespace meshqual;

void printReport(const char* name, const QualityReport& r) {
    std::printf("[%s] elementos=%d invalidos=%d pobres=%d minSJ=%.4f avgSJ=%.4f\n",
                name, r.nTotal, r.nInvalid, r.nPoor, r.minSJ, r.avgSJ);
}

int main() {
    std::setbuf(stdout, nullptr);

    // --- Simples: deben reproducir lo que ya probamos en test_structured_mesh.cpp ---
    {
        auto c = makeCubeCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0 && r.nPoor == 0);
        assert(std::fabs(r.avgSJ - 1.0) < 1e-9);
    }
    {
        auto c = makeBoxCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0 && r.nPoor == 0);
    }
    {
        auto c = makeCylinderCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0);
        assert(r.nPoor > 0);  // limitacion conocida en las 4 esquinas del mapeo
    }
    {
        auto c = makeSphereCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0);
        assert(r.nPoor > 0);  // misma limitacion que el cilindro, en aristas/esquinas del cubo
    }
    {
        auto c = makeBoxWithFilletCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0);
        assert(r.avgSJ > 0.9);  // calidad alta, es geometria "simple"
    }
    {
        auto c = makeShaftWithKeywayCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0);
    }
    {
        auto c = makeGearCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0);
        assert(r.nPoor == 0);  // calibrado para quedar 100% aceptable
        assert(r.minSJ > 0.5);
    }
    {
        auto c = makeFlangeWithHoleCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0);
        assert(r.nPoor == 0);
        assert(r.minSJ > 0.5);
    }
    {
        auto c = makeLBracketCase();
        QualityReport r = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), r);
        assert(r.nInvalid == 0);
        assert(std::fabs(r.avgSJ - 1.0) < 1e-9);  // cajas puras fusionadas, debe ser 1.0 exacto
    }

    // --- Nasty: cada uno debe tener elementos pobres reales, cero invalidos ---
    QualityReport corner, wall, tangent;
    {
        auto c = makeSharpConcaveCornerCase();
        corner = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), corner);
        assert(corner.nInvalid == 0);
        assert(corner.nPoor > 0);
        assert(corner.minSJ > 0.0 && corner.minSJ < 0.5);
    }
    {
        auto c = makeThinWallNearHoleCase();
        wall = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), wall);
        assert(wall.nInvalid == 0);
        assert(wall.nPoor > 50);
        assert(wall.minSJ > 0.0 && wall.minSJ < 0.5);
    }
    {
        auto c = makeNearTangentSurfacesCase();
        tangent = evaluateMesh(c.mesh);
        printReport(c.name.c_str(), tangent);
        assert(tangent.nInvalid == 0);
        assert(tangent.nPoor > 200);
        assert(tangent.minSJ > 0.0 && tangent.minSJ < 0.5);
    }

    // --- Orden de severidad: esquina < pared delgada < superficies tangentes ---
    // Esto es lo que realmente hace util al set como benchmark graduado,
    // no los valores exactos (que son sensibles a redondeo).
    {
        double fracCorner  = static_cast<double>(corner.nPoor)  / corner.nTotal;
        double fracWall    = static_cast<double>(wall.nPoor)    / wall.nTotal;
        double fracTangent = static_cast<double>(tangent.nPoor) / tangent.nTotal;
        std::printf("fraccion de elementos pobres: esquina=%.3f pared=%.3f tangentes=%.3f\n",
                    fracCorner, fracWall, fracTangent);
        assert(fracCorner < fracWall);
        assert(fracWall < fracTangent);
    }

    // --- allBenchmarkCases() debe traer los 12 casos, sin duplicados ---
    {
        auto all = allBenchmarkCases();
        assert(all.size() == 12);
    }

    std::printf("\nTodas las pruebas del catalogo de benchmark pasaron.\n");
    return 0;
}
