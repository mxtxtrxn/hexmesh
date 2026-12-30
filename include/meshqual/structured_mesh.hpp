// structured_mesh.hpp
//
// Generador de malla hexaedrica ESTRUCTURADA a partir de un mapeo
// parametrico. Esto reemplaza a Gmsh (descartado por la restriccion de
// "solo libreria estandar, sin internet"): en vez de leer un CAD
// arbitrario, nosotros definimos la geometria como una funcion
// matematica explicita de (u,v,w) en [0,1]^3 -> mundo real.
//
// Dependencias: SOLO libreria estandar (<vector>, <functional>, <cmath>).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include <functional>
#include <cmath>
#include <memory>
#include <cassert>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace meshqual {

using MappingFn = std::function<Vec3(double u, double v, double w)>;

// Construye una malla hexaedrica estructurada de ni x nj x nk elementos,
// evaluando `mapping` en una grilla uniforme de (u,v,w) en [0,1]^3.
// El orden de vertices de cada hexaedro generado respeta la convencion
// documentada en mesh_quality.hpp (verificado en test_structured_mesh.cpp).
inline Mesh buildStructuredHex(int ni, int nj, int nk, const MappingFn& mapping) {
    // HALLAZGO del audit: sin esta validacion, ni/nj/nk<=0 no truena --
    // produce silenciosamente una malla con puntos NaN (division i/ni
    // con ni=0) y CERO hexaedros (el bucle de generacion de elementos
    // simplemente no itera), sin ningun aviso. Mejor fallar fuerte y
    // claro aqui que dejar que un caller reciba una malla vacia/con NaN
    // sin saber por que.
    assert(ni > 0 && nj > 0 && nk > 0 && "buildStructuredHex: ni, nj, nk deben ser > 0");
    Mesh mesh;
    const int npx = ni + 1, npy = nj + 1, npz = nk + 1;
    mesh.points.resize(static_cast<std::size_t>(npx) * static_cast<std::size_t>(npy) * static_cast<std::size_t>(npz));

    auto idx = [npx, npy](int i, int j, int k) {
        return i + j * npx + k * npx * npy;
    };

    for (int k = 0; k < npz; ++k) {
        for (int j = 0; j < npy; ++j) {
            for (int i = 0; i < npx; ++i) {
                double u = static_cast<double>(i) / ni;
                double v = static_cast<double>(j) / nj;
                double w = static_cast<double>(k) / nk;
                mesh.points[static_cast<std::size_t>(idx(i, j, k))] = mapping(u, v, w);
            }
        }
    }

    mesh.hexes.reserve(static_cast<std::size_t>(ni) * static_cast<std::size_t>(nj) * static_cast<std::size_t>(nk));
    for (int k = 0; k < nk; ++k) {
        for (int j = 0; j < nj; ++j) {
            for (int i = 0; i < ni; ++i) {
                mesh.hexes.push_back({
                    idx(i,     j,     k),
                    idx(i + 1, j,     k),
                    idx(i + 1, j + 1, k),
                    idx(i,     j + 1, k),
                    idx(i,     j,     k + 1),
                    idx(i + 1, j,     k + 1),
                    idx(i + 1, j + 1, k + 1),
                    idx(i,     j + 1, k + 1)
                });
            }
        }
    }
    return mesh;
}

// --- Mapeos concretos para las geometrias del benchmark ---

// Caja rectangular (incluye el cubo como caso particular). Mapeo afin
// trivial -- sirve como prueba de linea base: debe dar scaled Jacobian
// = 1.0 en todos los elementos, sin excepcion.
inline MappingFn makeBoxMapping(Vec3 lo, Vec3 hi) {
    return [lo, hi](double u, double v, double w) -> Vec3 {
        return {
            lo.x + u * (hi.x - lo.x),
            lo.y + v * (hi.y - lo.y),
            lo.z + w * (hi.z - lo.z)
        };
    };
}

// Cilindro solido. La seccion transversal cuadrada [0,1]x[0,1] se mapea
// al disco unitario con el mapeo eliptico (Fernandez-Guasti / "elliptical
// grid mapping"): x = u*sqrt(1 - v^2/2), y = v*sqrt(1 - u^2/2), con
// (u,v) ya centrados en [-1,1]. A diferencia de un mapeo polar ingenuo,
// este NO colapsa el centro a un punto, asi que no produce hexaedros
// degenerados en el eje -- se verifica numericamente en
// test_structured_mesh.cpp, no solo se asume.
//
// LIMITACION CONOCIDA (medida, no teorica): el mapeo concentra corte
// (shear) en las 4 esquinas del cuadrado parametrico (donde u y v
// llegan a +-1 simultaneamente). Ahi el scaled Jacobian cae por debajo
// del umbral de aceptacion (0.5) y NO mejora al refinar la malla --
// es una propiedad geometrica del mapeo, no un artefacto de resolucion.
// Sigue siendo valido (sin elementos invertidos) en toda la prueba
// realizada. Si mas adelante esto resulta inaceptable para el benchmark,
// la alternativa conocida es un mapeo tipo "O-grid" (anillo exterior +
// bloque central), mas complejo de implementar; se deja pendiente.
inline MappingFn makeCylinderMapping(double radius, double height) {
    assert(radius > 0.0 && "makeCylinderMapping: radius debe ser > 0");
    return [radius, height](double u01, double v01, double w) -> Vec3 {
        double u = 2.0 * u01 - 1.0;
        double v = 2.0 * v01 - 1.0;
        double x = u * std::sqrt(std::max(0.0, 1.0 - (v * v) / 2.0));
        double y = v * std::sqrt(std::max(0.0, 1.0 - (u * u) / 2.0));
        return { radius * x, radius * y, height * w };
    };
}

