// stl_io.hpp
//
// Lectura y escritura de archivos STL -- el formato de entrada que
// necesitamos para alimentar el pipeline con geometria real (no solo
// nuestras formas parametricas), primer paso de la "ruta ambiciosa"
// hacia un mallador de grilla/octree general (ver docs/phase3_report.md).
//
// STL viene en dos variantes, y un archivo .stl puede ser cualquiera
// de las dos sin aviso en la extension:
//   - ASCII: texto plano ("solid ... facet normal ... vertex ... endfacet ... endsolid")
//   - Binario: 80 bytes de cabecera (libre) + uint32 con el numero de
//     triangulos + 50 bytes por triangulo (normal + 3 vertices, cada
//     uno 3 floats de 32 bits) + 2 bytes de atributo (normalmente 0).
//
// Un triangulo STL trae sus 3 vertices propios, SIN compartir indices
// con el triangulo vecino (eso se resuelve despues, soldando con
// PointWelder -- ver surface_mesh.hpp). Esta capa SOLO lee/escribe el
// archivo, no welda nada.
//
// Dependencias: SOLO libreria estandar (<fstream>, <vector>, <array>,
// <string>, <cstdint>, <cstring>, <stdexcept>, <limits>).

#pragma once
#include "meshqual/mesh_quality.hpp"
#include <fstream>
#include <vector>
#include <array>
#include <string>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <limits>

namespace meshqual {

struct TriangleSoup {
    // Cada triangulo con sus 3 vertices propios -- deliberadamente SIN
    // soldar (ver surface_mesh.hpp::weldTriangleSoup para eso).
    std::vector<std::array<Vec3, 3>> triangles;
};

namespace detail {

// Lee un entero/float de 32 bits en LITTLE-ENDIAN desde 4 bytes
// crudos, sin asumir el endianness de la maquina donde corre esto --
// STL binario especifica little-endian explicitamente en su formato,
// y no todo hardware lo es. memcpy (no reinterpret_cast de puntero) es
// la forma correcta en C++ de reinterpretar bits como float sin caer
// en undefined behavior por strict aliasing.
inline std::uint32_t readLE32(const unsigned char* bytes) {
    return static_cast<std::uint32_t>(bytes[0])
         | (static_cast<std::uint32_t>(bytes[1]) << 8)
         | (static_cast<std::uint32_t>(bytes[2]) << 16)
         | (static_cast<std::uint32_t>(bytes[3]) << 24);
}

inline float readLEFloat(const unsigned char* bytes) {
    std::uint32_t bits = readLE32(bytes);
    float f;
    std::memcpy(&f, &bits, sizeof(float));
    return f;
}

inline void writeLE32(std::uint32_t value, unsigned char* out) {
    out[0] = static_cast<unsigned char>(value & 0xFF);
    out[1] = static_cast<unsigned char>((value >> 8) & 0xFF);
    out[2] = static_cast<unsigned char>((value >> 16) & 0xFF);
    out[3] = static_cast<unsigned char>((value >> 24) & 0xFF);
}

inline void writeLEFloat(float value, unsigned char* out) {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(float));
    writeLE32(bits, out);
}

inline TriangleSoup readBinarySTL(std::ifstream& in, std::uint32_t triCount) {
    TriangleSoup soup;
    soup.triangles.reserve(triCount);
    unsigned char buf[50];
    for (std::uint32_t t = 0; t < triCount; ++t) {
        in.read(reinterpret_cast<char*>(buf), 50);
        if (!in) {
            throw std::runtime_error(
                "readSTL: fin de archivo inesperado leyendo el triangulo binario "
                + std::to_string(t) + " de " + std::to_string(triCount));
        }
        // buf[0..11]  = normal (la ignoramos, se puede recalcular)
        // buf[12..23] = vertice 0
        // buf[24..35] = vertice 1
        // buf[36..47] = vertice 2
        // buf[48..49] = attribute byte count (se ignora)
        std::array<Vec3, 3> tri{};
        for (int v = 0; v < 3; ++v) {
            const unsigned char* vb = buf + 12 + v * 12;
            tri[static_cast<std::size_t>(v)] = {
                static_cast<double>(readLEFloat(vb)),
                static_cast<double>(readLEFloat(vb + 4)),
                static_cast<double>(readLEFloat(vb + 8))
            };
        }
        soup.triangles.push_back(tri);
    }
    return soup;
}

inline TriangleSoup readAsciiSTL(std::ifstream& in) {
    TriangleSoup soup;
    std::string token;
    std::array<Vec3, 3> currentTri{};
    int vertCount = 0;
    while (in >> token) {
        if (token == "vertex") {
            double x = 0, y = 0, z = 0;
            in >> x >> y >> z;
            if (!in) {
                throw std::runtime_error("readSTL: coordenadas invalidas en un 'vertex' del STL ASCII");
            }
            if (vertCount >= 3) {
                throw std::runtime_error(
                    "readSTL: mas de 3 'vertex' dentro de un mismo facet (archivo ASCII mal formado)");
            }
            currentTri[static_cast<std::size_t>(vertCount)] = {x, y, z};
            ++vertCount;
            if (vertCount == 3) {
                soup.triangles.push_back(currentTri);
                vertCount = 0;
            }
        }
        // "solid", "facet", "normal", los 3 numeros de la normal,
        // "outer", "loop", "endloop", "endfacet", "endsolid" y el
        // nombre que las acompañe se ignoran deliberadamente: lo unico
        // que de verdad importa para la geometria son los "vertex".
    }
    if (vertCount != 0) {
        throw std::runtime_error(
            "readSTL: el archivo ASCII termino a la mitad de un facet (vertices incompletos)");
    }
    return soup;
}

}  // namespace detail

