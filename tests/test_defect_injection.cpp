// test_defect_injection.cpp
//
// Verifica el modulo de inyeccion de defectos sobre mallas reales ya
// generadas por structured_mesh.hpp. Cada afirmacion de los comentarios
// de defect_injection.hpp se comprueba aqui con numeros, no se asume.

#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include "meshqual/defect_injection.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>

using namespace meshqual;

void printReport(const char* name, const QualityReport& r) {
    std::printf("[%s] elementos=%d invalidos=%d pobres=%d aceptables=%d "
                "minSJ=%.4f maxSJ=%.4f avgSJ=%.4f\n",
                name, r.nTotal, r.nInvalid, r.nPoor, r.nAcceptable,
                r.minSJ, r.maxSJ, r.avgSJ);
}

int main() {
    std::setbuf(stdout, nullptr);  // sin buffer: ver la salida aunque algo haga abort()

    Mesh cube = buildStructuredHex(6, 6, 6, makeBoxMapping({0,0,0}, {1,1,1}));
    QualityReport base = evaluateMesh(cube);
    printReport("cubo 6x6x6 (linea base)", base);
    assert(std::fabs(base.avgSJ - 1.0) < 1e-9);

    // --- Caso 1: desplazamiento cero no debe cambiar nada ---
    // (confirma que applyDisplacement en si mismo no introduce error).
    {
        DisplacementFn zero = [](const Vec3&) { return Vec3{0, 0, 0}; };
        Mesh same = applyDisplacement(cube, zero);
        assert(same.points.size() == cube.points.size());
        for (std::size_t i = 0; i < cube.points.size(); ++i) {
            assert(std::fabs(same.points[i].x - cube.points[i].x) < 1e-12);
            assert(std::fabs(same.points[i].y - cube.points[i].y) < 1e-12);
            assert(std::fabs(same.points[i].z - cube.points[i].z) < 1e-12);
        }
        std::printf("Caso 1 OK: desplazamiento cero no altera la malla.\n");
    }

    // --- Caso 2: jitter aleatorio degrada calidad pero no invierte nada ---
    // (con una magnitud moderada frente al tamanio de elemento, que aqui
    // es 1/6 ~ 0.1667).
    {
        Mesh jittered = applyDisplacement(cube, makeRandomJitter(0.02, /*seed=*/42));
        QualityReport r = evaluateMesh(jittered);
        printReport("cubo con jitter (mag=0.02, seed=42)", r);
        assert(r.nInvalid == 0);
        assert(r.avgSJ < base.avgSJ);  // debe empeorar respecto a la linea base
    }

    // --- Caso 3: reproducibilidad -- misma seed, mismo resultado EXACTO ---
    {
        Mesh a = applyDisplacement(cube, makeRandomJitter(0.02, 42));
        Mesh b = applyDisplacement(cube, makeRandomJitter(0.02, 42));
        bool identical = true;
        for (std::size_t i = 0; i < a.points.size(); ++i) {
            if (std::fabs(a.points[i].x - b.points[i].x) > 1e-15 ||
                std::fabs(a.points[i].y - b.points[i].y) > 1e-15 ||
                std::fabs(a.points[i].z - b.points[i].z) > 1e-15) {
                identical = false;
                break;
            }
        }
        assert(identical);
        std::printf("Caso 3 OK: misma seed produce resultado identico (reproducible).\n");

        // Y una seed distinta debe dar un resultado DIFERENTE (si no,
        // la seed no estaria haciendo nada).
        Mesh c = applyDisplacement(cube, makeRandomJitter(0.02, 1234));
        bool anyDifferent = false;
        for (std::size_t i = 0; i < a.points.size(); ++i) {
            if (std::fabs(a.points[i].x - c.points[i].x) > 1e-9) { anyDifferent = true; break; }
        }
        assert(anyDifferent);
        std::printf("Caso 3b OK: seed distinta produce resultado distinto.\n");
    }

    // --- Caso 4a: slab squeeze alineado con la grilla -- A PROPOSITO,
    // para dejar registrada la advertencia del header con un numero: un
    // plano alineado con un eje de la grilla NO degrada la calidad
    // (cada hex se queda como caja perfecta, solo cambia el espaciado
    // entre capas). Esto confirma la advertencia documentada en
    // defect_injection.hpp, no es un caso de "deberia fallar".
    {
        auto squeezeAligned = makeSlabSqueeze({0.5, 0.5, 0.5}, {0, 0, 1}, 0.15, 0.2);
        Mesh squeezed = applyDisplacement(cube, squeezeAligned);
        QualityReport r = evaluateMesh(squeezed);
        printReport("cubo con squeeze ALINEADO a la grilla (no deberia degradar)", r);
        assert(std::fabs(r.avgSJ - 1.0) < 1e-9);
        std::printf("Caso 4a OK: confirma que un squeeze alineado a la grilla no genera shear.\n");
    }

    // --- Caso 4b: slab squeeze oblicuo -- esta es la version que SI
    // simula una pared delgada real (no alineada con la grilla del
    // mallador). Verificamos (a) que un punto cercano al plano se
    // acerca mas a el, y (b) que la calidad SI se degrada de forma medible.
    {
        Vec3 planePoint{0.5, 0.5, 0.5};
        Vec3 planeNormal{1, 1, 1};  // oblicuo respecto a los ejes x,y,z de la grilla
        auto squeeze = makeSlabSqueeze(planePoint, planeNormal, /*scale=*/0.3, /*squeezeFactor=*/0.15);

        Vec3 testPoint{0.6, 0.6, 0.6};
        Vec3 disp = squeeze(testPoint);
        Vec3 newPoint = testPoint + disp;
        Vec3 n = planeNormal * (1.0 / planeNormal.norm());
        double oldDist = std::fabs((testPoint - planePoint).dot(n));
        double newDist = std::fabs((newPoint - planePoint).dot(n));
        std::printf("Punto de prueba: distancia al plano oblicuo antes=%.4f despues=%.4f\n", oldDist, newDist);
        assert(newDist < oldDist);  // se acerco al plano, como debe ser

        Mesh squeezed = applyDisplacement(cube, squeeze);
        QualityReport r = evaluateMesh(squeezed);
        printReport("cubo con slab squeeze OBLICUO (pared delgada realista)", r);
        assert(r.avgSJ < base.avgSJ);  // ahora si debe degradar, hay shear real
    }

    // --- Caso 5: corner pinch simula esquina concava ---
    // Pellizcamos hacia la arista vertical que pasa por (0,0,z).
    {
        Vec3 axisPoint{0, 0, 0};
        Vec3 axisDir{0, 0, 1};
        auto pinch = makeCornerPinch(axisPoint, axisDir, /*radius=*/0.4, /*pullStrength=*/0.5);

        Vec3 testPoint{0.3, 0.0, 0.5};  // dentro del radio de 0.4
        Vec3 disp = pinch(testPoint);
        Vec3 newPoint = testPoint + disp;
        double oldRadial = std::sqrt(testPoint.x * testPoint.x + testPoint.y * testPoint.y);
        double newRadial = std::sqrt(newPoint.x * newPoint.x + newPoint.y * newPoint.y);
        std::printf("Punto de prueba: distancia radial al eje antes=%.4f despues=%.4f\n", oldRadial, newRadial);
        assert(newRadial < oldRadial);  // se acerco al eje

        Vec3 farPoint{0.9, 0.9, 0.5};  // fuera del radio de 0.4 (dist = ~1.27)
        Vec3 farDisp = pinch(farPoint);
        assert(farDisp.norm() < 1e-9);  // fuera de radio, sin efecto

        Mesh pinched = applyDisplacement(cube, pinch);
        QualityReport r = evaluateMesh(pinched);
        printReport("cubo con corner pinch (esquina concava simulada)", r);
        assert(r.avgSJ < base.avgSJ);
    }

    // --- Caso 6: a proposito, llevamos un defecto al extremo para
    // confirmar que el mecanismo SI puede producir elementos invalidos
    // cuando se le pide con suficiente severidad (si nunca pudiera, el
    // inyector no serviria para probar el futuro modulo de reparacion
    // contra casos realmente malos).
    {
        // pullStrength > 1.0 a proposito: con 0.98 el campo contrae mucho
        // pero nunca cruza el eje (radialDist nuevo sigue siendo positivo
        // y monotono en r, verificado a mano antes de este ajuste -- cero
        // elementos invalidos, el mecanismo simplemente no llega tan lejos
        // con ese parametro). Con pullStrength=1.5 el punto SI cruza al
        // otro lado del eje cerca de el, doblando la malla sobre si misma.
        auto brutalPinch = makeCornerPinch({0, 0, 0}, {0, 0, 1}, /*radius=*/0.9, /*pullStrength=*/1.5);
        Mesh ruined = applyDisplacement(cube, brutalPinch);
        QualityReport r = evaluateMesh(ruined);
        printReport("cubo con pinch extremo pullStrength=1.5 (caso de estres)", r);
        assert(r.nInvalid > 0);
        std::printf("Caso 6 OK: con pullStrength > 1.0 SI aparecen elementos invalidos, como se espera.\n");
    }

    std::printf("\nTodas las pruebas de inyeccion de defectos pasaron.\n");
    return 0;
}
