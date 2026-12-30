// test_point_welding.cpp
//
// Prueba directa de PointWelder como utilidad independiente -- antes
// solo se probaba indirectamente a traves de stitchMeshes() y
// weldTriangleSoup(). Ahora que es una clase publica compartida por
// dos modulos, merece su propia prueba explicita.

#include "meshqual/point_welding.hpp"
#include <cassert>
#include <cstdio>

using namespace meshqual;

int main() {
    // --- Puntos identicos deben fusionarse al mismo indice ---
    {
        PointWelder w(1e-6);
        int a = w.findOrInsert({1.0, 2.0, 3.0});
        int b = w.findOrInsert({1.0, 2.0, 3.0});
        assert(a == b);
        assert(w.size() == 1);
        printf("OK: dos puntos identicos se fusionan al mismo indice.\n");
    }

    // --- Puntos distintos, pero dentro de tolerancia, se fusionan ---
    {
        PointWelder w(1e-3);
        int a = w.findOrInsert({0.0, 0.0, 0.0});
        int b = w.findOrInsert({0.0005, 0.0, 0.0});  // distancia 5e-4 < 1e-3
        assert(a == b);
        assert(w.size() == 1);
        printf("OK: puntos dentro de tolerancia se fusionan.\n");
    }

    // --- Puntos fuera de tolerancia NO se fusionan ---
    {
        PointWelder w(1e-3);
        int a = w.findOrInsert({0.0, 0.0, 0.0});
        int b = w.findOrInsert({0.01, 0.0, 0.0});  // distancia 0.01 > 1e-3
        assert(a != b);
        assert(w.size() == 2);
        printf("OK: puntos fuera de tolerancia quedan separados.\n");
    }

    // --- El orden de insercion se conserva en points() ---
    {
        PointWelder w(1e-6);
        w.findOrInsert({5.0, 0.0, 0.0});
        w.findOrInsert({3.0, 0.0, 0.0});
        w.findOrInsert({5.0, 0.0, 0.0});  // repetido, no agrega nada nuevo
        assert(w.size() == 2);
        assert(w.points()[0].x == 5.0);
        assert(w.points()[1].x == 3.0);
        printf("OK: el orden de primera aparicion se conserva.\n");
    }

    printf("\nTodas las pruebas de fusion de puntos pasaron.\n");
}
