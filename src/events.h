#pragma once
#include "area.h"

using EventRecord=std::array<unsigned char,24>;
inline std::vector<EventRecord> readEventTable(int area,int sectionIndex) {
    std::ifstream file(areaBlock(area,3),std::ios::binary);
    std::array<unsigned char,4> size{};
    for (int section=0;section<sectionIndex;++section) {
        if (!file.read(reinterpret_cast<char*>(size.data()),4) || size[2] || size[3])
            throw std::runtime_error("Invalid FDAT section length");
        file.seekg(size[0]+256*size[1],std::ios::cur);
    }
    if (!file.read(reinterpret_cast<char*>(size.data()),4) ||
        size[2] || size[3])
        throw std::runtime_error("Invalid FDAT event section");
    int bytes=size[0]+256*size[1];
    if (bytes%24 || (sectionIndex==3 && bytes!=350*24))
        throw std::runtime_error("Invalid FDAT record count");
    std::vector<EventRecord> events(bytes/24);
    for (auto& r:events)
        if (!file.read(reinterpret_cast<char*>(r.data()),r.size()))
            throw std::runtime_error("Truncated FDAT events");
    return events;
}

inline auto readEvents(int area) { return readEventTable(area,3); }

inline auto objectDefinitions(int area) {
    auto defs=readEventTable(area,2);
    // Four maps have a short auxiliary table instead of the full 300 definitions.
    if (defs.size()==32) defs=readEventTable(0,2);
    if (defs.size()!=300) throw std::runtime_error("Invalid scenery definitions");
    return defs;
}