// Esfera solida: generalizacion a 3D del mismo truco del mapeo eliptico
// (cubo solido -> bola solida). Verificado: el centro va al centro, y
// una esquina del cubo cae EXACTAMENTE sobre la esfera (|r|=1).
//
// LIMITACION CONOCIDA (misma familia que el cilindro): la calidad
// empeora en las 12 aristas y 8 esquinas del cubo parametrico, y NO
// mejora al refinar -- es geometrica, no de discretizacion. Con
// resolucion 10x10x10 da minSJ~0.10, avgSJ~0.71, 0 invalidos.
inline MappingFn makeSphereMapping(double radius) {
    assert(radius > 0.0 && "makeSphereMapping: radius debe ser > 0");
    return [radius](double u, double v, double w) -> Vec3 {
        double X = 2.0 * u - 1.0, Y = 2.0 * v - 1.0, Z = 2.0 * w - 1.0;
        double x = X * std::sqrt(std::max(0.0, 1.0 - Y*Y/2.0 - Z*Z/2.0 + Y*Y*Z*Z/3.0));
        double y = Y * std::sqrt(std::max(0.0, 1.0 - Z*Z/2.0 - X*X/2.0 + Z*Z*X*X/3.0));
        double z = Z * std::sqrt(std::max(0.0, 1.0 - X*X/2.0 - Y*Y/2.0 + X*X*Y*Y/3.0));
        return { radius * x, radius * y, radius * z };
    };
}

// Engranaje anular (buje interior -> puntas de diente exteriores).
// Mapeo POLAR directo -- a proposito, no reusa makeCylinderMapping:
// modular un patron periodico por angulo necesita que las lineas de la
// grilla SIGAN el angulo, y el mapeo eliptico del cilindro no lo hace
// (sus lineas son del cuadrado original, no de circulos concentricos).
// Sin singularidad en el centro: nunca llega a r=0 porque hay un radio
// interior minimo (el buje/barreno central de un engranaje real).
// Resolucion angular minima recomendada: ~4-6x nTeeth (verificado con
// nTeeth=12: 48 divisiones angulares da 0 invalidos, 0 pobres).
inline MappingFn makeGearMapping(double innerRadius, double pitchRadius,
                                  double toothAmplitude, int nTeeth, double height) {
    assert(innerRadius > 0.0 && "makeGearMapping: innerRadius debe ser > 0 (es anular, sin bore no hay buje)");
    assert(pitchRadius > innerRadius && "makeGearMapping: pitchRadius debe ser > innerRadius");
    assert(toothAmplitude >= 0.0 && toothAmplitude < pitchRadius - innerRadius
           && "makeGearMapping: toothAmplitude demasiado grande, el diente cruzaria el buje interior");
    assert(nTeeth > 0 && "makeGearMapping: nTeeth debe ser > 0");
    return [innerRadius, pitchRadius, toothAmplitude, nTeeth, height]
           (double u, double v, double w) -> Vec3 {
        double theta = 2.0 * M_PI * v;
        double outerR = pitchRadius + toothAmplitude * std::cos(nTeeth * theta);
        double r = innerRadius + u * (outerR - innerRadius);
        return { r * std::cos(theta), r * std::sin(theta), w * height };
    };
}

// Placa cuadrada con UN barreno circular central. Mapeo polar directo
// (misma familia que el engranaje): radio desde holeRadius (borde del
// barreno) hasta la distancia al borde del cuadrado en esa direccion,
// via la formula cerrada L/max(|cos|,|sin|). Sin singularidad -- nunca
// llega a r=0 porque el barreno ya empieza en holeRadius>0.
//
// Simplificacion deliberada: UN barreno central, no varios barrenos de
// perno en patron circular como tendria una brida real -- modelar
// varios agujeros discretos en una sola malla estructurada requeriria
// multi-bloque mucho mas elaborado (un bloque anular por cada barreno);
// esto representa el caso de un solo barreno central, mas simple pero
// igual de util como benchmark (misma firma de calidad: transicion
// circulo->cuadrado, con el mismo kink de calidad en los 45 grados que
// el engranaje tiene en sus dientes).
inline MappingFn makeFlangeWithHoleMapping(double holeRadius, double halfWidth, double height) {
    assert(holeRadius > 0.0 && "makeFlangeWithHoleMapping: holeRadius debe ser > 0");
    assert(halfWidth > holeRadius && "makeFlangeWithHoleMapping: halfWidth debe ser > holeRadius");
    return [holeRadius, halfWidth, height](double u, double v, double w) -> Vec3 {
        double theta = 2.0 * M_PI * v;
        double c = std::cos(theta), s = std::sin(theta);
        double outerR = halfWidth / std::max(std::fabs(c), std::fabs(s));
        double r = holeRadius + u * (outerR - holeRadius);
        return { r * c, r * s, w * height };
    };
}