// Lee un archivo STL, detectando automaticamente si es ASCII o
// binario -- NO se puede confiar en que empiece con la palabra "solid"
// para decidir (un STL binario valido puede tener "solid" dentro de
// sus 80 bytes de cabecera libre, por convencion historica de algunos
// generadores). La deteccion robusta, la misma que usan los lectores
// STL reales: calcular el tamanio que DEBERIA tener el archivo si
// fuera binario (80 + 4 + N*50 bytes, segun el contador leido en el
// byte 80) y comparar contra el tamanio real -- si coincide EXACTO, es
// binario; si no, se intenta como ASCII.
inline TriangleSoup readSTL(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("readSTL: no se pudo abrir el archivo: " + path);
    }

    in.seekg(0, std::ios::end);
    std::streamoff fileSize = in.tellg();
    in.seekg(0, std::ios::beg);

    if (fileSize >= 84) {
        unsigned char header[84];
        in.read(reinterpret_cast<char*>(header), 84);
        if (in) {
            std::uint32_t triCount = detail::readLE32(header + 80);
            std::streamoff expectedBinarySize =
                84 + static_cast<std::streamoff>(triCount) * 50;
            if (expectedBinarySize == fileSize) {
                return detail::readBinarySTL(in, triCount);
            }
            // Un intento razonable (pero incorrecto, probado y
            // descartado) habria sido: "si expectedBinarySize >
            // fileSize, es un binario truncado, fallar aqui". Eso
            // rompe con archivos ASCII reales -- interpretar texto
            // ASCII como si fueran los 4 bytes de un contador binario
            // casi siempre da un numero enorme (son bytes de texto,
            // no una cuenta real), haciendo que CUALQUIER ASCII
            // valido pareciera "binario truncado". La senal confiable
            // de corrupcion esta mas abajo: si ni el intento de
            // binario ni el de ASCII dan triangulos, ahi si se falla.
        }
    }

    // No calzo como binario -- tratar como ASCII.
    in.clear();
    in.seekg(0, std::ios::beg);
    TriangleSoup soup = detail::readAsciiSTL(in);
    if (soup.triangles.empty()) {
        throw std::runtime_error(
            "readSTL: no se encontro ningun triangulo valido (ni binario ni ASCII) en: " + path);
    }
    return soup;
}

