#pragma once

#include <raylib.h>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace behavior {

// Area 4 overlay 801ED4A0, 801ED500, 801ED8D0 and 801ED7B4.
// The event and actor addresses resolve to slots 19 and 32 respectively.
struct GraveRise {
    static constexpr int area=4, record=19, slot=32, action=2;
    enum class State { Waiting, Rising, Released };
    State state=State::Waiting;
    int depth=0;

    void advance(int phase) {
        if (state==State::Waiting && phase>0xa00) {
            depth=0xc00;
            state=State::Rising;
        }
        if (state==State::Rising) {
            if (depth>0) depth-=0x180;
            else state=State::Released;
        }
    }
};

struct Perception {
    int bearing, angleError, horizontal;
    std::uint32_t distanceSquared;
    bool think, update;
};

// Reconstruct the fixed-point SquareRoot0 approximation at 800746C4.
// The original normalizes the radicand into [64,255] before lookup.
inline int horizontalDistance(std::uint32_t squared) {
    if (!squared) return 0;
    int evenZeros = std::countl_zero(squared) & ~1;
    unsigned index = evenZeros >= 24 ? squared << (evenZeros-24) : squared >> (24-evenZeros);
    auto root = unsigned(std::sqrt(index)*512.0);
    return int((root << ((31-evenZeros)/2)) >> 12);
}

// 80076EA4 ratan2(dz,dx). The 3/8-bin bias reproduces all 1025
// halfwords of the angle table in the local ST.EXE without embedding it.
inline int relativeAngle(int dz, int dx) {
    int x=std::abs(dx), z=std::abs(dz);
    if (!x && !z) return 0;
    int ratio = z<x ? z*1024/x : x*1024/z;
    int angle = int(std::round(std::atan((ratio+0.375)/1024.0)*2048.0/std::numbers::pi));
    if (z>=x) angle=1024-angle;
    if (dx<0) angle=2048-angle;
    return dz<0 ? -angle : angle;
}

// sub_8004E324, actor fields 0x3c, 0x40, 0x56 and 0x58.
// Position units follow the native renderer. Angles use 4096 per turn.
// activeOrdinal counts preceding actors in state 1, not placement slots.
inline Perception evaluate(Vector3 actor, Vector3 player, int yaw,
                           unsigned tick, unsigned activeOrdinal, int state=1) {
    auto delta=[](float a,float b) { return int(std::round((a-b)*2048.f)); };
    int x=delta(actor.x,player.x), y=delta(actor.y,player.y), z=delta(actor.z,player.z);
    int bearing=(relativeAngle(z,x)-1024)&4095;
    int error=(yaw-bearing)&4095;
    if (error>2048) error=4096-error;
    int distance=0x8000;
    std::uint32_t squared=0x40000000;
    if (std::abs(x)<=32768 && std::abs(y)<=32768 && std::abs(z)<=32768) {
        auto flat=std::uint32_t(x*x)+std::uint32_t(z*z);
        distance=horizontalDistance(flat);
        squared=flat+std::uint32_t(y*y);
    }
    // Script callbacks +0x40 and +0x44 have independent cadences.
    return {bearing,error,distance,squared,state==1 && ((tick^activeOrdinal)&3)==0,
            state==1 || state==5};
}

// sub_8004B2DC. 0xff marks an unused entry in the enclosing loop.
// A failed roll changes the actor zone, so callers should not reroll per tick.
inline bool passesChance(int chance, unsigned random15) {
    return chance>0 && chance<255 && random15/327u<=unsigned(chance);
}

// 8004B3F8 skips admission within 0x1000 for slots 0..55 only.
inline bool canSpawn(int slot,int horizontal) {
    return slot>=56 || horizontal>=0x1000;
}

// State 1 retention, distinct from admission checks for dormant actors.
inline bool allowed(int actorZone, int playerZone, int horizontal) {
    return playerZone==255 || actorZone==playerZone ||
           (actorZone==255 && horizontal<0x7000);
}

// sub_8004E324 retains the last zone on transition tiles (0xff).
// sub_8004B2DC waits for four matching previous ticks before admission.
struct ZoneHistory {
    int current=255;
    unsigned age=0;
    void observe(int zone) {
        if (zone!=255 && zone!=current) { current=zone; age=0; }
        else if (age<4) ++age;
    }
    bool active(int zone,int horizontal,bool previous) const {
        if (previous) return allowed(zone,current,horizontal);
        if (zone==255 && horizontal<0x7000) return true;
        return current!=255 && zone==current && age>=4;
    }
};

} // namespace behavior
