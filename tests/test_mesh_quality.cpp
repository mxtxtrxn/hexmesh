// test_mesh_quality.cpp
//
// Pruebas de sanidad. Sin internet no hay forma de validar contra una
// herramienta de referencia externa, asi que estas pruebas son nuestra
// unica red de seguridad para este modulo. Compilar y correr en verde
// antes de usar mesh_quality.hpp en cualquier otro lado.

#include "meshqual/mesh_quality.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <limits>

using namespace meshqual;

bool approxEqual(double a, double b, double eps = 1e-9) {
    return std::fabs(a - b) < eps;
}

int main() {
    // Caso 1: cubo unitario perfecto -> scaled Jacobian debe ser 1.0
    // (valor documentado por la libreria Verdict para el "unit cube").
    HexVerts cube = {{
        {0,0,0}, {1,0,0}, {1,1,0}, {0,1,0},
        {0,0,1}, {1,0,1}, {1,1,1}, {0,1,1}
    }};
    double qCube = elementScaledJacobian(cube);
    std::printf("Caso 1 - Cubo unitario: scaled Jacobian = %f (esperado 1.0)\n", qCube);
    assert(approxEqual(qCube, 1.0));
    assert(classify(qCube) == Quality::kAcceptable);

    // Caso 2: elemento "volteado" (intercambiamos la cara superior por la
    // inferior) -> debe dar negativo y clasificar como invalido.
    HexVerts inverted = {{
        cube[4], cube[5], cube[6], cube[7],
        cube[0], cube[1], cube[2], cube[3]
    }};
    double qInv = elementScaledJacobian(inverted);
    std::printf("Caso 2 - Elemento volteado: scaled Jacobian = %f (esperado negativo)\n", qInv);
    assert(qInv < 0.0);
    assert(classify(qInv) == Quality::kInvalid);

    // Caso 3: caja estirada (sigue siendo "perfecta" en forma, solo
    // escalada distinto por eje) -> debe seguir dando 1.0, porque el
    // scaled Jacobian es invariante a escalado por eje en una caja recta.
    HexVerts stretched = {{
        {0,0,0}, {2,0,0}, {2,1,0}, {0,1,0},
        {0,0,3}, {2,0,3}, {2,1,3}, {0,1,3}
    }};
    double qStretch = elementScaledJacobian(stretched);
    std::printf("Caso 3 - Caja 2x1x3: scaled Jacobian = %f (esperado 1.0)\n", qStretch);
    assert(approxEqual(qStretch, 1.0));

    // Caso 4: esquina desplazada hacia el interior (simula el tipo de
    // defecto que reportan los malladores octree cerca de geometria
    // concava) -> debe quedar invalido o pobre, pero lo medimos sin
    // asumir el valor exacto de antemano.
    HexVerts skewed = cube;
    skewed[2] = {0.6, 0.6, 0.0};  // vertice 2 desplazado hacia el centro
    double qSkew = elementScaledJacobian(skewed);
    std::printf("Caso 4 - Esquina desplazada: scaled Jacobian = %f\n", qSkew);
    assert(qSkew < 0.5);  // confirmamos que cae fuera del rango aceptable

    // Caso 5: desplazamiento leve (una esquina movida poco) -> debe
    // seguir siendo valido (>0) pero con calidad reducida frente al
    // cubo perfecto.
    HexVerts slightlySkewed = cube;
    slightlySkewed[2] = {1.1, 1.1, 0.0};
    double qSlight = elementScaledJacobian(slightlySkewed);
    std::printf("Caso 5 - Esquina levemente movida: scaled Jacobian = %f\n", qSlight);
    assert(qSlight > 0.0 && qSlight < 1.0);

    // Caso 6 - Invariancia a la escala: un cubo perfecto diminuto debe dar
    // SJ = 1.0 igual que el cubo unitario. Antes, con arista <= ~6e-6 el
    // producto de longitudes caia por debajo de epsilon y se reportaba
    // SJ = 0.0 (invalido) para un cubo geometricamente perfecto.
    for (double s : {1e-5, 1e-6, 1e-9}) {
        HexVerts tiny = {{
            {0, 0, 0}, {s, 0, 0}, {s, s, 0}, {0, s, 0},
            {0, 0, s}, {s, 0, s}, {s, s, s}, {0, s, s}
        }};
        double qTiny = elementScaledJacobian(tiny);
        std::printf("Caso 6 - Cubo de arista %.0e: scaled Jacobian = %.12f (esperado 1.0)\n", s, qTiny);
        assert(approxEqual(qTiny, 1.0));
        assert(classify(qTiny) == Quality::kAcceptable);
    }

    // Caso 7 - Coordenadas no finitas: no deben clasificarse como aceptables
    // (antes classify(NaN) devolvia kAcceptable porque NaN <= 0.0 es false).
    {
        HexVerts nanCube = cube;
        nanCube[7] = {std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0};
        double qNan = elementScaledJacobian(nanCube);
        std::printf("Caso 7 - Cubo con 1 vertice NaN: scaled Jacobian = %f\n", qNan);
        assert(qNan == 0.0);
        assert(classify(qNan) == Quality::kInvalid);
        assert(classify(std::numeric_limits<double>::quiet_NaN()) == Quality::kInvalid);
        assert(classifyShape(std::numeric_limits<double>::quiet_NaN()) == Quality::kInvalid);
        assert(classifySkew(std::numeric_limits<double>::quiet_NaN()) == Quality::kInvalid);
    }

    std::printf("\nTodas las pruebas pasaron.\n");
    return 0;
}