// Escribe en formato binario (mas compacto, el mas usado en la
// practica). Lanza std::runtime_error si no se puede escribir.
inline void writeSTLBinary(const TriangleSoup& soup, const std::string& path,
                            const std::string& header = "hexmesh-toolkit STL export") {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        throw std::runtime_error("writeSTLBinary: no se pudo abrir para escritura: " + path);
    }
    if (soup.triangles.size() > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
        throw std::runtime_error(
            "writeSTLBinary: demasiados triangulos para el contador de 32 bits del formato STL");
    }

    unsigned char headerBuf[80] = {0};
    std::size_t headerLen = std::min(header.size(), static_cast<std::size_t>(80));
    std::memcpy(headerBuf, header.data(), headerLen);
    out.write(reinterpret_cast<const char*>(headerBuf), 80);

    unsigned char countBuf[4];
    detail::writeLE32(static_cast<std::uint32_t>(soup.triangles.size()), countBuf);
    out.write(reinterpret_cast<const char*>(countBuf), 4);

    for (const auto& tri : soup.triangles) {
        // Normal geometrica real (no {0,0,0}): algunos lectores STL la
        // usan en vez de recalcularla, asi que vale la pena escribirla
        // bien en vez de dejarla en cero.
        Vec3 e1 = tri[1] - tri[0];
        Vec3 e2 = tri[2] - tri[0];
        Vec3 n = e1.cross(e2);
        double nlen = n.norm();
        if (nlen > std::numeric_limits<double>::epsilon()) {
            n = n * (1.0 / nlen);
        }

        unsigned char buf[50] = {0};
        detail::writeLEFloat(static_cast<float>(n.x), buf);
        detail::writeLEFloat(static_cast<float>(n.y), buf + 4);
        detail::writeLEFloat(static_cast<float>(n.z), buf + 8);
        for (int v = 0; v < 3; ++v) {
            unsigned char* vb = buf + 12 + v * 12;
            detail::writeLEFloat(static_cast<float>(tri[static_cast<std::size_t>(v)].x), vb);
            detail::writeLEFloat(static_cast<float>(tri[static_cast<std::size_t>(v)].y), vb + 4);
            detail::writeLEFloat(static_cast<float>(tri[static_cast<std::size_t>(v)].z), vb + 8);
        }
        // buf[48..49] (attribute byte count) ya quedo en 0 por la
        // inicializacion del arreglo.
        out.write(reinterpret_cast<const char*>(buf), 50);
    }

    if (!out.good()) {
        throw std::runtime_error("writeSTLBinary: error al escribir en: " + path);
    }
}

// Escribe en formato ASCII (mas facil de inspeccionar a mano / diff).
inline void writeSTLAscii(const TriangleSoup& soup, const std::string& path,
                           const std::string& name = "hexmesh_toolkit") {
    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("writeSTLAscii: no se pudo abrir para escritura: " + path);
    }
    out << "solid " << name << "\n";
    for (const auto& tri : soup.triangles) {
        Vec3 e1 = tri[1] - tri[0];
        Vec3 e2 = tri[2] - tri[0];
        Vec3 n = e1.cross(e2);
        double nlen = n.norm();
        if (nlen > std::numeric_limits<double>::epsilon()) {
            n = n * (1.0 / nlen);
        }
        out << "  facet normal " << n.x << " " << n.y << " " << n.z << "\n";
        out << "    outer loop\n";
        for (const auto& v : tri) {
            out << "      vertex " << v.x << " " << v.y << " " << v.z << "\n";
        }
        out << "    endloop\n";
        out << "  endfacet\n";
    }
    out << "endsolid " << name << "\n";
    if (!out.good()) {
        throw std::runtime_error("writeSTLAscii: error al escribir en: " + path);
    }
}

}  // namespace meshqual
