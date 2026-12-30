// test_stl_io.cpp
//
// El caso mas importante de este archivo es el primero: un STL binario
// escrito a mano, byte por byte, con los patrones IEEE-754 calculados
// independientemente (no generados por nuestro propio writeSTLBinary).
// Si solo probaramos escribir-y-releer con nuestro propio codigo, un
// malentendido compartido entre el lector y el escritor (p.ej. el
// orden de bytes al reves en ambos) pasaria desapercibido. Probar
// contra bytes conocidos de antemano es lo que realmente confirma que
// entendemos el formato, no solo que somos consistentes con nosotros
// mismos.

#include "meshqual/stl_io.hpp"
#include "meshqual/surface_mesh.hpp"
#include <cassert>
#include <cstdio>
#include <cstdint>
#include <fstream>
#include <vector>

using namespace meshqual;

void writeBytes(const std::string& path, const std::vector<unsigned char>& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

int main() {
    std::setbuf(stdout, nullptr);

    // --- Caso 1: STL binario de UN triangulo, construido a mano ---
    // Patrones IEEE-754 de precision simple, verificados independientemente:
    //   0.0f = 0x00000000 -> bytes LE: 00 00 00 00
    //   1.0f = 0x3F800000 -> bytes LE: 00 00 80 3F
    // Triangulo: (0,0,0), (1,0,0), (0,1,0), normal (0,0,1).
    {
        std::vector<unsigned char> bytes;
        bytes.insert(bytes.end(), 80, 0x00);  // cabecera de 80 bytes, sin usar
        // contador de triangulos = 1 (little-endian): 01 00 00 00
        bytes.insert(bytes.end(), {0x01, 0x00, 0x00, 0x00});
        auto f0 = [](unsigned char a0,unsigned char a1,unsigned char a2,unsigned char a3) {
            return std::vector<unsigned char>{a0,a1,a2,a3};
        };
        auto ZERO = f0(0x00,0x00,0x00,0x00);
        auto ONE  = f0(0x00,0x00,0x80,0x3F);
        // normal (0,0,1)
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        bytes.insert(bytes.end(), ONE.begin(), ONE.end());
        // v0 (0,0,0)
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        // v1 (1,0,0)
        bytes.insert(bytes.end(), ONE.begin(), ONE.end());
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        // v2 (0,1,0)
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        bytes.insert(bytes.end(), ONE.begin(), ONE.end());
        bytes.insert(bytes.end(), ZERO.begin(), ZERO.end());
        // attribute byte count = 0
        bytes.insert(bytes.end(), {0x00, 0x00});

        assert(bytes.size() == 84 + 50);  // 134 bytes exactos
        const std::string path = "hexmesh_test_handcrafted_binary.stl";
        writeBytes(path, bytes);

        TriangleSoup soup = readSTL(path);
        assert(soup.triangles.size() == 1);
        const auto& tri = soup.triangles[0];
        assert(tri[0].x == 0.0 && tri[0].y == 0.0 && tri[0].z == 0.0);
        assert(tri[1].x == 1.0 && tri[1].y == 0.0 && tri[1].z == 0.0);
        assert(tri[2].x == 0.0 && tri[2].y == 1.0 && tri[2].z == 0.0);
        std::remove(path.c_str());
        printf("OK: STL binario construido byte a byte se lee exactamente como se espera.\n");
    }

    // --- Caso 2: STL ASCII construido a mano (texto, no bytes) ---
    {
        const std::string path = "hexmesh_test_handcrafted_ascii.stl";
        std::ofstream out(path);
        out << "solid prueba\n"
            << "  facet normal 0 0 1\n"
            << "    outer loop\n"
            << "      vertex 0.0 0.0 0.0\n"
            << "      vertex 2.5 0.0 0.0\n"
            << "      vertex 0.0 2.5 0.0\n"
            << "    endloop\n"
            << "  endfacet\n"
            << "endsolid prueba\n";
        out.close();

        TriangleSoup soup = readSTL(path);
        assert(soup.triangles.size() == 1);
        assert(soup.triangles[0][1].x == 2.5);
        assert(soup.triangles[0][2].y == 2.5);
        std::remove(path.c_str());
        printf("OK: STL ASCII construido a mano se lee correctamente.\n");
    }

    // --- Caso 3: deteccion de formato -- un binario cuya cabecera
    // (los primeros bytes) dice literalmente "solid ..." no debe
    // confundirse con ASCII, porque el tamanio SI calza con la formula
    // binaria. Esto es exactamente la ambiguedad historica real del
    // formato, no un caso inventado. ---
    {
        std::vector<unsigned char> bytes;
        std::string header = "solid this_looks_like_ascii_but_is_binary";
        bytes.insert(bytes.end(), header.begin(), header.end());
        bytes.insert(bytes.end(), 80 - header.size(), 0x00);
        bytes.insert(bytes.end(), {0x00, 0x00, 0x00, 0x00});  // 0 triangulos
        assert(bytes.size() == 84);
        const std::string path = "hexmesh_test_ambiguous.stl";
        writeBytes(path, bytes);
        TriangleSoup soup = readSTL(path);
        assert(soup.triangles.empty());  // 0 triangulos declarados, valido por tamanio exacto
        std::remove(path.c_str());
        printf("OK: un binario que empieza con la palabra 'solid' se detecta correctamente como binario.\n");
    }

    // --- Caso 4: archivo truncado/corrupto debe lanzar, no devolver
    // una malla vacia en silencio (ni el intento de binario -- el
    // tamanio no calza -- ni el de ASCII -- no hay texto real --
    // encuentran nada). ---
    {
        std::vector<unsigned char> bytes(84 + 50 + 10, 0x00);  // dice 2 triangulos pero el archivo no trae esos datos
        bytes[80] = 0x02;  // contador (LE) = 2, pero el tamanio no calza con 2 triangulos completos
        const std::string path = "hexmesh_test_truncated.stl";
        writeBytes(path, bytes);
        bool threw = false;
        try {
            readSTL(path);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        assert(threw);
        std::remove(path.c_str());
        printf("OK: un binario truncado/corrupto lanza std::runtime_error en vez de devolver datos a medias.\n");
    }

    // --- Caso 5: archivo inexistente ---
    {
        bool threw = false;
        try { readSTL("no_existe_este_archivo_hexmesh.stl"); }
        catch (const std::runtime_error&) { threw = true; }
        assert(threw);
        printf("OK: un archivo inexistente lanza std::runtime_error.\n");
    }

    // --- Caso 6: round-trip completo (escribir con nuestro writer,
    // leer con nuestro reader) para ambas variantes, sobre un
    // tetraedro conocido -- y verificar que es hermetico de punta a
    // punta (STL -> soldadura -> chequeo de manifold). ---
    {
        TriangleSoup soup;
        Vec3 v0{0,0,0}, v1{1,0,0}, v2{0,1,0}, v3{0,0,1};
        // 4 caras orientadas de forma consistente hacia afuera.
        soup.triangles = {{v0,v2,v1}, {v0,v1,v3}, {v1,v2,v3}, {v0,v3,v2}};

        for (bool binary : {true, false}) {
            const std::string path = binary ? "hexmesh_test_tetra_bin.stl" : "hexmesh_test_tetra_ascii.stl";
            if (binary) writeSTLBinary(soup, path);
            else writeSTLAscii(soup, path);

            TriangleSoup readBack = readSTL(path);
            assert(readBack.triangles.size() == 4);

            TriangleMesh welded = weldTriangleSoup(readBack);
            printf("tetraedro (%s): %zu triangulos leidos, %zu vertices tras soldar (esperado 4)\n",
                   binary ? "binario" : "ascii", readBack.triangles.size(), welded.points.size());
            assert(welded.points.size() == 4);  // 12 vertices crudos -> 4 soldados
            assert(isWatertight(welded));
            assert(hasConsistentOrientation(welded));

            std::remove(path.c_str());
        }
        printf("OK: round-trip completo (escritura, lectura, soldadura, hermeticidad) en ambos formatos.\n");
    }

    // --- Caso 7: una malla NO hermetica debe detectarse como tal ---
    // (quitamos una cara del tetraedro -- debe quedar un hueco: 3
    // aristas con count=1 en vez de 2).
    {
        TriangleSoup soup;
        Vec3 v0{0,0,0}, v1{1,0,0}, v2{0,1,0}, v3{0,0,1};
        soup.triangles = {{v0,v1,v2}, {v0,v1,v3}, {v0,v2,v3}};  // falta {v1,v2,v3}
        TriangleMesh incomplete = weldTriangleSoup(soup);
        assert(!isWatertight(incomplete));
        auto bad = findNonManifoldEdges(incomplete);
        printf("tetraedro incompleto: %zu aristas problematicas (esperado 3, el borde del hueco)\n", bad.size());
        assert(bad.size() == 3);
        for (const auto& e : bad) {
            assert(e.count == 1);  // cada una es un borde de hueco, no una superposicion
        }
        printf("OK: una malla con una cara faltante se detecta correctamente como NO hermetica.\n");
    }

    // --- Caso 8: orientacion inconsistente (una cara con la normal
    // volteada) en una malla por lo demas cerrada. El conteo de aristas
    // sigue dando 2 por arista (isWatertight() = true), asi que hace
    // falta hasConsistentOrientation() para detectarlo. ---
    {
        Vec3 v0{0,0,0}, v1{1,0,0}, v2{0,1,0}, v3{0,0,1};
        TriangleSoup flippedSoup;
        flippedSoup.triangles = {{v0,v2,v1}, {v0,v1,v3}, {v2,v1,v3}, {v0,v3,v2}};  // 3ra cara volteada
        TriangleMesh flipped = weldTriangleSoup(flippedSoup);
        std::printf("tetraedro con 1 cara volteada: watertight=%d orientacion_consistente=%d\n",
                    static_cast<int>(isWatertight(flipped)),
                    static_cast<int>(hasConsistentOrientation(flipped)));
        assert(isWatertight(flipped));                 // 2 triangulos por arista
        assert(!hasConsistentOrientation(flipped));    // pero orientacion inconsistente

        TriangleSoup goodSoup;
        goodSoup.triangles = {{v0,v2,v1}, {v0,v1,v3}, {v1,v2,v3}, {v0,v3,v2}};
        assert(hasConsistentOrientation(weldTriangleSoup(goodSoup)));
        printf("OK: una cara volteada se detecta por orientacion aunque el conteo de aristas sea 2.\n");
    }

    printf("\nTodas las pruebas de I/O de STL pasaron.\n");
}
