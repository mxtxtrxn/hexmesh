// feature_synthesis.hpp
//
// Features geometricas REALES (no defectos de calidad). Usa el mismo
// mecanismo de campo de desplazamiento que defect_injection.hpp, pero
// con un proposito distinto: aqui el desplazamiento construye una
// caracteristica mecanica real (un cunero), no simula un defecto de
// mallado. Se mantiene en un archivo separado para no mezclar los dos
// propositos bajo el mismo nombre.
//
// Dependencias: SOLO libreria estandar.

#pragma once
#include "meshqual/mesh_quality.hpp"
#include "meshqual/defect_injection.hpp"  // reusa DisplacementFn y smoothstep()
#include <cmath>
#include <cassert>

namespace meshqual {

// Cunero (keyway): aplana una franja angular estrecha cerca del borde
// exterior de un cilindro ya construido, empujando los puntos hacia un
// plano a distancia (radius - depth) del eje. Calibrado por barrido:
// depth > ~0.13 (con esta resolucion de referencia) empieza a invertir
// elementos; depth=0.12 es el punto mas profundo que se mantiene
// 100% valido.
inline DisplacementFn makeKeywayNotch(double radius, double depth, double halfAngleWidth) {
    assert(radius > 0.0 && "makeKeywayNotch: radius debe ser > 0");
    assert(depth > 0.0 && depth < radius && "makeKeywayNotch: depth debe estar en (0, radius)");
    assert(halfAngleWidth > 0.0 && "makeKeywayNotch: halfAngleWidth debe ser > 0");
    return [radius, depth, halfAngleWidth](const Vec3& pos) -> Vec3 {
        double r = std::sqrt(pos.x * pos.x + pos.y * pos.y);
        if (r < std::numeric_limits<double>::epsilon()) {
            return {0, 0, 0};
        }
        double theta = std::atan2(pos.y, pos.x);
        double dtheta = std::atan2(std::sin(theta), std::cos(theta));  // wraparound correcto
        double angWeight = smoothstep(halfAngleWidth, halfAngleWidth * 0.3, std::fabs(dtheta));
        double radWeight = smoothstep(radius * 0.5, radius * 0.95, r);
        double w = angWeight * radWeight;
        double targetR = radius - depth;
        double newR = r + (targetR - r) * w;
        if (newR >= r) {
            return {0, 0, 0};  // nunca empujar hacia afuera
        }
        double scale = newR / r;
        return { pos.x * (scale - 1.0), pos.y * (scale - 1.0), 0.0 };
    };
}

}  // namespace meshqual
