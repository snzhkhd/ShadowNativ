#include "behavior.h"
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
    std::cout << "Creature perception and activation tests passed\n";
}
