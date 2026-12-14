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
    Vector3 sourceCell,returnDoor;
    float heading;
    int area;
};

// Temporary timing until the event interpreter supplies the original clock.
// Keep a copy across scene reloads because the passage list is rebuilt.
class Crossing {
    Passage route{};
    float elapsed=0;
    bool running=false,entered=false;
    static constexpr float opening=1.f, closing=1.1f;
public:
    bool active() const { return running; }
    bool arriving() const { return entered; }
    Vector3 cell() const { return entered ? route.returnDoor : route.sourceCell; }
    float phase() const {
        return 4096.f*std::clamp(entered ? (elapsed-opening)/closing : elapsed/opening,0.f,1.f);
    }
    float darkness() const {
        return running ? std::clamp(1.f-std::abs(elapsed-opening)/0.28f,0.f,1.f) : 0.f;
    }
    void start(const Passage& door) {
        if (running) return;
        route=door;
        elapsed=0;
        running=true;
        entered=false;
    }
    std::optional<Passage> advance(float seconds) {
        if (!running) return {};
        elapsed+=std::clamp(seconds,0.f,0.1f);
        if (!entered && elapsed>=opening) {
            entered=true;
            elapsed=opening;
            return route;
        }
        if (elapsed>=opening+closing) running=false;
        return {};
    }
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
                              e.door,other.door,std::atan2(direction.x,-direction.z),e.area});
            break;
        }
    }
    return result;
}

// The rear of the portal is exposed while the door swings open.
// Shade its untextured lining until the area lighting is reconstructed.
inline void shadeRecesses(const std::vector<Passage>& doors,const std::vector<Vector3>& mesh,
                          std::vector<TileVertex>& corners) {
    for (size_t i=0;i<mesh.size();i+=3) {
        if (corners.at(i).textured) continue;
        auto center=Vector3Scale(Vector3Add(mesh[i],Vector3Add(mesh[i+1],mesh[i+2])),1.f/3);
        for (auto& door:doors) {
            auto d=Vector3Subtract(center,door.door);
            float depth=Vector3DotProduct(door.approach,d);
            float side=door.approach.x*d.z-door.approach.z*d.x;
            if (depth<=0 || depth>1 || std::abs(side)>0.55f || d.y<-.05f || d.y>1.55f) continue;
            for (size_t j=i;j<i+3;++j) corners[j].color=ColorTint(corners[j].color,{32,36,42,255});
            break;
        }
    }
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
