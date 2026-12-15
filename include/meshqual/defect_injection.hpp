// defect_injection.hpp
//
// Inyeccion de defectos CONTROLADOS y REPRODUCIBLES sobre una malla ya
// valida, para recrear -- sin reimplementar un mallador octree generico
// (eso seria un proyecto aparte de anios) -- el tipo de problema de
// calidad que la literatura reporta en malladores reales:
//   - ruido generico de "snapping" al borde (jitter aleatorio)
//   - paredes delgadas aplastadas (compresion anisotropica local)
//   - esquinas concavas que "pellizcan" la malla hacia una arista
//
// Dependencias: SOLO libreria estandar (<random>, <functional>, <cmath>,
// <memory>, <algorithm>).
//
// Diseno: cada generador devuelve un DisplacementFn (una funcion de
// posicion -> desplazamiento). applyDisplacement() construye una malla
// NUEVA (nunca muta la original) sumando ese desplazamiento a cada
// punto -- asi siempre podemos comparar antes/despues con
// evaluateMesh() de mesh_quality.hpp.
//
// Todos los campos usan funciones de decaimiento SUAVES (gaussiana o
// smoothstep) en vez de cortes abruptos: un desplazamiento que cambia
// de golpe en el borde de una region puede, el solo, invertir elementos
// justo ahi -- eso seria un defecto fabricado por nuestro propio
// inyector, no uno realista.

#pragma once
#include "meshqual/mesh_quality.hpp"
#include <functional>
#include <random>
#include <memory>
#include <cmath>
#include <algorithm>
#include <cassert>

