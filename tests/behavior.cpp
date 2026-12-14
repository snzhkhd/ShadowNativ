#include "actions.h"
#include <iostream>

int main() {
    using namespace behavior;
    const Vector3 origin{};
    for (unsigned tick=0;tick<8;++tick) {
        auto p=evaluate(origin,{1,2,0},1023,tick,1);
        if (p.bearing!=1024 || p.angleError!=1 || p.horizontal!=2048 ||
            p.distanceSquared!=5*2048*2048 || p.think!=(tick%4==1) || !p.update) return 1;
    }
    auto five=evaluate(origin,{0,0,-1},4095,0,0,5);
    if (five.bearing!=0 || five.angleError!=1 || five.think || !five.update) return 2;
    auto dormant=evaluate(origin,{0,17,1},0,0,0,0);
    if (dormant.horizontal!=32768 || dormant.distanceSquared!=0x40000000 ||
        dormant.bearing!=2048 || dormant.think || dormant.update) return 3;
    auto diagonal=evaluate(origin,{-3,0,-4},0,1,1);
    if (diagonal.horizontal!=10240 || diagonal.bearing<3072 || diagonal.bearing>=4096) return 4;
    if (allowed(255,1,0x7000) || !allowed(255,1,0x6fff) ||
        !allowed(2,255,0x8000) || allowed(2,3,1)) return 5;
    if (passesChance(0,0) || passesChance(255,1) || passesChance(1,654) ||
        !passesChance(1,653) || !passesChance(100,32767)) return 6;
    for (unsigned r=0;r<=32767;++r) {
        auto original=(std::uint64_t(r)*0xC86A7891u)>>40;
        if (original!=r/327u) return 7;
    }
    if (turn(4090,10,8)!=2 || turn(10,4090,8)!=2 || turn(0,2048,20)!=20) return 8;
    Profile def;
    def.type=2;
    def.sight=32;
    def.reach=8;
    def.preference=255;
    def.options=0x37;
    def.actions={{0,0,100,1,128},{0x20,1,100,16,128},{0x20,2,100,16,128}};
    auto front=evaluate(origin,{0,0,-0.5f},0,0,0);
    auto back=evaluate(origin,{0,0,0.5f},0,0,0);
    if (!detects(front,32,false,20000) || detects(back,32,false,20000)) return 9;
    if (detects(evaluate(origin,{0,0,5},0,0,0),32,true,0)) return 10;
    if (decide(def,front,true,true,0)!=16 || decide(def,back,true,true,0)!=2) return 11;
    if (choose(def,16,0)!=2 || choose(def,16,32767)!=1 || choose(def,4,0)!=-1) return 12;
    Brain hidden;
    auto observerTest=def;
    observerTest.options=16;
    observerTest.preference=1;
    hidden.aware=true;
    std::mt19937 rolls(10);
    if (!hidden.update(observerTest,0,front,rolls,false) || hidden.aware || hidden.intent!=1) return 32;
    hidden.phase=4095;
    if (!hidden.update(observerTest,0,front,rolls,true) || !hidden.aware || hidden.intent!=16) return 33;
    int yaw=0;
    Action stride{0x10,0,1,4,256,{2048,1024,0,0}};
    auto step=motion(stride,0,512,yaw);
    if (step.z!=-0.125f || yaw!=0) return 13;
    step=motion(stride,1024,512,yaw);
    if (step.z!=0 || yaw!=128) return 14;
    Action attack{0x20,0,1,16,128};
    attack.reach=1024;
    attack.arc=512;
    attack.contacts={1000,65535,65535};
    attack.forward={1024,512,1024};
    attack.backward={512,1024,1536};
    if (motion(attack,768,0,yaw).z>=0 || motion(attack,1024,0,yaw).z<=0) return 15;
    if (contact(attack,1024,front,def,0.5f,0)!=Contact::Hit) return 16;
    if (contact(attack,1152,front,def,0.5f,0)!=Contact::None) return 17;
    if (contact(attack,1024,back,def,0.5f,0)!=Contact::OffAxis) return 18;
    if (contact(attack,1024,front,def,2,0)!=Contact::OutOfReach) return 19;
    if (contact(attack,1024,evaluate(origin,{0,0,-1},0,0,0),def,0.5f,0)!=Contact::OutOfReach) return 20;
    if (canSpawn(55,4095) || !canSpawn(55,4096) || !canSpawn(56,0)) return 31;
    GraveRise grave;
    grave.advance(0xa00);
    if (grave.state!=GraveRise::State::Waiting) return 34;
    for (int i=1;i<=8;++i) {
        grave.advance(0xa01);
        if (grave.state!=GraveRise::State::Rising || grave.depth!=0xc00-0x180*i) return 35;
    }
    for (int phase:{4095,0,4095}) {
        grave.advance(phase);
        if (grave.state!=GraveRise::State::Released || grave.depth) return 36;
    }
    ZoneHistory history;
    history.observe(2);
    for (int i=0;i<4;++i) {
        if (history.active(2,0,false)) return 21;
        history.observe(255);
    }
    if (!history.active(2,0,false) || history.active(3,0,false)) return 22;
    if (!history.active(255,0x6fff,false) || history.active(255,0x7000,false)) return 23;
    history.observe(1);
    if (history.active(2,0,true) || history.active(1,0,false)) return 24;
    for (int code:{0x11,0x14}) {
        Profile sequence;
        sequence.actions.resize(4);
        auto& move=sequence.actions[1];
        move.code=code;
        move.entry=2;
        move.exit=3;
        Brain state;
        if (state.transition(sequence,1)!=2 || state.transition(sequence,1)!=1) return 25;
        if (state.transition(sequence,0)!=3 || state.transition(sequence,0)!=0) return 26;
        move.entry=255;
        move.exit=24;
        if (state.transition(sequence,1)!=1 || state.transition(sequence,0)!=0) return 27;
    }
    for (int speed:{-512,-192,512,192}) {
        Profile loop;
        loop.type=0;
        loop.actions.push_back({0x15,0,1,1,speed});
        Brain brain;
        std::mt19937 rng(42);
        auto observer=evaluate(origin,{0,0,-1},0,0,0);
        int duration=(4095/std::abs(speed))+1;
        int start=speed<0 ? 4096 : 0;
        for (int tick=0;tick<=duration*2;++tick) {
            if (brain.update(loop,0,observer,rng)!=(tick%duration==0)) return 28;
            if (brain.phase!=start+(tick%duration)*speed) return 29;
            if (brain.update(loop,0,dormant,rng) || brain.phase!=start+(tick%duration)*speed) return 30;
        }
    }
    std::cout << "Creature perception and activation tests passed\n";
}
