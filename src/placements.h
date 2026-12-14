#pragma once
#include "area.h"
#include <cstdint>

struct CreaturePlacement {
    Vector3 position;
    float yaw;  // Radians around the renderer's Y axis.
    int slot;   // CHR model block number, five blocks per kind.
    int id;     // Original actor index, including any gaps.
    std::filesystem::path model;
    int chance;
    int tile;
    int kind;
    int zone;
    int rawYaw;
    Vector3 cellOrigin;
};

inline std::vector<CreaturePlacement> readCreatures(int area) {
    if (area<0 || area>=48) throw std::out_of_range("Unknown creature area");
    std::ifstream layout(areaBlock(area,1),std::ios::binary);
    std::ifstream objects(areaBlock(area,3),std::ios::binary);
    std::array<unsigned char,512*12> tiles{};
    if (!layout.read(reinterpret_cast<char*>(tiles.data()),tiles.size()))
        throw std::runtime_error("Truncated creature tile table");
    auto readBytes=[&](auto& data) {
        if (!objects.read(reinterpret_cast<char*>(data.data()),data.size()))
            throw std::runtime_error("Truncated FDAT actor block");
    };
    auto word=[](const auto& data,int index) {
        return data[index]+256*data[index+1];
    };

    // Slot 3 consists of length-prefixed sections. The actor table follows
    // the first 0x2c00-byte section. The game scans 64 runtime actor slots.
    std::array<unsigned char,4> length{};
    readBytes(length);
    const auto first=word(length,0)+65536u*word(length,2);
    objects.seekg(first,std::ios::cur);
    readBytes(length);
    if (word(length,0)+65536u*word(length,2)<64*24)
        throw std::runtime_error("Short FDAT actor section");

    const auto folder=std::filesystem::path("assets/models/ST") /
        ("CHR"+std::to_string(area/10)) / ("M"+std::to_string(area+100).substr(1));
    std::vector<CreaturePlacement> result;
    for (int id=0;id<64;++id) {
        std::array<unsigned char,24> row{};
        readBytes(row);
        if (row[0]==255) continue;
        const int tile=word(row,2);
        if (row[0]>100 || tile>=512 || tiles[tile*12+8]==255)
            throw std::runtime_error("Invalid creature placement in area "+std::to_string(area));
        const auto* cell=tiles.data()+tile*12;
        auto coord=[&](int axis) {
            // The actor offset is relative to the coarse cell and includes
            // the local height. Applying the mesh's fine Y again doubles it.
            int delta=static_cast<int16_t>(word(row,18+axis*2));
            return 2.f*(cell[8+axis]-64) + delta/2048.f;
        };
        const int slot=5*row[1];
        const int yaw=word(row,16);
        auto model=folder/(std::to_string(10000+slot).substr(1)+".bin");
        result.push_back({{coord(0),-coord(1),coord(2)},-(yaw&4095)*(2.f*PI/4096.f),
                          slot,id,model,row[0],tile,row[1],cell[7],yaw,
                          {2.f*(cell[8]-64),2.f*(64-cell[9]),2.f*(cell[10]-64)}});
    }
    return result;
}