namespace meshqual {

using DisplacementFn = std::function<Vec3(const Vec3& pos)>;

// Aplica un campo de desplazamiento a TODOS los puntos de la malla.
// Devuelve una copia -- `mesh` original queda intacto.
inline Mesh applyDisplacement(const Mesh& mesh, const DisplacementFn& field) {
    Mesh out = mesh;
    for (auto& p : out.points) {
        p = p + field(p);
    }
    return out;
}

// smoothstep clasico: 0 en edge0, 1 en edge1, transicion suave (derivada
// nula en ambos extremos). Si edge0 > edge1 el resultado se invierte
// naturalmente (1 en edge0, 0 en edge1) -- se usa asi en makeCornerPinch.
//
// HALLAZGO del audit: con edge0==edge1 la formula original dividia por
// cero (0/0 => NaN), que se habria propagado en silencio a traves de
// cualquier campo de desplazamiento que use esta funcion (ningun
// crash, solo coordenadas NaN contaminando la malla resultante). Varios
// llamadores (makeCornerPinch, makeKeywayNotch) reciben edge0/edge1
// derivados de parametros del usuario (radius, halfAngleWidth) que en
// teoria podrian coincidir. En vez de solo documentar la precondicion,
// se vuelve numericamente segura: edge0==edge1 (dentro de epsilon) se
// trata como un escalon duro, no como un error.
inline double smoothstep(double edge0, double edge1, double x) {
    if (std::fabs(edge1 - edge0) < std::numeric_limits<double>::epsilon()) {
        return (x < edge0) ? 0.0 : 1.0;
    }
    double t = std::clamp((x - edge0) / (edge1 - edge0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// --- 1. Jitter aleatorio acotado ---
// Cada punto se desplaza en una direccion 3D uniforme (muestreada via 3
// normales independientes y normalizando -- el metodo correcto; dos
// angulos muestreados uniforme NO dan direcciones uniformes en la
// esfera, concentrarian puntos cerca de los polos) con magnitud
// uniforme en [0, maxMagnitude]. Determinista: misma seed -> mismo
// resultado exacto, verificado en test_defect_injection.cpp.
inline DisplacementFn makeRandomJitter(double maxMagnitude, unsigned seed) {
    assert(maxMagnitude >= 0.0 && "makeRandomJitter: maxMagnitude no puede ser negativo");
    auto rng = std::make_shared<std::mt19937>(seed);
    auto magDist = std::make_shared<std::uniform_real_distribution<double>>(0.0, maxMagnitude);
    auto normalDist = std::make_shared<std::normal_distribution<double>>(0.0, 1.0);

    return [rng, magDist, normalDist](const Vec3& /*pos*/) -> Vec3 {
        Vec3 dir{(*normalDist)(*rng), (*normalDist)(*rng), (*normalDist)(*rng)};
        double n = dir.norm();
        if (n < std::numeric_limits<double>::epsilon()) {
            dir = {1.0, 0.0, 0.0};
            n = 1.0;
        }
        double mag = (*magDist)(*rng);
        return dir * (mag / n);
    };
}

// --- 2. Compresion anisotropica local (simula pared delgada) ---
// Define un plano (planePoint, planeNormal unitario). Un punto a
// distancia con signo d del plano se "empuja" hacia el plano: su
// distancia efectiva pasa de d a d*squeezeFactor (squeezeFactor < 1
// aplasta, > 1 separaria). El efecto se pesa con una gaussiana de
// escala `scale` centrada en el plano, asi que lejos del plano el
// desplazamiento decae suavemente a cero -- sin corte abrupto.
//
// ADVERTENCIA (confirmada empiricamente en test_defect_injection.cpp,
// no es una suposicion): si planeNormal coincide con un eje de la
// grilla estructurada subyacente (p.ej. {0,0,1} sobre una malla
// construida con buildStructuredHex), el desplazamiento resultante
// depende solo de esa coordenada y es IDENTICO para toda una capa de
// puntos -- la malla sigue siendo una extrusion perfecta con
// espaciado no uniforme, y cada hexaedro se queda como una caja
// rectangular exacta (Scaled Jacobian = 1.0 en todos, sin excepcion).
// Esto no simula nada realista: una pared delgada real casi nunca esta
// alineada con la grilla del mallador. Para obtener corte (shear) de
// verdad hay que usar un planeNormal OBLICUO respecto a los ejes de la
// grilla (p.ej. {1,1,1} normalizado).
inline DisplacementFn makeSlabSqueeze(Vec3 planePoint, Vec3 planeNormal,
                                       double scale, double squeezeFactor) {
    // scale=0 dividiria por cero dentro del exp() de la lambda (ahi si
    // seria silencioso: exp(-d*d/0) da -inf o NaN segun el signo de d,
    // y ese NaN se propagaria sin aviso a cada punto de la malla).
    assert(scale > 0.0 && "makeSlabSqueeze: scale debe ser > 0");
    double nlen = planeNormal.norm();
    Vec3 n = (nlen > std::numeric_limits<double>::epsilon())
                 ? planeNormal * (1.0 / nlen)
                 : Vec3{0, 0, 1};

    return [planePoint, n, scale, squeezeFactor](const Vec3& pos) -> Vec3 {
        double d = (pos - planePoint).dot(n);
        double w = std::exp(-(d * d) / (2.0 * scale * scale));
        double effectiveFactor = 1.0 + (squeezeFactor - 1.0) * w;
        double dNew = d * effectiveFactor;
        return n * (dNew - d);
    };
}

// --- 3. Pellizco hacia un eje (simula esquina concava) ---
// Define una recta (axisPoint, axisDir unitario). Un punto dentro de
// `radius` de esa recta se jala hacia ella: su distancia radial se
// reduce en una fraccion `pullStrength` (0 = sin efecto, 1 = lo manda
// exactamente sobre el eje), con decaimiento smoothstep desde el centro
// (efecto maximo) hasta `radius` (efecto nulo).
inline DisplacementFn makeCornerPinch(Vec3 axisPoint, Vec3 axisDir,
                                       double radius, double pullStrength) {
    // radius=0 haria que smoothstep(0,0,radialDist) cayera en el caso
    // edge0==edge1 -- ya es seguro desde el fix anterior, pero radius=0
    // de todas formas no tiene sentido fisico aqui (un pellizco de
    // radio cero no pellizca nada), asi que se documenta como invalido.
    assert(radius > 0.0 && "makeCornerPinch: radius debe ser > 0");
    double dlen = axisDir.norm();
    Vec3 d = (dlen > std::numeric_limits<double>::epsilon())
                 ? axisDir * (1.0 / dlen)
                 : Vec3{0, 0, 1};

    return [axisPoint, d, radius, pullStrength](const Vec3& pos) -> Vec3 {
        Vec3 ap = pos - axisPoint;
        double t = ap.dot(d);
        Vec3 closest = axisPoint + d * t;
        Vec3 radial = pos - closest;
        double radialDist = radial.norm();
        if (radialDist < std::numeric_limits<double>::epsilon()) {
            return {0, 0, 0};  // ya esta sobre el eje, nada que hacer
        }
        double w = smoothstep(radius, 0.0, radialDist);  // 1 en el centro, 0 en radius
        return radial * (-pullStrength * w);
    };
}

}  // namespace meshqual
