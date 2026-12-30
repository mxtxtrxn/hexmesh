// test_phase1_metrics.cpp
// Fase 1: verifica Shape, Skew, Aspect Ratio con casos manualmente calculables.

#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include "meshqual/benchmark_geometries.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <limits>

using namespace meshqual;

static bool approx(double a, double b, double eps = 1e-9) { return std::fabs(a - b) < eps; }

int main() {
    std::setbuf(stdout, nullptr);

    // Caso base: cubo unitario perfecto.
    HexVerts cube = {{
        {0,0,0}, {1,0,0}, {1,1,0}, {0,1,0},
        {0,0,1}, {1,0,1}, {1,1,1}, {0,1,1}
    }};

    double sj = elementScaledJacobian(cube);
    double sh = elementShape(cube);
    double sk = elementSkew(cube);
    double ar = elementAspectRatio(cube);
    std::printf("cubo: SJ=%.6f Shape=%.6f Skew=%.6f AR=%.6f\n", sj, sh, sk, ar);
    assert(approx(sj, 1.0));
    assert(approx(sh, 1.0));
    assert(approx(sk, 0.0));
    assert(approx(ar, 1.0));
    assert(classifyShape(sh) == Quality::kAcceptable);
    assert(classifySkew(sk) == Quality::kAcceptable);
    assert(classifyAspectRatio(ar) == Quality::kAcceptable);

    // Caja estirada 2x1x4: sigue ortogonal (skew 0, shape 1 por ser rectangular alineado?)
    // Para una caja rectangular alineada a ejes, las esquinas son ortogonales => skew 0.
    // Shape: e1=(2,0,0),e2=(0,1,0),e3=(0,0,4), detJ=8, sumSq=4+1+16=21, shape=3*8^(2/3)/21.
    // Eso NO es 1.0 (penaliza anisotropia) - lo cual es correcto.
    HexVerts box = {{
        {0,0,0}, {2,0,0}, {2,1,0}, {0,1,0},
        {0,0,4}, {2,0,4}, {2,1,4}, {0,1,4}
    }};
    double sjb = elementScaledJacobian(box);
    double shb = elementShape(box);
    double skb = elementSkew(box);
    double arb = elementAspectRatio(box);
    std::printf("caja 2x1x4: SJ=%.6f Shape=%.6f Skew=%.6f AR=%.6f\n", sjb, shb, skb, arb);
    assert(approx(sjb, 1.0));  // SJ es invariante a escalado por eje en caja recta
    assert(approx(skb, 0.0));  // sigue ortogonal
    assert(approx(arb, 4.0));  // max(2,1,4)/min(2,1,4)=4
    assert(shb > 0.0 && shb < 1.0); // penaliza anisotropia
    assert(classifyAspectRatio(arb) == Quality::kAcceptable); // 4.0 es limite aceptable

    // Elemento invertido: shape debe ser 0 (no reportar forma buena a invalido)
    HexVerts inverted = {{ cube[4], cube[5], cube[6], cube[7], cube[0], cube[1], cube[2], cube[3] }};
    double sji = elementScaledJacobian(inverted);
    double shi = elementShape(inverted);
    std::printf("invertido: SJ=%.6f Shape=%.6f\n", sji, shi);
    assert(sji < 0.0);
    assert(shi == 0.0);

    // Esquina muy desplazada (caso conocido del test existente): skew alto / shape bajo
    HexVerts skewed = cube;
    skewed[2] = {0.6, 0.6, 0.0};
    double sjs = elementScaledJacobian(skewed);
    double shs = elementShape(skewed);
    double sks = elementSkew(skewed);
    std::printf("skewed: SJ=%.6f Shape=%.6f Skew=%.6f\n", sjs, shs, sks);
    assert(sjs < 0.5);
    assert(shs < 0.8);
    assert(sks > 0.0);

    // Arista degenerada (longitud ~0) => AR infinito / skew degenerado
    HexVerts deg = cube;
    deg[1] = deg[0]; // colapsa arista 0-1
    double ard = elementAspectRatio(deg);
    double skd = elementSkew(deg);
    std::printf("degenerado: AR=%.6f Skew=%.6f\n", ard, skd);
    assert(std::isinf(ard));
    assert(skd == 1.0);

    // --- evaluateMesh integra todas las metricas ---
    {
        Mesh m = buildStructuredHex(4, 4, 4, makeBoxMapping({0,0,0}, {1,1,1}));
        QualityReport r = evaluateMesh(m);
        std::printf("malla cubo 4x4x4: minSJ=%.4f avgSJ=%.4f minShape=%.4f avgShape=%.4f maxSkew=%.4f avgSkew=%.4f maxAR=%.4f avgAR=%.4f\n",
                    r.minSJ, r.avgSJ, r.minShape, r.avgShape, r.maxSkew, r.avgSkew, r.maxAR, r.avgAR);
        assert(r.nTotal == 64);
        assert(r.nInvalid == 0);
        assert(approx(r.minSJ, 1.0));
        assert(approx(r.minShape, 1.0));
        assert(approx(r.maxSkew, 0.0));
        assert(approx(r.maxAR, 1.0));
        assert(r.nShapePoor == 0);
        assert(r.nSkewPoor == 0);
        assert(r.nARPoor == 0);
    }

    // --- Las 12 geometrias del catalogo: todas las metricas finitas y coherentes ---
    {
        auto cases = allBenchmarkCases();
        for (const auto& c : cases) {
            QualityReport r = evaluateMesh(c.mesh);
            assert(r.nTotal > 0);
            assert(std::isfinite(r.minSJ));
            assert(std::isfinite(r.minShape));
            assert(std::isfinite(r.maxSkew));
            assert(std::isfinite(r.maxAR));
            assert(r.minShape >= 0.0 && r.maxShape <= 1.0);
            assert(r.minSkew >= 0.0 && r.maxSkew <= 1.0);
            assert(r.minAR >= 1.0);
            // coherencia: ningun invalido por SJ debe tener forma aceptable reportada como buena globalmente falsa
            std::printf("[%-32s] SJ[min=%.3f avg=%.3f] Shape[min=%.3f] Skew[max=%.3f] AR[max=%.3f]\n",
                        c.name.c_str(), r.minSJ, r.avgSJ, r.minShape, r.maxSkew, r.maxAR);
        }
        assert(cases.size() == 12);
    }

    // --- Invariancia a la escala en las 4 metricas: una caja diminuta
    // perfecta debe dar SJ=1, Shape=1, Skew=0, AR=1 y 0 invalidos. Antes
    // SJ y Shape comparaban contra epsilon absoluto y marcaban como
    // invalidos elementos validos de escala ~1e-5 o menor. ---
    {
        HexVerts tiny = {{
            {0, 0, 0}, {1e-9, 0, 0}, {1e-9, 1e-9, 0}, {0, 1e-9, 0},
            {0, 0, 1e-9}, {1e-9, 0, 1e-9}, {1e-9, 1e-9, 1e-9}, {0, 1e-9, 1e-9}
        }};
        std::printf("cubo 1e-9: SJ=%.9f Shape=%.9f Skew=%.9f AR=%.9f\n",
                    elementScaledJacobian(tiny), elementShape(tiny),
                    elementSkew(tiny), elementAspectRatio(tiny));
        assert(approx(elementScaledJacobian(tiny), 1.0));
        assert(approx(elementShape(tiny), 1.0));
        assert(approx(elementSkew(tiny), 0.0));
        assert(approx(elementAspectRatio(tiny), 1.0));

        Mesh tinyMesh = buildStructuredHex(2, 2, 2, makeBoxMapping({0, 0, 0}, {1e-5, 1e-5, 1e-5}));
        QualityReport rt = evaluateMesh(tinyMesh);
        std::printf("malla cubo lado 1e-5: minSJ=%.6f minShape=%.6f maxSkew=%.6f maxAR=%.6f inv=%d\n",
                    rt.minSJ, rt.minShape, rt.maxSkew, rt.maxAR, rt.nInvalid);
        assert(rt.nInvalid == 0);
        assert(approx(rt.minSJ, 1.0));
        assert(approx(rt.minShape, 1.0));
        assert(approx(rt.maxSkew, 0.0));
        assert(approx(rt.maxAR, 1.0));
    }

    // --- Coordenadas NaN: un elemento con un vertice no finito debe
    // contar como invalido en TODAS las metricas (no como aceptable). ---
    {
        Mesh m = buildStructuredHex(2, 2, 2, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        m.points[13] = {std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::quiet_NaN()};  // centro: lo tocan los 8 hexaedros
        QualityReport r = evaluateMesh(m);
        std::printf("cubo con centro NaN: inv=%d acept=%d minSJ=%.3f minShape=%.3f maxSkew=%.3f maxAR=%.3f\n",
                    r.nInvalid, r.nAcceptable, r.minSJ, r.minShape, r.maxSkew, r.maxAR);
        assert(r.nInvalid == 8);
        assert(r.nAcceptable == 0);
        assert(r.minSJ == 0.0);
        assert(r.minShape == 0.0);
        assert(r.maxSkew == 1.0);
        assert(std::isinf(r.maxAR));
        assert(r.nARPoor == 8);
        assert(!std::isnan(r.minSJ) && !std::isnan(r.avgSJ) && !std::isnan(r.minShape));
    }

    std::printf("\nTodas las pruebas de metricas Fase 1 pasaron.\n");
    return 0;
}
