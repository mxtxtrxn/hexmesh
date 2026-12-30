// mesh_quality.hpp
//
// Nucleo de metricas de calidad para elementos hexaedricos.
// Dependencias: SOLO la libreria estandar de C++ (<array>, <cmath>,
// <algorithm>, <limits>, <vector>). Nada de Eigen, Boost, CGAL, etc.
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

// Las 12 aristas de un hexaedro, en indices locales (0-7).
inline constexpr std::array<std::array<int, 2>, 12> kHexEdges = {{
    {0, 1}, {1, 2}, {2, 3}, {3, 0},  // inferior
    {4, 5}, {5, 6}, {6, 7}, {7, 4},  // superior
    {0, 4}, {1, 5}, {2, 6}, {3, 7}   // verticales
}};

// Jacobiano escalado en UN vertice: producto triple de las 3 aristas que
// salen de ese vertice, normalizado por el producto de sus longitudes.
// Rango: [-1, 1]. Negativo o cero => el elemento esta invertido/degenerado
// en esa esquina.
//
// Se normaliza cada arista por separado (vectores unitarios) en vez de
// dividir por el producto l1*l2*l3: ese producto caia por debajo de
// epsilon para elementos pequenos pero perfectamente validos (p.ej. un
// cubo con arista 5e-6 tiene producto 1.25e-16 < epsilon) y los marcaba
// como degenerados (SJ=0, "invalido"). Con vectores unitarios el
// resultado es invariante a la escala (misma direccion => mismo valor)
// y el producto triple queda acotado a [-1, 1]. Una arista nula o no
// finita (coordenadas NaN/Inf) devuelve 0.0.
inline double cornerScaledJacobian(const HexVerts& v, int cornerIdx) {
    const auto& n = kHexNeighbors[static_cast<std::size_t>(cornerIdx)];
    Vec3 e1 = v[static_cast<std::size_t>(n[0])] - v[static_cast<std::size_t>(cornerIdx)];
    Vec3 e2 = v[static_cast<std::size_t>(n[1])] - v[static_cast<std::size_t>(cornerIdx)];
    Vec3 e3 = v[static_cast<std::size_t>(n[2])] - v[static_cast<std::size_t>(cornerIdx)];

    double l1 = e1.norm();
    double l2 = e2.norm();
    double l3 = e3.norm();
    if (!std::isfinite(l1) || !(l1 > 0.0) ||
        !std::isfinite(l2) || !(l2 > 0.0) ||
        !std::isfinite(l3) || !(l3 > 0.0)) {
        return 0.0;  // arista nula o no finita => calidad nula, no division por cero
    }
    Vec3 u1 = e1 * (1.0 / l1);
    Vec3 u2 = e2 * (1.0 / l2);
    Vec3 u3 = e3 * (1.0 / l3);
    return u1.cross(u2).dot(u3);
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

// --- Metricas adicionales (Fase 1) ---
// Las definiciones se eligieron para ser: (a) consistentes con la
// familia de metricas de Verdict/CUBIT citada en phase0_report.md,
// (b) verificables a mano en el cubo unitario, y (c) calculables con
// aritmetica basica (sin dependencias externas).
//
// Aspect Ratio (rango [1, +inf), aceptable <= 4):
//   max(longitudes de las 12 aristas) / min(longitudes de las 12 aristas).
//   Mide estiramiento. Un cubo perfecto da 1.0.
//
// Skew (rango [0, 1], aceptable <= 0.5):
//   max |cos(angulo)| sobre los 3 pares de aristas en cada una de las 8
//   esquinas. Mide desviacion respecto a ortogonalidad (0 = perfecto,
//   1 = colapsado/degenerado). Es la forma angular directa equivalente a
//   "max(|90-angle|)/90" expresada via coseno, facil de verificar.
//
// Shape (rango [0, 1], aceptable >= 0.3):
//   min sobre las 8 esquinas de la medida de forma "mean-ratio" 3D:
//     shape_corner = 3 * |det(J)|^(2/3) / (|e1|^2 + |e2|^2 + |e3|^2)
//   donde e1,e2,e3 son las aristas salientes y det(J)=e1·(e2 x e3).
//   Para un cubo perfecto da 1.0. Penaliza tanto distorsion angular
//   como anisotropia de longitudes en la esquina.

// Un hexaedro con alguna coordenada no finita (NaN/Inf) no es geometria
// valida: cada metrica debe reportar el peor valor posible en vez de
// propagar NaN (las comparaciones con NaN son siempre false, lo que
// antes hacia que classify() lo contara como kAcceptable).
inline bool hasFiniteCoordinates(const HexVerts& v) {
    for (const auto& p : v) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
            return false;
        }
    }
    return true;
}

