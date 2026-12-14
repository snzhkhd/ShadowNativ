#include "geometry.h"

#include <cstdint>
#include <fstream>
#include <span>

namespace {
using Bytes = std::span<const std::uint8_t>;
using Meshes = std::vector<std::vector<TileVertex>>;

std::uint16_t word(Bytes bytes, size_t offset) {
    return bytes[offset] | (bytes[offset + 1] << 8);
}

std::uint32_t dword(Bytes bytes, size_t offset) {
    return word(bytes, offset) | (std::uint32_t(word(bytes, offset + 2)) << 16);
}

Vector3 position(Bytes bytes, size_t start) {
    auto component = [&](int offset) {
        return static_cast<std::int16_t>(word(bytes, start + offset)) / 2048.f;
    };
    return {component(0), -component(2), component(4)};
}

// Shadow Tower groups headerless polygons by texture, topology and shading.
// The last eight halfwords of a 40-byte object describe those groups.
// See KFModTool/datahandlers/model.cpp, Model::loadTMD.
bool decodeObject(Bytes data, Bytes object, size_t tableSize, std::vector<TileVertex>& output) {
    const size_t vertices = dword(object, 0);
    const size_t vertexCount = dword(object, 4);
    size_t packet = dword(object, 16);
    const size_t polyCount = dword(object, 20);
    size_t total = 0;
    for (size_t group = 0; group < 8; ++group)
        total += word(object, 24 + 2 * group);
    if (total != polyCount) return false;
    if (!polyCount) return true;
    if (vertices < tableSize || packet < tableSize || vertices > data.size() ||
        vertexCount > (data.size() - vertices) / 8) return false;

    // Flat packets precede smooth ones even though the count fields interleave them.
    for (int group : {0, 2, 1, 3, 4, 6, 5, 7}) {
        const auto count = word(object, 24 + group * 2);
        const bool textured = group < 4;
        const bool quad = (group & 2) != 0;
        const bool smooth = (group & 1) != 0;
        const int corners = quad ? 4 : 3;
        const int prefix = textured ? 4 * corners : 4;
        const int stride = prefix + (smooth ? 4 * corners : quad ? 12 : 8);
        if (packet > data.size() || size_t(count) > (data.size() - packet) / stride)
            return false;

        for (int i = 0; i < count; ++i, packet += stride) {
            TileVertex face[4]{};
            for (int j = 0; j < corners; ++j) {
                // Normal offsets precede each smooth corner or the entire flat face.
                size_t offset = word(data, packet + prefix + 2 + j * (smooth ? 4 : 2));
                if (offset % 8 || offset / 8 >= vertexCount) return false;
                face[j].vertexIndex = unsigned(offset/8);
                face[j].position = position(data, vertices + offset);
                if (!textured) {
                    face[j].color = {data[packet],data[packet+1],data[packet+2],255};
                } else {
                    face[j].textured = true;
                    face[j].clut = word(data, packet + 2);
                    face[j].page = word(data, packet + 6);
                    face[j].uv = {float(data[packet + 4*j]), float(data[packet + 4*j + 1])};
                }
            }
            output.insert(output.end(), {face[0], face[1], face[2]});
            if (quad) output.insert(output.end(), {face[2], face[1], face[3]});
        }
    }
    return true;
}

Meshes decode(Bytes data, size_t count) {
    const size_t tableSize = count * 40;
    if (!count || count > 512 || tableSize > data.size()) return {};
    Meshes meshes(count);
    size_t total = 0;
    for (size_t i = 0; i < count; ++i) {
        if (!decodeObject(data, data.subspan(40 * i, 40), tableSize, meshes[i])) return {};
        for (auto& vertex:meshes[i]) vertex.part=unsigned(i);
        total += meshes[i].size();
        if (total > 2000000) return {};
    }
    if (!total) return {};
    return meshes;
}
}

std::vector<std::vector<TileVertex>> loadTexturedTiles(const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    if (size < 12 || size > 64 * 1024 * 1024) return {};
    std::vector<std::uint8_t> bytes(static_cast<size_t>(size));
    if (!input.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size)) return {};

    // A block can start with an animation header followed by an embedded TMD.
    Bytes data(bytes);
    for (size_t start = 0; start + 12 <= data.size(); start += 4) {
        if (dword(data, start) != 0x41) continue;
        const auto flags = dword(data, start + 4);
        // FDAT entries 64 and 65 are standalone 256-object tables with flags 0x12.
        if (flags != 0 && !(flags == 0x12 && start == 0 && dword(data, 8) == 256)) continue;
        auto meshes = decode(data.subspan(start + 12), dword(data, start + 8));
        if (!meshes.empty()) return meshes;
    }
    return {};
}

std::vector<std::vector<Vector3>> loadTiles(const std::filesystem::path& file) {
    auto source = loadTexturedTiles(file);
    std::vector<std::vector<Vector3>> tiles(source.size());
    for (size_t i = 0; i < source.size(); ++i)
        for (const auto& vertex : source[i]) tiles[i].push_back(vertex.position);
    return tiles;
}

std::vector<Vector3> loadGeometry(const std::filesystem::path& file, std::vector<TileVertex>* corners) {
    if (corners) corners->clear();
    std::vector<Vector3> result;
    for (const auto& mesh : loadTexturedTiles(file))
        for (const auto& vertex : mesh) {
            result.push_back(vertex.position);
            if (corners) corners->push_back(vertex);
        }
    return result;
}


