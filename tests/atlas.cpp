#include "atlas.h"
#include <iostream>

// Synthetic 4-bit pixels spanning a streaming boundary, with two palettes.
int main() {
    auto path = areaBlock(0,0);
    if (std::filesystem::exists(path)) return 1;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path,std::ios::binary);
    auto word = [&](int v){ out.put(char(v&255)); out.put(char(v>>8)); };
    auto rect = [&](int x,int y,int w,int h) {
        for (int copy=0;copy<2;++copy) {
            word(x); word(y); word(w); word(h);
        }
    };
    rect(0,256,32,1);
    for (int i=0;i<32;++i) word(i==1 ? 31 : i==17 ? 992 : 0);
    rect(0,0,64,256);
    for (int y=0;y<256;++y) {
        if (y==255) for (int i=0;i<16;++i) word(0);
        for (int x=0;x<64;++x) word(y==255 ? 0x1111 : 0);
    }
    word(65535); word(65535);
    out.close();
    auto other = areaBlock(0,6);
    if (std::filesystem::exists(other)) return 2;
    std::ofstream(other,std::ios::binary).write("\xff\xff\xff\xff",4);
    std::vector<TileVertex> vertices(2);
    for (int i=0;i<2;++i) {
        vertices[i].textured = true;
        vertices[i].uv = {1,255};
        vertices[i].clut = 16384+i;
    }
    AreaAtlas atlas(0,vertices);
    AreaAtlas cutout(0,vertices,false,{},true);
    if (cutout.pixels[0].a!=0 || atlas.pixels[0].a!=255 || cutout.pixels[255*cutout.width].a!=255) return 4;
    std::filesystem::remove(path);
    std::filesystem::remove(other);
    auto sample = [&](int i) {
        auto uv = atlas.uv.at(i);
        return atlas.pixels.at(int(uv.y*atlas.height)*atlas.width+int(uv.x*atlas.width));
    };
    for(int i=0;i<2;++i) std::cout << int(sample(i).r) << " " << int(sample(i).g) << " " << vertices[i].page << "\n";
    if (sample(0).r!=255 || sample(0).g || sample(1).r || sample(1).g!=255) return 3;
    std::cout << "Palette selection and row alignment verified\n";
}