inline double elementAspectRatio(const HexVerts& v) {
    if (!hasFiniteCoordinates(v)) {
        return std::numeric_limits<double>::infinity();
    }
    double minL = std::numeric_limits<double>::infinity();
    double maxL = 0.0;
    for (const auto& e : kHexEdges) {
        double len = (v[static_cast<std::size_t>(e[1])] - v[static_cast<std::size_t>(e[0])]).norm();
        minL = std::min(minL, len);
        maxL = std::max(maxL, len);
    }
    if (!(minL > 0.0)) {
        return std::numeric_limits<double>::infinity();
    }
    return maxL / minL;
}

inline double elementSkew(const HexVerts& v) {
    if (!hasFiniteCoordinates(v)) {
        return 1.0;
    }
    double maxSkew = 0.0;
    for (int i = 0; i < 8; ++i) {
        const auto& n = kHexNeighbors[static_cast<std::size_t>(i)];
        Vec3 e1 = v[static_cast<std::size_t>(n[0])] - v[static_cast<std::size_t>(i)];
        Vec3 e2 = v[static_cast<std::size_t>(n[1])] - v[static_cast<std::size_t>(i)];
        Vec3 e3 = v[static_cast<std::size_t>(n[2])] - v[static_cast<std::size_t>(i)];
        double l1 = e1.norm();
        double l2 = e2.norm();
        double l3 = e3.norm();
        if (!(l1 > 0.0) || !(l2 > 0.0) || !(l3 > 0.0)) {
            return 1.0; // degenerado
        }
        double c12 = std::fabs(e1.dot(e2) / (l1 * l2));
        double c13 = std::fabs(e1.dot(e3) / (l1 * l3));
        double c23 = std::fabs(e2.dot(e3) / (l2 * l3));
        maxSkew = std::max(maxSkew, std::max(c12, std::max(c13, c23)));
    }
    return maxSkew;
}

inline double elementShape(const HexVerts& v) {
    if (!hasFiniteCoordinates(v)) {
        return 0.0;
    }
    double minShape = std::numeric_limits<double>::infinity();
    for (int i = 0; i < 8; ++i) {
        const auto& n = kHexNeighbors[static_cast<std::size_t>(i)];
        Vec3 e1 = v[static_cast<std::size_t>(n[0])] - v[static_cast<std::size_t>(i)];
        Vec3 e2 = v[static_cast<std::size_t>(n[1])] - v[static_cast<std::size_t>(i)];
        Vec3 e3 = v[static_cast<std::size_t>(n[2])] - v[static_cast<std::size_t>(i)];
        double detJ = e1.cross(e2).dot(e3);
        double sumSq = e1.dot(e1) + e2.dot(e2) + e3.dot(e3);
        // Solo sumSq == 0 es degenerado (antes se comparaba contra
        // epsilon, lo que daba shape=0 a cubos validos de arista < ~3e-9).
        if (!(sumSq > 0.0)) {
            minShape = std::min(minShape, 0.0);
            continue;
        }
        double detTerm = std::pow(std::fabs(detJ), 2.0 / 3.0);
        double s = 3.0 * detTerm / sumSq;
        // Para elementos invertidos (detJ < 0) la forma geometrica es
        // la misma pero la orientacion es mala; reportamos 0 para no
        // dar una forma "buena" a un elemento invalido.
        if (!(detJ > 0.0)) s = 0.0;
        // Acotar numericamente a [0,1]
        s = std::max(0.0, std::min(1.0, s));
        minShape = std::min(minShape, s);
    }
    return minShape;
}

enum class Quality { kInvalid, kPoor, kAcceptable };

// Nota: las comparaciones se escriben como !(x > 0.0) / !(x >= 0.0) para
// que un valor NaN caiga del lado de kInvalid (con "x <= 0.0" NaN daba
// false y terminaba clasificado como kAcceptable).
inline Quality classify(double scaledJacobian) {
    if (!(scaledJacobian > 0.0)) return Quality::kInvalid;
    if (scaledJacobian < 0.5)  return Quality::kPoor;
    return Quality::kAcceptable;
}