namespace detail {

// Curvas de frontera + formula TFI (Coons patch) para una caja con UN
// corner redondeado. El corner "P11" de la TFI se redefine como el
// punto medio del arco (45 grados) -- no hay corner fisico ahi, la TFI
// solo necesita que las 4 curvas compartan un punto comun.
//
// IMPORTANTE (hallazgo real, no obvio a priori): top() y bottom() deben
// recorrerse en la MISMA direccion de s (P00->P10 y P01->P11
// respectivamente). La primera version de esto tenia top() al reves
// (P11->P01) y la formula TFI daba resultados completamente
// incorrectos en los bordes izquierdo/derecho -- se detecto
// verificando tfi(0,t)==left(t) ANTES de construir la malla 3D, no
// despues.
struct FilletedBoxSection {
    double Lx, Ly, R;
    Vec3 P00{0, 0, 0}, P10, P01, P11, center;
    double t1, s1;

    FilletedBoxSection(double lx, double ly, double r) : Lx(lx), Ly(ly), R(r) {
        P10 = {Lx, 0, 0};
        P01 = {0, Ly, 0};
        center = {Lx - R, Ly - R, 0};
        double ang45 = M_PI / 4.0;
        P11 = {center.x + R * std::cos(ang45), center.y + R * std::sin(ang45), 0};

        double straightR = Ly - R, arcR = R * ang45;
        t1 = straightR / (straightR + arcR);
        double straightS = Lx - R, arcS = R * ang45;
        s1 = straightS / (straightS + arcS);
    }

    Vec3 bottom(double s) const { return {s * Lx, 0, 0}; }
    Vec3 left(double t) const { return {0, t * Ly, 0}; }

    Vec3 right(double t) const {
        if (t <= t1) {
            double frac = t / t1;
            return {Lx, frac * (Ly - R), 0};
        }
        double frac = (t - t1) / (1 - t1);
        double angle = frac * (M_PI / 4.0);
        return {center.x + R * std::cos(angle), center.y + R * std::sin(angle), 0};
    }

    // P01 (s=0) -> P11 (s=1): misma orientacion que bottom().
    Vec3 top(double s) const {
        if (s <= s1) {
            double frac = s / s1;
            return {frac * (Lx - R), Ly, 0};
        }
        double frac = (s - s1) / (1 - s1);
        double angle = (M_PI / 2.0) - frac * (M_PI / 4.0);
        return {center.x + R * std::cos(angle), center.y + R * std::sin(angle), 0};
    }

    Vec3 tfi(double s, double t) const {
        Vec3 b = bottom(s), tp = top(s), l = left(t), r = right(t);
        Vec3 blend = (b * (1 - t)) + (tp * t) + (l * (1 - s)) + (r * s);
        Vec3 corner = (P00 * ((1 - s) * (1 - t))) + (P10 * (s * (1 - t)))
                    + (P01 * ((1 - s) * t)) + (P11 * (s * t));
        return blend - corner;
    }
};

}  // namespace detail

// Caja con UN corner redondeado (fillet), via interpolacion transfinita
// (TFI / Coons patch) sobre la seccion transversal, extruida en z.
// Verificado: 0 elementos invalidos en 3 resoluciones (8,12,16),
// avgSJ ~0.98 -- mucho mejor que los casos "nasty", consistente con
// ser una geometria "simple".
inline MappingFn makeFilletedBoxMapping(double Lx, double Ly, double Lz, double filletRadius) {
    // Precondicion real de la construccion TFI (ver FilletedBoxSection):
    // si filletRadius >= Lx o >= Ly, straightR/straightS se vuelven
    // negativos y t1/s1 pierden sentido geometrico (la curva "recta" de
    // ese tramo tendria longitud negativa). filletRadius=0 SI es valido
    // (ver comentario junto a t1/s1: se reduce a "sin fillet").
    assert(filletRadius >= 0.0 && filletRadius < Lx && filletRadius < Ly
           && "makeFilletedBoxMapping: filletRadius debe ser < Lx y < Ly");
    auto section = std::make_shared<detail::FilletedBoxSection>(Lx, Ly, filletRadius);
    return [section, Lz](double s, double t, double w) -> Vec3 {
        Vec3 p = section->tfi(s, t);
        return {p.x, p.y, w * Lz};
    };
}

}  // namespace meshqual

