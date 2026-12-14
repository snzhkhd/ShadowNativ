#include "morph.h"
#include <array>

// Synthetic single-vertex MO. A short outward segment and a long return.
int main() {
    std::array<unsigned char,96> bytes{};
    auto put=[&](size_t offset,unsigned value) {
        for (int i=0;i<4;++i) bytes[offset+i]=(value>>(8*i))&255;
    };
    put(4,1); put(8,64); put(12,40); put(16,20);
    put(20,24); put(24,2); put(28,36); put(32,88); put(36,1024+(1<<16));
    put(88,3072+(1<<24));
    put(40,48); put(44,56); put(56,2048);
    put(64,65); put(72,1); put(80,1);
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
    player.advance(first,5);
    player.pose(first,corners,output);
    if (output.at(0).x!=0.75f) return 4;
    player.advance(first,10);
    player.pose(first,corners,output);
    return output.at(0).x==0.25f ? 0 : 5;
}
