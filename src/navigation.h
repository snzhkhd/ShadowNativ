#pragma once
#include <raylib.h>
#include <raymath.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <vector>

namespace navigation {
constexpr float eyeHeight = 1600.f/2048.f;
// The entrance staircase has 512-unit risers. Leave a small ray margin.
constexpr float stepHeight = 514.f/2048.f;
constexpr Vector3 spawn{-5.5f,-1472.f/2048.f,-2.f};

// Two render units per map cell. Each triangle is indexed in every cell
// touched by its XZ bounds. The source vector must outlive the index.
class Grid {
    const std::vector<Vector3>& mesh;
    std::map<std::pair<int,int>,std::vector<size_t>> cells;

    static int cell(float value) { return int(std::floor(value*0.5f)); }

    template<class Visit>
    static void visit(Vector3 a, Vector3 b, Visit fn) {
        for (int x=cell(std::min(a.x,b.x));x<=cell(std::max(a.x,b.x));++x)
            for (int z=cell(std::min(a.z,b.z));z<=cell(std::max(a.z,b.z));++z)
                fn(std::pair{x,z});
    }

public:
    explicit Grid(const std::vector<Vector3>& source) : mesh(source) {
        for (size_t i=0;i+2<mesh.size();i+=3) {
            auto low = Vector3Min(mesh[i],Vector3Min(mesh[i+1],mesh[i+2]));
            auto high = Vector3Max(mesh[i],Vector3Max(mesh[i+1],mesh[i+2]));
            visit(low,high,[&](auto key){ cells[key].push_back(i); });
        }
    }
    Grid(std::vector<Vector3>&&) = delete;

    bool occludes(Vector3 from,Vector3 to) const {
        auto delta=Vector3Subtract(to,from);
        auto length=Vector3Length(delta);
        constexpr float margin=0.005f;
        if (length<=2*margin) return false;
        auto dir=Vector3Scale(delta,1.f/length);
        auto origin=Vector3Add(from,Vector3Scale(dir,margin));
        return nearest({origin,dir},length-2*margin).hit;
    }

    RayCollision nearest(Ray ray, float limit, size_t* triangle=nullptr) const {
        RayCollision best{};
        best.distance = limit;
        auto end = Vector3Add(ray.position,Vector3Scale(ray.direction,limit));
        visit(ray.position,end,[&](auto key){
            auto found = cells.find(key);
            if (found==cells.end()) return;
            for (size_t i:found->second) {
                auto hit = GetRayCollisionTriangle(ray,mesh[i],mesh[i+1],mesh[i+2]);
                if (hit.hit && hit.distance<best.distance) {
                    best=hit;
                    if (triangle) *triangle=i/3;
                }
            }
        });
        return best;
    }
};

inline std::optional<Vector3> land(const Grid& mesh,Vector3 eye) {
    auto hit = mesh.nearest({eye,{0,-1,0}},512.f);
    if (!hit.hit || std::abs(hit.normal.y)<0.65f) return {};
    auto point = hit.point;
    point.y += 0.02f;
    if (mesh.nearest({point,{0,1,0}},eyeHeight+0.07f).hit) return {};
    point.y = hit.point.y+eyeHeight;
    return point;
}

// Compare feet in world coordinates. Allow escape from overlapping spawns.
struct Body {
    Vector3 feet;
    float radius,height;

    bool blocks(Vector3 from,Vector3 to,float moverRadius=0x300/2048.f,float moverHeight=eyeHeight) const {
        if (radius<=0 || height<=0 || to.y>=feet.y+height || to.y+moverHeight<=feet.y) return false;
        auto squared=[&](Vector3 point) {
            float x=point.x-feet.x, z=point.z-feet.z;
            return x*x+z*z;
        };
        float limit=moverRadius+radius;
        return squared(to)<limit*limit && squared(to)<squared(from);
    }
};
struct Obstacles {
    std::vector<Body> bodies;
    bool occludes(Vector3 from,Vector3 to) const {
        auto d=Vector3Subtract(to,from);
        float squared=d.x*d.x+d.z*d.z;
        if (squared<1e-8f) return false;
        for (auto& body:bodies) {
            auto offset=Vector3Subtract(body.feet,from);
            float t=(offset.x*d.x+offset.z*d.z)/squared;
            if (t<=0 || t>=1) continue;
            float y=t*d.y-offset.y;
            float x=t*d.x-offset.x,z=t*d.z-offset.z;
            if (y>0 && y<body.height && x*x+z*z<body.radius*body.radius) return true;
        }
        return false;
    }
    bool blocks(Vector3 from,Vector3 to,float radius=0x300/2048.f,float height=eyeHeight) const {
        for (const auto& body:bodies)
            if (body.blocks(from,to,radius,height)) return true;
        return false;
    }
};
struct NoBodies {
    bool operator()(Vector3,Vector3) const { return false; }
};

struct ShaftDrop {
    bool falling=false;
    float landing=0,speed=0;

    bool begin(const Grid& mesh,Vector3 eye) {
        auto floor=mesh.nearest({eye,{0,-1,0}},6.f);
        if (!floor.hit || std::abs(floor.normal.y)<.65f || floor.distance<eyeHeight+2) return false;
        auto bottom=Vector3Add(floor.point,{0,.02f,0});
        if (mesh.nearest({bottom,{0,1,0}},eyeHeight+.07f).hit) return false;
        landing=floor.point.y+eyeHeight;
        speed=0;
        falling=true;
        return true;
    }

    float step(float y) {
        if (!falling) return y;
        speed+=9.81f/30;
        y=std::max(landing,y-speed/30);
        falling=y>landing;
        return y;
    }
};

// Experimental static geometry controller. Test the two axes separately
// to let the player slide alongside a wall.
template<class Blocked=NoBodies>
inline Vector3 walk(const Grid& mesh, const Grid& visual, Vector3 eye, Vector3 delta, Blocked blocked={},
                    float stepLimit=stepHeight,ShaftDrop* shaft=nullptr) {
    if (shaft && (shaft->falling || shaft->begin(mesh,eye))) return eye;
    int steps = std::max(1,int(std::ceil(Vector3Length(delta)/0.08f)));
    for (int i=0;i<steps;++i) {
        for (auto move : {Vector3{delta.x/steps,0,0},Vector3{0,0,delta.z/steps}}) {
            if (!move.x && !move.z) continue;
            const auto dir = Vector3Normalize(move);
            const float reach = Vector3Length(move)+0.12f;
            if (mesh.nearest({eye,dir},reach).hit ||
                mesh.nearest({{eye.x,eye.y-0.45f,eye.z},dir},reach).hit) continue;
            auto next = Vector3Add(eye,move);
            next.y += stepLimit-eyeHeight;
            auto floor = mesh.nearest({next,{0,-1,0}},2*stepLimit);
            if (!floor.hit && shaft) {
                auto candidate=Vector3Add(eye,move);
                Vector3 down{0,eyeHeight,0};
                if (!blocked(Vector3Subtract(eye,down),Vector3Subtract(candidate,down)) &&
                    shaft->begin(mesh,candidate)) return candidate;
            }
            if (!floor.hit) floor = visual.nearest({next,{0,-1,0}},2*stepLimit);
            if (!floor.hit || std::abs(floor.normal.y)<0.65f) continue;
            next.y = floor.point.y + 0.02f;
            if (mesh.nearest({next,{0,1,0}},eyeHeight+0.07f).hit) continue;
            next.y = floor.point.y + eyeHeight;
            if (blocked(Vector3Subtract(eye,{0,eyeHeight,0}),floor.point)) continue;
            eye = next;
        }
    }
    return eye;
}
}
