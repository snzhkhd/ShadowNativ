#pragma once
#include <raylib.h>
#include <raymath.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace navigation {
constexpr float eyeHeight = 1600.f/2048.f;
constexpr float stepHeight = 0.18f;
constexpr Vector3 spawn{-6.f,-1472.f/2048.f,-2.f};

inline RayCollision nearest(const std::vector<Vector3>& mesh, Ray ray, float limit) {
    RayCollision best{};
    best.distance = limit;
    for (size_t i=0; i+2<mesh.size(); i+=3) {
        auto hit = GetRayCollisionTriangle(ray,mesh[i],mesh[i+1],mesh[i+2]);
        if (hit.hit && hit.distance < best.distance) best = hit;
    }
    return best;
}

// Experimental static geometry controller. Test the two axes separately
// to let the player slide alongside a wall.
inline Vector3 walk(const std::vector<Vector3>& mesh, const std::vector<Vector3>& visual, Vector3 eye, Vector3 delta) {
    int steps = std::max(1,int(std::ceil(Vector3Length(delta)/0.08f)));
    for (int i=0;i<steps;++i) {
        for (auto move : {Vector3{delta.x/steps,0,0},Vector3{0,0,delta.z/steps}}) {
            if (!move.x && !move.z) continue;
            const auto dir = Vector3Normalize(move);
            const float reach = Vector3Length(move)+0.12f;
            if (nearest(mesh,{eye,dir},reach).hit ||
                nearest(mesh,{{eye.x,eye.y-0.45f,eye.z},dir},reach).hit) continue;
            auto next = Vector3Add(eye,move);
            next.y += stepHeight-eyeHeight;
            auto floor = nearest(mesh,{next,{0,-1,0}},2*stepHeight);
            if (!floor.hit) floor = nearest(visual,{next,{0,-1,0}},2*stepHeight);
            if (!floor.hit || std::abs(floor.normal.y)<0.65f) continue;
            next.y = floor.point.y + 0.02f;
            if (nearest(mesh,{next,{0,1,0}},eyeHeight+0.07f).hit) continue;
            next.y = floor.point.y + eyeHeight;
            eye = next;
        }
    }
    return eye;
}
}
