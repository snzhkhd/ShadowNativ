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
    if (output.at(0).x!=0.25f) return 5;

    // Two-part transform hierarchy. Node 1 moves its child by one unit
    // and a second keyframe adds another half unit.
    std::vector<unsigned char> data(136);
    auto write=[&](size_t p,unsigned x) {
        for (int j=0;j<4;++j) data.at(p+j)=(x>>(8*j))&255;
    };
    write(4,0x20001); write(8,124); write(12,120); write(20,24);
    write(24,28); write(32,2);
    write(36,0x3000a);
    write(44,0x04810001); write(48,2048);
    write(60,0x02030002); write(64,1);
    write(68,0x02020002); write(72,7);
    write(76,0x10006); write(80,1);
    write(84,0x04910001); write(88,1024);
    write(120,7); write(124,65); write(132,1);
    Rig rig;
    rig.load(data);
    rig.pose(0,0,corners,output);
    if (output.at(0).x!=1) return 6;
    rig.pose(0,4096,corners,output);
    if (output.at(0).x!=1.5f) return 7;
    // A self-parent must be rejected before walking the transform tree.
    write(64,2);
    try { Rig invalid; invalid.load(data); }
    catch (const std::runtime_error&) { return 0; }
    return 8;
}
