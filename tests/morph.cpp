#include "morph.h"
#include <array>

// Synthetic single-vertex MO. A single clip moves X by one unit in four ticks.
int main() {
    std::array<unsigned char,96> bytes{};
    auto put=[&](size_t offset,unsigned value) {
        for (int i=0;i<4;++i) bytes[offset+i]=(value>>(8*i))&255;
    };
    put(4,1); put(8,60); put(12,36); put(16,20);
    put(20,24); put(24,1); put(28,32); put(32,1024+(1<<16));
    put(36,44); put(40,52); put(52,2048);
    put(60,65); put(68,1); put(76,1);
    std::ofstream("sample.mo",std::ios::binary).write(reinterpret_cast<char*>(bytes.data()),bytes.size());
    MorphPlayer player;
    player.load("sample.mo");
    if (player.count()!=1) return 1;
    MorphPlayer::Cursor first,second;
    std::vector<TileVertex> corners(1);
    std::vector<Vector3> output;
    player.advance(first,2);
    player.pose(first,corners,output);
    if (output.at(0).x!=0.5f) return 2;
    player.pose(second,corners,output);
    if (output.at(0).x!=0) return 3;
    player.advance(first,3);
    player.pose(first,corners,output);
    return output.at(0).x==0.25f ? 0 : 4;
}
