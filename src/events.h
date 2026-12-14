#pragma once
#include "area.h"

using EventRecord=std::array<unsigned char,24>;
inline std::vector<EventRecord> readEvents(int area) {
    std::ifstream file(areaBlock(area,3),std::ios::binary);
    std::array<unsigned char,4> size{};
    for (int section=0;section<3;++section) {
        if (!file.read(reinterpret_cast<char*>(size.data()),4) || size[2] || size[3])
            throw std::runtime_error("Invalid FDAT section length");
        file.seekg(size[0]+256*size[1],std::ios::cur);
    }
    if (!file.read(reinterpret_cast<char*>(size.data()),4) ||
        size!=std::array<unsigned char,4>{0xd0,0x20,0,0})
        throw std::runtime_error("Invalid FDAT event section");
    std::vector<EventRecord> events(350);
    for (auto& r:events)
        if (!file.read(reinterpret_cast<char*>(r.data()),r.size()))
            throw std::runtime_error("Truncated FDAT events");
    return events;
}
