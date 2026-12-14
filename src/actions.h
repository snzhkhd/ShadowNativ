#pragma once
#include "area.h"
#include "behavior.h"
#include <random>

namespace behavior {

struct Action {
    int code, clip, weight;
    unsigned mask;
    int speed;
    std::array<int,6> params{};
};

struct Profile {
    int sight=0, preference=0, reach=0, type=65535;
    unsigned options=0;
    std::vector<Action> actions;
};

// FDAT section 1: sixteen 192-byte definitions followed by action packets.
// The 24 offsets at +0x60 are relative to the start of the packet pool.
inline std::array<Profile,16> readProfiles(int area) {
    std::ifstream input(areaBlock(area,3),std::ios::binary);
    std::array<unsigned char,0x2c00> data{};
    if (!input.seekg(4).read(reinterpret_cast<char*>(data.data()),data.size()))
        throw std::runtime_error("Truncated actor definitions");
    auto half=[&](size_t p) { return data.at(p)+256*data.at(p+1); };
    auto word=[&](size_t p) { return half(p)+65536u*half(p+2); };
    std::array<Profile,16> profiles{};
    for (size_t i=0;i<profiles.size();++i) {
        size_t p=192*i;
        auto& def=profiles[i];
        def.sight=data[p+1];
        def.preference=data[p+2];
        def.type=half(p+0x10);
        def.reach=half(p+0x14);
        def.options=word(p+0x1c);
        for (size_t j=0;j<24;++j) {
            unsigned offset=word(p+0x60+4*j);
            if (offset==0xffffffffu) break;
            if (offset>0x2000-16) throw std::runtime_error("Bad actor action pointer");
            size_t q=0xc00+offset;
            Action action{data[q],data[q+1],data[q+4],word(q+8),int16_t(half(q+12))};
            if (action.code<=1 || (action.code>=0x10 && action.code<=0x16)) {
                int count=action.code<=1 ? 1 : action.code>=0x13 && action.code<=0x15 ? 6 : 4;
                for (int n=0;n<count;++n) action.params[n]=int16_t(half(q+16+2*n));
            }
            def.actions.push_back(action);
        }
    }
    return profiles;
}

// Area 1 overlay 801EC740. Keep the 32-bit shift of the original MIPS
// instructions and the lower probability behind the actor.
inline bool detects(Perception p,int sight,bool aware,unsigned roll) {
    unsigned radius=unsigned(sight*sight)<<16;
    if (!radius || p.distanceSquared>radius) return false;
    if (aware) return true;
    unsigned threshold=4096-((p.distanceSquared<<12)/radius);
    if (p.angleError>=1024) threshold>>=1;
    return (roll>>3)<=threshold;
}

// Decision mask from 801EC958..801ECBA8. Special hit and scripted states
// are outside this routine. Each bit selects a set of weighted actions.
inline unsigned decide(const Profile& def,Perception p,bool aware,bool bold,unsigned roll) {
    if (!aware) return 1;
    bool near=p.distanceSquared<(unsigned(def.reach)*def.reach<<16);
    bool facing=p.angleError<512;
    unsigned flags=def.options;
    if (near && facing) {
        if (!(flags&16)) return (flags&8) ? 8 : 1;
        if (bold) return roll<0x6000 ? 16 : 1;
        return !(flags&8) || roll<0x1000 ? 16 : 8;
    }
    if (near) {
        if (!(flags&2)) return (flags&8) ? 8 : 1;
        if (!(flags&8)) return 2;
        return (roll<0x1000)==bold ? 8 : 2;
    }
    if (facing) {
        if (!bold) return (flags&8) ? 8 : 1;
        if (!(flags&32)) return (flags&4) ? 4 : 1;
        return (flags&4) && roll<=0x4000 ? 4 : 32;
    }
    if (!(flags&2)) return (flags&8) ? 8 : 1;
    return !(flags&8) || bold || roll<0x4000 ? 2 : 8;
}

// 801ECBCC scans eligible entries from the end, accepting zero as a hit.
inline int choose(const Profile& def,unsigned mask,unsigned roll) {
    unsigned sum=0;
    for (auto& action:def.actions) if (action.mask&mask) sum+=action.weight;
    int draw=int((roll*sum)>>15);
    for (int i=int(def.actions.size())-1;i>=0;--i) {
        auto& action=def.actions[i];
        if ((action.mask&mask) && (draw-=action.weight)<=0) return i;
    }
    return -1;
}

// Shortest turn and movement windows in the M01 overlay, 801EB814 and 801EBEC4.
inline int turn(int yaw,int target,int step) {
    int diff=(target-yaw)&4095;
    if (diff>2048) diff-=4096;
    step=std::max(0,step);
    return (yaw+std::clamp(diff,-step,step))&4095;
}

inline Vector3 motion(const Action& a,int phase,int target,int& yaw) {
    const auto& p=a.params;
    int speed=std::abs(a.speed), distance=0, offset=0;
    auto rotate=[&](int limit){yaw=turn(yaw,target,limit);};
    switch (a.code) {
    case 0: rotate(p[0]*speed>>12); break;
    case 1: if ((phase&2047)<1024) rotate(p[0]*speed>>10); break;
    case 0x10: case 0x11: case 0x12:
        if (((phase-p[3])&2047)<1024) {
            distance=p[0]*speed>>11;
            offset=p[2];
        } else rotate(p[1]*speed>>11);
        break;
    case 0x13: case 0x14: case 0x15:
        if (((phase-p[4])&4095)<p[5]) {
            rotate(p[1]*speed/p[5]);
            distance=p[0]*speed/p[5];
            offset=p[3];
        } else if (p[5]<4096) rotate(p[2]*speed/(4096-p[5]));
        break;
    case 0x16:
        rotate(p[1]*speed>>12);
        distance=p[0]*speed>>12;
        offset=p[2];
        break;
    }
    float angle=(yaw+offset)*(2.f*PI/4096.f);
    return {std::sin(angle)*distance/2048.f,0,-std::cos(angle)*distance/2048.f};
}

struct Brain {
    Perception perception{};
    bool aware=false, bold=false;
    unsigned intent=1;
    int action=-1,phase=0,targetYaw=0;

    // Normal action completion in the area overlay at 801ED940.
    bool update(const Profile& def,int yaw,Perception p,std::mt19937& random) {
        perception=p;
        if (!p.update || def.type==65535) return false;
        auto roll=[&]() {return unsigned(random()&32767u);};
        if (action>=0) {
            int speed=def.actions[action].speed;
            phase+=speed;
            if (speed && phase>=0 && phase<4096) return false;
            if (!speed && !p.think) return false;
        } else if (!p.think) return false;
        aware=detects(p,def.sight,aware,roll());
        if (action<0) bold=def.preference==255 || (def.preference!=1 && (roll()>>7)<unsigned(def.preference));
        intent=decide(def,p,aware,bold,roll());
        targetYaw=intent==1 ? yaw : (p.bearing+(intent==8 ? 2048 : 0))&4095;
        action=choose(def,intent,roll());
        if (action<0) return false;
        phase=def.actions[action].speed<0 ? 4096 : 0;
        return true;
    }
};
}
