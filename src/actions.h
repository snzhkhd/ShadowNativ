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
    struct Window { int distance=0, start=65535, end=65535; };
    Window forward{},backward{};
    std::array<int,3> contacts{65535,65535,65535};
    int reach=0,arc=0;
    int entry=255,exit=255;
};

struct Profile {
    int sight=0, preference=0, reach=0, type=65535;
    unsigned options=0;
    int radius=0,height=0;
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
        def.radius=half(p+0x16);
        def.height=half(p+0x18);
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
            if (action.code==0x11 || action.code==0x14) {
                size_t links=q+(action.code==0x11 ? 24 : 28);
                action.entry=data.at(links);
                action.exit=data.at(links+1);
            }
            if (action.code==0x20) {
                action.reach=half(q+16);
                action.arc=half(q+18);
                for (int k=0;k<3;++k) action.contacts[k]=half(q+20+k*2);
                action.forward={int16_t(half(q+36)),half(q+38),half(q+40)};
                action.backward={int16_t(half(q+42)),half(q+44),half(q+46)};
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
inline unsigned decide(const Profile& def,Perception p,bool aware,bool bold,unsigned roll,int reach=-1) {
    if (!aware) return 1;
    if (reach<0) reach=def.reach;
    bool near=p.distanceSquared<(unsigned(reach)*reach<<16);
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
    case 0x20:
        // Area 1 overlay 801EC204. The backward window has priority.
        for (int i=0;i<2;++i) {
            auto w=i ? a.backward : a.forward;
            if (w.start!=65535 && w.end>w.start && phase>=w.start && phase<=w.end) {
                distance=w.distance*speed/(w.end-w.start);
                offset=i ? 2048 : 0;
            }
        }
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

enum class Contact { None, Hit, OutOfReach, OffAxis };

// 801EC410: a mark is crossed once, even when the phase step skips over it.
// Movement-only attacks without marks use a different collision callback.
inline Contact contact(const Action& a,int phase,Perception p,const Profile& def,float eyeY,float actorY) {
    if (a.code!=0x20) return Contact::None;
    for (int mark:a.contacts) {
        if (mark==65535 || phase-a.speed>=mark || phase<mark) continue;
        int height=int(std::round((eyeY-actorY)*2048));
        if (p.horizontal>=def.radius+a.reach+0x300 || height<=0 || height>=def.height+1600)
            return Contact::OutOfReach;
        return p.angleError>a.arc ? Contact::OffAxis : Contact::Hit;
    }
    return Contact::None;
}

struct Brain {
    Perception perception{};
    bool aware=false, bold=false;
    Contact last=Contact::None;
    unsigned hits=0;
    int feedback=0;
    unsigned intent=1;
    int action=-1,phase=0,targetYaw=0;

    // 801ECCF8..801ECE34 keeps the stride packet in actor +0xAC.
    // Leaving a stride can consume this decision with an exit packet.
    int stride=-1;
    int transition(const Profile& def,int next) {
        auto valid=[&](int index) { return size_t(index)<def.actions.size(); };
        if (stride==next) return next;
        if (stride>=0) {
            int stop=def.actions.at(stride).exit;
            stride=-1;
            if (valid(stop)) next=stop;
        }
        if (valid(next)) {
            const auto& packet=def.actions[next];
            if (packet.code==0x11 || packet.code==0x14) {
                stride=next;
                if (valid(packet.entry)) return packet.entry;
            }
        }
        return next;
    }

    // Normal action completion in the area overlay at 801ED940.
    bool update(const Profile& def,int yaw,Perception p,std::mt19937& random,bool visible=true) {
        perception=p;
        if (feedback>0) --feedback;
        if (!p.update || def.type==65535) return false;
        auto roll=[&]() {return unsigned(random()&32767u);};
        if (action>=0) {
            int speed=def.actions[action].speed;
            phase+=speed;
            // 801ED964: reverse playback completes on zero, including exact divisors.
            if (speed<0 ? phase>0 : speed>0 && phase<4096) return false;
            if (!speed && !p.think) return false;
        } else if (!p.think) return false;
        aware=visible && detects(p,def.sight,aware,roll());
        if (action<0) bold=def.preference==255 || (def.preference!=1 && (roll()>>7)<unsigned(def.preference));
        auto decision=p;
        if (last==Contact::OffAxis) decision.angleError=std::max(512,p.angleError);
        auto reach=def.reach;
        if (last==Contact::OutOfReach) reach=0;
        intent=decide(def,decision,aware,bold,roll(),reach);
        last=Contact::None;
        targetYaw=intent==1 ? yaw : (p.bearing+(intent==8 ? 2048 : 0))&4095;
        action=transition(def,choose(def,intent,roll()));
        if (action<0) return false;
        phase=def.actions[action].speed<0 ? 4096 : 0;
        return true;
    }
};
}