inline Quality classifyShape(double shape) {
    if (!(shape > 0.0)) return Quality::kInvalid;
    if (shape < 0.3)  return Quality::kPoor;
    return Quality::kAcceptable;
}

inline Quality classifySkew(double skew) {
    // skew: 0 perfecto, 1 degenerado
    if (!(skew >= 0.0) || skew >= 1.0) return Quality::kInvalid;
    if (skew > 0.5)  return Quality::kPoor;
    return Quality::kAcceptable;
}

inline Quality classifyAspectRatio(double ar) {
    if (!std::isfinite(ar) || ar > 1e12) return Quality::kInvalid;
    if (ar > 4.0) return Quality::kPoor;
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
    // Scaled Jacobian (metrica principal)
    double minSJ = std::numeric_limits<double>::infinity();
    double maxSJ = -std::numeric_limits<double>::infinity();
    double avgSJ = 0.0;
    int nInvalid = 0;
    int nPoor = 0;
    int nAcceptable = 0;
    // Shape (mean-ratio)
    double minShape = std::numeric_limits<double>::infinity();
    double maxShape = -std::numeric_limits<double>::infinity();
    double avgShape = 0.0;
    int nShapePoor = 0;      // < 0.3 (incluye invalidos por forma)
    // Skew
    double minSkew = std::numeric_limits<double>::infinity();
    double maxSkew = -std::numeric_limits<double>::infinity();
    double avgSkew = 0.0;
    int nSkewPoor = 0;       // > 0.5
    // Aspect Ratio
    double minAR = std::numeric_limits<double>::infinity();
    double maxAR = -std::numeric_limits<double>::infinity();
    double avgAR = 0.0;
    int nARPoor = 0;         // > 4
    int nTotal = 0;
};

inline HexVerts hexFromMesh(const Mesh& mesh, const std::array<int, 8>& hexIdx) {
    HexVerts v{};
    for (int i = 0; i < 8; ++i) {
        // .at() a proposito, no operator[]: Mesh es un struct publico
        // sin invariantes propios. Ver comentario original en evaluateMesh.
        v[static_cast<std::size_t>(i)] = mesh.points.at(static_cast<std::size_t>(hexIdx.at(static_cast<std::size_t>(i))));
    }
    return v;
}

inline QualityReport evaluateMesh(const Mesh& mesh) {
    QualityReport r;
    r.nTotal = static_cast<int>(mesh.hexes.size());
    double sumSJ = 0.0, sumShape = 0.0, sumSkew = 0.0, sumAR = 0.0;
    for (const auto& hexIdx : mesh.hexes) {
        HexVerts v = hexFromMesh(mesh, hexIdx);
        double q = elementScaledJacobian(v);
        double sh = elementShape(v);
        double sk = elementSkew(v);
        double ar = elementAspectRatio(v);

        r.minSJ = std::min(r.minSJ, q);
        r.maxSJ = std::max(r.maxSJ, q);
        sumSJ += q;
        switch (classify(q)) {
            case Quality::kInvalid:    ++r.nInvalid;    break;
            case Quality::kPoor:       ++r.nPoor;       break;
            case Quality::kAcceptable: ++r.nAcceptable; break;
        }

        r.minShape = std::min(r.minShape, sh);
        r.maxShape = std::max(r.maxShape, sh);
        sumShape += sh;
        if (classifyShape(sh) != Quality::kAcceptable) ++r.nShapePoor;

        r.minSkew = std::min(r.minSkew, sk);
        r.maxSkew = std::max(r.maxSkew, sk);
        sumSkew += sk;
        if (classifySkew(sk) != Quality::kAcceptable) ++r.nSkewPoor;

        r.minAR = std::min(r.minAR, ar);
        r.maxAR = std::max(r.maxAR, ar);
        sumAR += ar;
        if (classifyAspectRatio(ar) != Quality::kAcceptable) ++r.nARPoor;
    }
    if (r.nTotal > 0) {
        r.avgSJ = sumSJ / r.nTotal;
        r.avgShape = sumShape / r.nTotal;
        r.avgSkew = sumSkew / r.nTotal;
        r.avgAR = sumAR / r.nTotal;
    } else {
        r.minSJ = r.maxSJ = r.avgSJ = 0.0;
        r.minShape = r.maxShape = r.avgShape = 0.0;
        r.minSkew = r.maxSkew = r.avgSkew = 0.0;
        r.minAR = r.maxAR = r.avgAR = 0.0;
    }
    return r;
}

}  // namespace meshqual
