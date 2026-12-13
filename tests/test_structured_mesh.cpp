// test_structured_mesh.cpp
//
// Verifica el generador de malla estructurada sobre geometrias reales
// del benchmark. No asumimos que el mapeo del cilindro esta bien: lo
// comprobamos pidiendole al propio modulo de calidad que lo diga.

#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include <cassert>
#include <cstdio>

using namespace meshqual;

void printReport(const char* name, const QualityReport& r) {
    std::printf("[%s] elementos=%d invalidos=%d pobres=%d aceptables=%d "
                "minSJ=%.4f maxSJ=%.4f avgSJ=%.4f\n",
                name, r.nTotal, r.nInvalid, r.nPoor, r.nAcceptable,
                r.minSJ, r.maxSJ, r.avgSJ);
}

int main() {
    // --- Caso 1: cubo unitario, grilla 4x4x4 ---
    // Linea base: TODOS los elementos deben ser perfectos (SJ = 1.0),
    // porque es un mapeo afin de una caja recta. Si esto falla, el
    // generador estructurado mismo tiene un bug (no es cosa del mapeo
    // geometrico, que aqui es trivial).
    {
        Mesh cube = buildStructuredHex(4, 4, 4, makeBoxMapping({0,0,0}, {1,1,1}));
        QualityReport r = evaluateMesh(cube);
        printReport("cubo 4x4x4", r);
        assert(r.nTotal == 4 * 4 * 4);
        assert(r.nInvalid == 0);
        assert(r.nPoor == 0);
        assert(r.nAcceptable == r.nTotal);
        assert(std::fabs(r.minSJ - 1.0) < 1e-9);
        assert(std::fabs(r.maxSJ - 1.0) < 1e-9);
    }

    // --- Caso 2: caja rectangular no cubica, grilla asimetrica ---
    // Confirma que el generador funciona con dimensiones y resoluciones
    // distintas por eje, no solo en el caso simetrico del cubo.
    {
        Mesh box = buildStructuredHex(6, 3, 2, makeBoxMapping({0,0,0}, {3,1,0.5}));
        QualityReport r = evaluateMesh(box);
        printReport("caja 6x3x2 (3x1x0.5)", r);
        assert(r.nTotal == 6 * 3 * 2);
        assert(r.nInvalid == 0);
        assert(std::fabs(r.minSJ - 1.0) < 1e-9);
    }

    // --- Caso 3: cilindro, mapeo eliptico ---
    // Este es el caso que de verdad pone a prueba el mapeo nuevo. No
    // asumimos un valor exacto de antemano (a diferencia de la caja, el
    // mapeo no es afin, va a haber distorsion). Lo que SI exigimos:
    // cero elementos invertidos, y un minimo razonable por encima de 0.
    {
        Mesh cyl = buildStructuredHex(8, 8, 4, makeCylinderMapping(1.0, 2.0));
        QualityReport r = evaluateMesh(cyl);
        printReport("cilindro 8x8x4 (r=1, h=2)", r);
        assert(r.nTotal == 8 * 8 * 4);
        assert(r.nInvalid == 0);   // ningun elemento invertido: el mapeo es valido
        assert(r.minSJ > 0.0);
    }

    // --- Caso 4: mismo cilindro con mas resolucion transversal ---
    // Resultado medido (no asumido): el minSJ NO mejora al refinar --
    // empeora ligeramente (0.2245 -> 0.1180). Esto descarta la hipotesis
    // de "es solo un artefacto de discretizacion": es una limitacion
    // real y conocida del mapeo eliptico cuadrado->disco, concentrada en
    // las 4 esquinas del cuadrado parametrico (u,v = +-1 simultaneos),
    // donde el mapeo tiene mayor corte (shear) de forma inherente, no
    // por falta de resolucion. El promedio se mantiene estable (~0.86-0.88)
    // y CERO elementos invertidos en ambos casos, asi que el mapeo sigue
    // siendo valido para nuestro proposito -- pero queda documentado
    // como punto debil conocido, no oculto. Ademas nos da, de regalo,
    // elementos "pobres pero validos" reales para probar el futuro
    // modulo de reparacion.
    {
        Mesh cylFine = buildStructuredHex(16, 16, 4, makeCylinderMapping(1.0, 2.0));
        QualityReport r = evaluateMesh(cylFine);
        printReport("cilindro 16x16x4 (r=1, h=2)", r);
        assert(r.nInvalid == 0);
    }

    std::printf("\nTodas las pruebas de malla estructurada pasaron.\n");
    return 0;
}
