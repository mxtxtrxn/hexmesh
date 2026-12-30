#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include "meshqual/mesh_stitching.hpp"
#include <cstdio>
#include <cassert>
#include <cmath>
#include <set>

using namespace meshqual;

int main() {
    // Dos cajas 1x1x1 pegadas por la cara x=1 (comparten esa cara
    // exactamente, misma resolucion en y,z).
    Mesh blockA = buildStructuredHex(4, 4, 4, makeBoxMapping({0,0,0}, {1,1,1}));
    Mesh blockB = buildStructuredHex(4, 4, 4, makeBoxMapping({1,0,0}, {2,1,1}));

    int naivePoints = static_cast<int>(blockA.points.size() + blockB.points.size());
    int naiveHexes  = static_cast<int>(blockA.hexes.size() + blockB.hexes.size());

    Mesh stitched = stitchMeshes({blockA, blockB});

    printf("puntos: naive=%d fusionado=%d\n", naivePoints, (int)stitched.points.size());
    printf("hexaedros: naive=%d fusionado=%d (debe ser igual, no se pierden elementos)\n",
           naiveHexes, (int)stitched.hexes.size());

    // La cara compartida (x=1) tiene 5x5=25 puntos. Esos deben fusionarse
    // (contarse una sola vez), asi que el total fusionado debe ser
    // exactamente naivePoints - 25.
    assert(stitched.hexes.size() == static_cast<std::size_t>(naiveHexes));
    assert(stitched.points.size() == static_cast<std::size_t>(naivePoints - 25));
    printf("OK: se fusionaron exactamente los 25 puntos de la cara compartida.\n");

    // La malla fusionada debe seguir siendo 100% valida (calidad identica
    // a dos cajas perfectas, ya que la fusion no mueve ningun punto).
    QualityReport r = evaluateMesh(stitched);
    printf("calidad: elem=%d inval=%d minSJ=%.4f avgSJ=%.4f\n",
           r.nTotal, r.nInvalid, r.minSJ, r.avgSJ);
    assert(r.nInvalid == 0);
    assert(r.minSJ > 0.999);  // deben seguir siendo cajas perfectas

    // Verificacion de conectividad real: un punto en la cara compartida
    // debe aparecer en hexaedros de AMBOS bloques (no solo "cerca", el
    // MISMO indice).
    // Buscamos el indice del punto (1,0,0) (esquina compartida).
    int sharedIdx = -1;
    for (std::size_t i = 0; i < stitched.points.size(); ++i) {
        const auto& p = stitched.points[i];
        if (std::fabs(p.x-1.0)<1e-9 && std::fabs(p.y-0.0)<1e-9 && std::fabs(p.z-0.0)<1e-9) {
            sharedIdx = static_cast<int>(i);
            break;
        }
    }
    assert(sharedIdx >= 0);
    int usedByBlockARange = 0, usedByBlockBRange = 0;
    // Los hexaedros de blockA son los primeros 4*4*4=64, los de blockB los siguientes 64.
    for (std::size_t h = 0; h < stitched.hexes.size(); ++h) {
        for (int k = 0; k < 8; ++k) {
            if (stitched.hexes[h][static_cast<std::size_t>(k)] == sharedIdx) {
                if (h < 64) usedByBlockARange++; else usedByBlockBRange++;
            }
        }
    }
    printf("el punto compartido (1,0,0) aparece en %d referencias del bloque A y %d del bloque B\n",
           usedByBlockARange, usedByBlockBRange);
    assert(usedByBlockARange > 0 && usedByBlockBRange > 0);
    printf("OK: el punto compartido conecta hexaedros de AMBOS bloques (fusion real, no solo visual).\n");

    printf("\nTodas las pruebas de stitching pasaron.\n");
}
