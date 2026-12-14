#pragma once
#include "area.h"
#include "navigation.h"

namespace travel {
struct Exit {
    Vector3 door,landing;
    int area;
};

inline std::vector<Exit> records(int area) {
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
    std::vector<Exit> result;
    for (int i=0;i<350;++i) {
        std::array<unsigned char,24> r{};
        if (!file.read(reinterpret_cast<char*>(r.data()),24))
            throw std::runtime_error("Truncated FDAT events");
        if (r[4]!=0xfc || r[5] || r[21]==area || r[21]>=48) continue;
        Vector3 door{2.f*(r[0]-64),2.f*(64-r[1]),2.f*(r[2]-64)};
        Vector3 landing{2.f*int8_t(r[16]),-2.f*int8_t(r[17])-int8_t(r[23])/16.f,2.f*int8_t(r[18])};
        result.push_back({door,landing,r[21]});
    }
    return result;
}

struct Passage {
    Vector3 door,eye,approach;
    float heading;
    int area;
};

inline bool adjacent(Vector3 a,Vector3 b) {
    return std::abs(a.x-b.x)+std::abs(a.z-b.z)==2 && std::abs(a.y-b.y)<2;
}

// Require matching events on both sides. A pair of areas can have several doors.
inline std::vector<Passage> passages(int area) {
    std::vector<Passage> result;
    for (auto e:records(area)) {
        if (!std::filesystem::exists(areaBlock(e.area,3))) continue;
        for (auto other:records(e.area)) {
            if (other.area!=area || !adjacent(e.landing,other.door) || !adjacent(other.landing,e.door)) continue;
            auto mesh=readArea(e.area,5);
            navigation::Grid grid(mesh);
            auto probe=e.landing;
            probe.y+=navigation::eyeHeight;
            auto eye=navigation::land(grid,probe);
            if (!eye || std::abs(eye->y-probe.y)>0.3f) break;
            auto direction=Vector3Subtract(e.landing,other.door);
            auto approach=Vector3Subtract(e.door,other.landing);
            approach.y=0;
            auto threshold=e.door;
            threshold.y=other.landing.y;
            result.push_back({threshold,*eye,Vector3Normalize(approach),
                              std::atan2(direction.x,-direction.z),e.area});
            break;
        }
    }
    return result;
}

// Limit interaction to the corridor side of the door. Keep a little
// clearance so holding forward cannot carry the camera through the model.
inline bool blocks(const std::vector<Passage>& doors,Vector3 from,Vector3 to) {
    for (auto& door:doors) {
        auto delta=Vector3Subtract(door.door,to);
        if (std::abs(delta.y)>0.8f) continue;
        float depth=Vector3DotProduct(door.approach,delta);
        float side=door.approach.x*delta.z-door.approach.z*delta.x;
        if (depth>=0 && depth<0.45f && std::abs(side)<0.6f &&
            Vector3DotProduct(door.approach,Vector3Subtract(to,from))>0) return true;
    }
    return false;
}

inline const Passage* nearby(const std::vector<Passage>& doors,Vector3 eye,Vector3 target) {
    auto front=Vector3Normalize(Vector3Subtract(target,eye));
    for (auto& door:doors) {
        auto delta=Vector3Subtract(door.door,eye);
        if (std::abs(delta.y+navigation::eyeHeight)>0.8f ||
            Vector3DotProduct(door.approach,delta)<=0 ||
            std::abs(door.approach.x*delta.z-door.approach.z*delta.x)>0.6f) continue;
        delta.y=0;
        if (Vector3Length(delta)<=1.6f && Vector3DotProduct(front,Vector3Normalize(delta))>0.65f)
            return &door;
    }
    return nullptr;
}
}
