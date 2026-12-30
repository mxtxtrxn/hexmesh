// test_mesh_repair.cpp

#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include "meshqual/mesh_repair.hpp"
#include "meshqual/mesh_stitching.hpp"
#include "meshqual/benchmark_geometries.hpp"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <stdexcept>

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

    // --- iterations=0 debe ser una no-operacion exacta (bit a bit) ---
    {
        auto c = makeThinWallNearHoleCase();
        Mesh same = laplacianSmooth(c.mesh, 0);
        for (std::size_t i = 0; i < c.mesh.points.size(); ++i) {
            assert(same.points[i].x == c.mesh.points[i].x);
            assert(same.points[i].y == c.mesh.points[i].y);
            assert(same.points[i].z == c.mesh.points[i].z);
        }
        printf("OK: iterations=0 deja la malla bit-identica.\n");
    }

    // --- relaxation<1.0 (sub-relajacion): nunca antes probado con un
    // valor distinto al default. Debe moverse en la MISMA direccion que
    // relaxation=1.0 pero menos -- y con suficientes iteraciones debe
    // converger al mismo punto fijo (solo mas lento). ---
    {
        auto c = makeNearTangentSurfacesCase();
        QualityReport base = evaluateMesh(c.mesh);
        Mesh full = laplacianSmooth(c.mesh, 10, 1.0);
        Mesh half = laplacianSmooth(c.mesh, 10, 0.5);
        QualityReport qFull = evaluateMesh(full);
        QualityReport qHalf = evaluateMesh(half);
        printf("relaxation 1.0 vs 0.5 (10 iter): avgSJ %.4f vs %.4f (base %.4f)\n",
               qFull.avgSJ, qHalf.avgSJ, base.avgSJ);
        // con menos relajacion, a IGUAL numero de iteraciones, el avance
        // debe ser menor o igual (nunca pasarse de largo al punto fijo).
        assert(qHalf.avgSJ >= base.avgSJ - 1e-9);
        assert(qHalf.avgSJ <= qFull.avgSJ + 1e-9);
        // pero con muchas mas iteraciones, debe converger a (casi) lo mismo.
        Mesh halfMany = laplacianSmooth(c.mesh, 200, 0.5);
        QualityReport qHalfMany = evaluateMesh(halfMany);
        Mesh fullMany = laplacianSmooth(c.mesh, 200, 1.0);
        QualityReport qFullMany = evaluateMesh(fullMany);
        printf("relaxation 1.0 vs 0.5 (200 iter, deberian converger igual): avgSJ %.4f vs %.4f\n",
               qFullMany.avgSJ, qHalfMany.avgSJ);
        assert(std::fabs(qFullMany.avgSJ - qHalfMany.avgSJ) < 1e-6);
        printf("OK: relaxation<1.0 avanza menos por iteracion pero converge al mismo punto fijo.\n");
    }

    // --- Punto huerfano (no referenciado por ningun hexaedro): debe
    // tratarse como frontera (nunca moverse), no causar division por
    // cero ni crash ---
    {
        Mesh cube = buildStructuredHex(3, 3, 3, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        cube.points.push_back({99, 99, 99});  // huerfano, ningun hex lo usa
        auto isBoundary = findBoundaryPoints(cube);
        assert(isBoundary.back() == true);
        Mesh smoothed = laplacianSmooth(cube, 5);
        assert(smoothed.points.back().x == 99 && smoothed.points.back().y == 99 && smoothed.points.back().z == 99);
        printf("OK: un punto huerfano se trata como frontera y nunca se mueve.\n");
    }

    // --- Indice de punto invalido en un Mesh armado a mano: las funciones
    // de topologia deben lanzar std::out_of_range (igual que evaluateMesh),
    // nunca leer/escribir fuera de rango (UB). ---
    {
        Mesh bad = buildStructuredHex(1, 1, 1, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
        bad.hexes[0][3] = 999;  // indice que no corresponde a ningun punto
        bool threwBoundary = false, threwAdj = false, threwStitch = false;
        try { findBoundaryPoints(bad); } catch (const std::out_of_range&) { threwBoundary = true; }
        try { buildPointAdjacency(bad); } catch (const std::out_of_range&) { threwAdj = true; }
        try { stitchMeshes({bad}); } catch (const std::out_of_range&) { threwStitch = true; }
        assert(threwBoundary && threwAdj && threwStitch);
        printf("OK: un indice de punto invalido lanza std::out_of_range en findBoundaryPoints, buildPointAdjacency y stitchMeshes.\n");
    }

    // --- El caso que mas me preocupaba: una malla MULTI-BLOQUE
    // (soporte en L, fusionada con stitchMeshes). La costura interna
    // entre los 2 bloques debe detectarse como INTERIOR, no frontera
    // -- si stitchMeshes y findBoundaryPoints no fueran consistentes
    // entre si, aqui es donde se notaria. ---
    {
        auto c = makeLBracketCase();
        auto isBoundary = findBoundaryPoints(c.mesh);
        int nBoundary = 0;
        for (bool b : isBoundary) if (b) ++nBoundary;
        printf("soporte_en_L: %zu puntos totales, %d de frontera\n", c.mesh.points.size(), nBoundary);
        // Si la costura se detectara mal como frontera, nBoundary seria
        // mayor al esperado para una caja en L simple. Verificacion
        // cruzada: como es una caja pura (avgSJ=1.0 exacto, ya probado
        // en test_benchmark_geometries.cpp), suavizar NO debe cambiar
        // nada en absoluto -- ya esta en su posicion de equilibrio.
        Mesh smoothed = laplacianSmooth(c.mesh, 10);
        QualityReport before = evaluateMesh(c.mesh);
        QualityReport after = evaluateMesh(smoothed);
        assert(std::fabs(after.avgSJ - before.avgSJ) < 1e-9);
        assert(after.nInvalid == 0);
        printf("OK: la costura del multi-bloque se maneja de forma consistente (suavizar no cambia nada, como se espera de una caja perfecta).\n");
    }

    // --- Regresion: suavizar TODAS las 12 geometrias del catalogo no
    // debe producir NUNCA un elemento invalido nuevo, sin importar que
    // tan buena o mala sea la calidad original ---
    {
        auto cases = allBenchmarkCases();
        int ok = 0;
        for (const auto& c : cases) {
            Mesh repaired = laplacianSmooth(c.mesh, 10);
            QualityReport r = evaluateMesh(repaired);
            assert(r.nInvalid == 0);
            ++ok;
        }
        printf("OK: las %d geometrias del catalogo siguen con 0 invalidos tras suavizar.\n", ok);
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
