// benchmark_geometries.hpp
//
// Catalogo central de las geometrias de benchmark: cada funcion arma UNA
// malla con nombre, categoria y descripcion. Las "nasty" (#10-12) se
// construyen combinando una geometria base (structured_mesh.hpp) con
// inyeccion de defectos controlada (defect_injection.hpp) -- no modelan
// la caracteristica CAD real (un barreno, por ejemplo, requeriria una
// operacion booleana que todavia no existe), sino la FIRMA de calidad
// que esa caracteristica deja en una malla real. Eso es exactamente lo
// que hace falta para probar el futuro modulo de reparacion.
//
// Dependencias: SOLO libreria estandar (<string>, <vector>, mas lo que
// ya traen mesh_quality.hpp / structured_mesh.hpp / defect_injection.hpp).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include "meshqual/structured_mesh.hpp"
#include "meshqual/defect_injection.hpp"
#include "meshqual/feature_synthesis.hpp"
#include "meshqual/mesh_stitching.hpp"
#include <string>
#include <vector>

namespace meshqual {

struct BenchmarkCase {
    std::string name;
    std::string category;     // "simple" | "nasty"
    std::string description;
    Mesh mesh;
};

// ---------------------------------------------------------------------
// Simples (ya existian como pruebas sueltas; se catalogan aqui en un
// solo lugar para que el reporte de benchmark las recorra todas igual).
// ---------------------------------------------------------------------

inline BenchmarkCase makeCubeCase() {
    Mesh m = buildStructuredHex(6, 6, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
    return {"cubo_unitario", "simple",
            "Cubo unitario -- linea base del pipeline, debe dar SJ=1.0 en todo.",
            std::move(m)};
}

inline BenchmarkCase makeBoxCase() {
    Mesh m = buildStructuredHex(8, 4, 3, makeBoxMapping({0, 0, 0}, {2, 1, 0.75}));
    return {"caja_rectangular", "simple",
            "Caja rectangular de dimensiones no uniformes.",
            std::move(m)};
}

inline BenchmarkCase makeCylinderCase() {
    Mesh m = buildStructuredHex(10, 10, 5, makeCylinderMapping(1.0, 2.0));
    return {"cilindro", "simple",
            "Cilindro solido via mapeo eliptico cuadrado->disco (ver limitacion "
            "conocida en las 4 esquinas, documentada en structured_mesh.hpp).",
            std::move(m)};
}

// #4 -- Esfera solida.
inline BenchmarkCase makeSphereCase() {
    Mesh m = buildStructuredHex(10, 10, 10, makeSphereMapping(1.0));
    return {"esfera", "simple",
            "Esfera solida via mapeo cubo->bola (generalizacion 3D del mapeo "
            "eliptico). Misma limitacion conocida que el cilindro en aristas/esquinas.",
            std::move(m)};
}

// #5 -- Caja con un corner redondeado (fillet), via TFI.
inline BenchmarkCase makeBoxWithFilletCase() {
    Mesh m = buildStructuredHex(10, 10, 4, makeFilletedBoxMapping(2.0, 1.5, 1.0, 0.4));
    return {"caja_con_fillet", "simple",
            "Caja rectangular con un corner redondeado (TFI/Coons patch). "
            "0 invalidos, avgSJ~0.98.",
            std::move(m)};
}

// #7 -- Eje con cunero (keyway).
inline BenchmarkCase makeShaftWithKeywayCase() {
    Mesh base = buildStructuredHex(16, 16, 4, makeCylinderMapping(1.0, 1.5));
    auto notch = makeKeywayNotch(/*radius=*/1.0, /*depth=*/0.12, /*halfAngleWidth=*/0.45);
    Mesh m = applyDisplacement(base, notch);
    return {"eje_con_cunero", "simple",
            "Eje cilindrico con cunero (ranura aplanada). 0 invalidos.",
            std::move(m)};
}

// #9 -- Engranaje simple (anular, con buje central).
inline BenchmarkCase makeGearCase() {
    Mesh m = buildStructuredHex(6, 48, 2,
                                 makeGearMapping(/*innerRadius=*/0.4, /*pitchRadius=*/1.0,
                                                 /*toothAmplitude=*/0.15, /*nTeeth=*/12,
                                                 /*height=*/0.3));
    return {"engranaje_simple", "simple",
            "Engranaje anular de 12 dientes, mapeo polar directo. 0 invalidos, 0 pobres.",
            std::move(m)};
}

// #6 -- Brida con barreno (simplificado a UN barreno central; ver nota
// en makeFlangeWithHoleMapping sobre por que no son varios).
inline BenchmarkCase makeFlangeWithHoleCase() {
    Mesh m = buildStructuredHex(6, 48, 2,
                                 makeFlangeWithHoleMapping(/*holeRadius=*/0.3,
                                                           /*halfWidth=*/1.0,
                                                           /*height=*/0.4));
    return {"brida_con_barreno", "mecanica_tipica",
            "Placa cuadrada con un barreno circular central, mapeo polar directo. "
            "0 invalidos, 0 pobres, minSJ=0.71 (kink conocido a 45 grados).",
            std::move(m)};
}

// #8 -- Soporte en L, via 2 bloques fusionados (mesh_stitching.hpp).
// Las resoluciones de ambos bloques se calibraron a mano para que
// coincidan EXACTO en la cara compartida (ver comentario en
// mesh_stitching.hpp sobre por que esto es un requisito, no un detalle).
inline BenchmarkCase makeLBracketCase() {
    double T = 1.0, H = 2.0, W = 2.5, Lz = 1.0;
    Mesh blockA = buildStructuredHex(4, 8, 3, makeBoxMapping({0, 0, 0}, {T, H, Lz}));
    Mesh blockB = buildStructuredHex(6, 4, 3, makeBoxMapping({T, 0, 0}, {W, T, Lz}));
    Mesh m = stitchMeshes({blockA, blockB});
    return {"soporte_en_L", "mecanica_tipica",
            "Soporte en L (2 bloques fusionados por nodos compartidos). "
            "0 invalidos, avgSJ=1.0 exacto (son cajas rectangulares puras).",
            std::move(m)};
}

// ---------------------------------------------------------------------
// Nasty (#10-12 del benchmark de la Fase 0).
// ---------------------------------------------------------------------

// #10 -- Pared delgada junto a barreno.
// Squeeze OBLICUO (un plano alineado a un eje de la grilla no genera
// shear real -- ver advertencia en defect_injection.hpp) localizado
// cerca de una esquina de la pieza, no por el centro: representa la
// franja de pared delgada que queda entre un barreno y la superficie
// exterior, sin modelar el barreno en si.
//
// Parametros calibrados por barrido (sweep.cpp, no elegidos a ojo):
// con scale=0.08 el mejor minSJ alcanzable fue 0.60 (nunca "pobre");
// hacia abajo de 0.05 el efecto casi desaparece (la banda queda mas
// angosta que el espaciado de la grilla, ~0.1 a esta resolucion, y casi
// ningun punto cae dentro de ella). scale=0.12 es el punto donde SI
// aparecen elementos pobres de forma consistente.
inline BenchmarkCase makeThinWallNearHoleCase() {
    Mesh base = buildStructuredHex(10, 10, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
    auto squeeze = makeSlabSqueeze({0.2, 0.2, 0.5}, {1, 1, 0}, /*scale=*/0.12, /*squeezeFactor=*/0.0);
    Mesh deformed = applyDisplacement(base, squeeze);
    return {"pared_delgada_junto_a_barreno", "nasty",
            "Compresion oblicua local (sf=0, colapso casi total), simula la pared "
            "delgada tipica junto a un barreno. Medido: ~12% de elementos pobres, 0 invalidos.",
            std::move(deformed)};
}

// #11 -- Esquina concava aguda.
// Hallazgo real durante la calibracion: con pullStrength <= 1.0, este
// campo (puramente radial, sin variacion angular) NUNCA baja de
// minSJ ~ 0.57-0.6, sin importar el radio ni la resolucion de malla --
// no genera corte angular local fuerte. Para producir elementos
// realmente "pobres" hace falta pullStrength > 1.0, lo cual es
// defendible: una esquina concava aguda real a veces SI produce
// elementos invertidos que requieren destrabado ("untangling"), no solo
// suavizado. radius=0.5, pullStrength=1.05 es el punto mas suave que
// ya cruza a "pobre" mientras se mantiene con 0 elementos invalidos.
inline BenchmarkCase makeSharpConcaveCornerCase() {
    Mesh base = buildStructuredHex(10, 10, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
    auto pinch = makeCornerPinch({1, 1, 0}, {0, 0, 1}, /*radius=*/0.5, /*pullStrength=*/1.05);
    Mesh deformed = applyDisplacement(base, pinch);
    return {"esquina_concava_aguda", "nasty",
            "Pellizco hacia una arista vertical real de la caja (no por el centro). "
            "Medido: minSJ~0.45, unos pocos elementos pobres, 0 invalidos.",
            std::move(deformed)};
}

// #12 -- Superficies casi tangentes.
// Compuesto: squeeze oblicuo + pinch adicional en la misma zona --
// representa el tipo de distorsion combinada que aparece cuando una
// pared delgada ademas se curva (p.ej. un fillet pequenio junto a una
// ranura), no un solo mecanismo aislado. Calibrado para ser
// deliberadamente el MAS severo de los tres casos nasty (medido:
// ~30% de elementos pobres), representando el peor escenario realista.
inline BenchmarkCase makeNearTangentSurfacesCase() {
    Mesh base = buildStructuredHex(12, 12, 6, makeBoxMapping({0, 0, 0}, {1, 1, 1}));
    auto squeeze = makeSlabSqueeze({0.5, 0.5, 0.5}, {1, 1, 1}, /*scale=*/0.10, /*squeezeFactor=*/0.03);
    auto pinch   = makeCornerPinch({0.5, 0.5, 0}, {0, 0, 1}, /*radius=*/0.3, /*pullStrength=*/0.6);
    Mesh afterSqueeze = applyDisplacement(base, squeeze);
    Mesh afterBoth    = applyDisplacement(afterSqueeze, pinch);
    return {"superficies_casi_tangentes", "nasty",
            "Squeeze + pinch compuesto, simula el hueco casi nulo entre dos "
            "superficies que casi se tocan. Medido: ~30% de elementos pobres, 0 invalidos "
            "-- el mas severo de los tres casos nasty, a proposito.",
            std::move(afterBoth)};
}

inline std::vector<BenchmarkCase> allBenchmarkCases() {
    std::vector<BenchmarkCase> cases;
    cases.push_back(makeCubeCase());
    cases.push_back(makeBoxCase());
    cases.push_back(makeCylinderCase());
    cases.push_back(makeSphereCase());
    cases.push_back(makeBoxWithFilletCase());
    cases.push_back(makeShaftWithKeywayCase());
    cases.push_back(makeGearCase());
    cases.push_back(makeFlangeWithHoleCase());
    cases.push_back(makeLBracketCase());
    cases.push_back(makeThinWallNearHoleCase());
    cases.push_back(makeSharpConcaveCornerCase());
    cases.push_back(makeNearTangentSurfacesCase());
    return cases;
}

}  // namespace meshqual
