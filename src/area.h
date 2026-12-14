#pragma once
#include "geometry.h"
#include <fstream>
#include <array>
#include <stdexcept>
#include <string>

inline std::filesystem::path areaBlock(int area, int slot) {
    auto number = std::to_string(10000+10*area+slot).substr(1);
    auto key = std::filesystem::path("blocks/ST/COM/FDAT")/(number+".bin");
    auto mod = "assets/override"/key;
    return std::filesystem::is_regular_file(mod) ? mod : "assets"/key;
}

inline std::vector<Vector3> readArea(int area, int slot = 4, std::vector<TileVertex>* corners = nullptr,
                                     std::vector<unsigned char>* zones = nullptr) {
    if (corners) corners->clear();
    if (zones) zones->clear();
    auto tiles = loadTexturedTiles(areaBlock(area,slot));
    if (tiles.size()!=256) throw std::runtime_error("Invalid tile set for area "+std::to_string(area));
    std::ifstream layout(areaBlock(area,1),std::ios::binary);
    std::vector<Vector3> vertices;
    // The first 512 records in FDAT slot 1 describe static tile instances.
    // 4096 game units per placement step, 2048 game units per render unit.
    for (int i=0;i<512;++i) {
        std::array<unsigned char,12> record{};
        if (!layout.read(reinterpret_cast<char*>(record.data()),record.size()))
            throw std::runtime_error("Truncated placement table");
        if (record[8]==255) continue;
        if (record[3]>3) throw std::runtime_error("Invalid tile rotation");
        const auto& tile = tiles[record[0]];
        if (zones) zones->insert(zones->end(),tile.size()/3,record[7]);
        if (vertices.size()+tile.size()>10000000) throw std::runtime_error("Level too large");
        const Vector3 origin{2.f*(record[8]-64),2.f*(64-record[9])-(record[11]-128)/16.f,
                             2.f*(record[10]-64)};
        for (auto corner : tile) {
            if (corners) corners->push_back(corner);
            auto v = corner.position;
            for (int j=0;j<record[3];++j) v = {-v.z,v.y,v.x};
            vertices.push_back({origin.x+v.x,origin.y+v.y,origin.z+v.z});
        }
    }
    if (vertices.empty()) throw std::runtime_error("Empty area");
    return vertices;
}
