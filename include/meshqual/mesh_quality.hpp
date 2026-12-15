// mesh_quality.hpp
//
// Nucleo de metricas de calidad para elementos hexaedricos.
// Dependencias: SOLO la libreria estandar de C++ (<array>, <cmath>,
// <algorithm>, <limits>). Nada de Eigen, Boost, CGAL, etc.
//
// Convencion de orden de vertices del hexaedro (VTK_HEXAHEDRON / Exodus):
//   Cara inferior (vista desde afuera, sentido antihorario): 0, 1, 2, 3
//   Cara superior (misma orientacion, justo encima de 0,1,2,3): 4, 5, 6, 7
//   Aristas verticales: 0-4, 1-5, 2-6, 3-7
//
// Esta convencion debe respetarse en TODO el proyecto (I/O, generador de
// malla, reparacion) para que las metricas sean validas.

#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <limits>
#include <vector>

namespace meshqual {

struct Vec3 {
    double x, y, z;

    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }

    Vec3 cross(const Vec3& o) const {
        return {
            y * o.z - z * o.y,
            z * o.x - x * o.z,
            x * o.y - y * o.x
        };
    }

    double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }

    double norm() const { return std::sqrt(dot(*this)); }
};

using HexVerts = std::array<Vec3, 8>;

// Para cada vertice i, los indices de sus 3 vecinos en un orden que
// preserva la orientacion positiva (verificado con el cubo unitario en
// test_mesh_quality.cpp -- no cambiar esta tabla sin re-correr las pruebas).
inline constexpr std::array<std::array<int, 3>, 8> kHexNeighbors = {{
    {1, 3, 4},  // vertice 0
    {2, 0, 5},  // vertice 1
    {3, 1, 6},  // vertice 2
    {0, 2, 7},  // vertice 3
    {7, 5, 0},  // vertice 4
    {4, 6, 1},  // vertice 5
    {5, 7, 2},  // vertice 6
    {6, 4, 3}   // vertice 7
}};

// Jacobiano escalado en UN vertice: producto triple de las 3 aristas que
// salen de ese vertice, normalizado por el producto de sus longitudes.
// Rango: [-1, 1]. Negativo o cero => el elemento esta invertido/degenerado
// en esa esquina.
inline double cornerScaledJacobian(const HexVerts& v, int cornerIdx) {
    const auto& n = kHexNeighbors[static_cast<std::size_t>(cornerIdx)];
    Vec3 e1 = v[static_cast<std::size_t>(n[0])] - v[static_cast<std::size_t>(cornerIdx)];
    Vec3 e2 = v[static_cast<std::size_t>(n[1])] - v[static_cast<std::size_t>(cornerIdx)];
    Vec3 e3 = v[static_cast<std::size_t>(n[2])] - v[static_cast<std::size_t>(cornerIdx)];

    double lengths = e1.norm() * e2.norm() * e3.norm();
    if (lengths < std::numeric_limits<double>::epsilon()) {
        return 0.0;  // arista de longitud ~0 => calidad nula, no division por cero
    }
    double tripleProduct = e1.cross(e2).dot(e3);
    return tripleProduct / lengths;
}

// Jacobiano escalado del elemento completo: el minimo entre las 8 esquinas.
// Esta es la metrica de aceptacion principal del proyecto (umbral >= 0.5,
// segun la libreria Verdict / convencion de CUBIT).
inline double elementScaledJacobian(const HexVerts& v) {
    double minQ = std::numeric_limits<double>::infinity();
    for (int i = 0; i < 8; ++i) {
        minQ = std::min(minQ, cornerScaledJacobian(v, i));
    }
    return minQ;
}

enum class Quality { kInvalid, kPoor, kAcceptable };

inline Quality classify(double scaledJacobian) {
    if (scaledJacobian <= 0.0) return Quality::kInvalid;
    if (scaledJacobian < 0.5)  return Quality::kPoor;
    return Quality::kAcceptable;
}

// --- A partir de aqui: operar sobre una MALLA completa, no un solo hex ---
// Esto faltaba: hasta ahora solo podiamos medir un hexaedro aislado. El
// criterio de exito del proyecto ("% de elementos con SJ >= 0.5") solo
// tiene sentido sobre una malla real con muchos elementos.

// Malla indexada: los puntos se comparten entre hexaedros vecinos (como
// en cualquier formato de malla real: VTK, Abaqus .inp, etc.), en vez de
// repetir coordenadas por cada elemento.
struct Mesh {
    std::vector<Vec3> points;
    std::vector<std::array<int, 8>> hexes;
};

struct QualityReport {
    double minSJ = std::numeric_limits<double>::infinity();
    double maxSJ = -std::numeric_limits<double>::infinity();
    double avgSJ = 0.0;
    int nInvalid = 0;
    int nPoor = 0;
    int nAcceptable = 0;
    int nTotal = 0;
};

inline QualityReport evaluateMesh(const Mesh& mesh) {
    QualityReport r;
    r.nTotal = static_cast<int>(mesh.hexes.size());
    double sum = 0.0;
    for (const auto& hexIdx : mesh.hexes) {
        HexVerts v{};
        for (int i = 0; i < 8; ++i) {
            // .at() a proposito, no operator[]: Mesh es un struct publico
            // sin invariantes propios (nada impide construir uno con
            // indices de hexaedro que no corresponden a ningun punto
            // real -- por ejemplo, armando `hexes` y `points` a mano en
            // vez de via buildStructuredHex/stitchMeshes). Con
            // operator[] eso seria lectura fuera de rango (UB real,
            // no solo NaN); con .at() falla con una excepcion clara.
            // El costo (una comparacion de mas por acceso) es
            // insignificante frente al riesgo que evita.
            v[static_cast<std::size_t>(i)] = mesh.points.at(static_cast<std::size_t>(hexIdx.at(static_cast<std::size_t>(i))));
        }
        double q = elementScaledJacobian(v);
        r.minSJ = std::min(r.minSJ, q);
        r.maxSJ = std::max(r.maxSJ, q);
        sum += q;
        switch (classify(q)) {
            case Quality::kInvalid:    ++r.nInvalid;    break;
            case Quality::kPoor:       ++r.nPoor;       break;
            case Quality::kAcceptable: ++r.nAcceptable; break;
        }
    }
    r.avgSJ = (r.nTotal > 0) ? sum / r.nTotal : 0.0;
    return r;
}

}  // namespace meshqual
