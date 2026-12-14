#pragma once
#include "area.h"
#include "tim.h"
#include <map>
#include <algorithm>
#include <cstdint>

struct AreaAtlas {
    std::vector<Color> pixels;
    std::vector<Vector2> uv;
    int width = 0, height = 0;
    int missingCorners = 0;


    AreaAtlas(int area, const std::vector<TileVertex>& corners, bool exportPages = false,
              const std::filesystem::path& tim = {}, bool cutout=false) {
        std::vector<uint16_t> vram(1024*512);
        std::vector<bool> written(vram.size());
        std::vector<TimPatch> patches;
        if (!tim.empty()) loadTimChain(tim,vram,written,patches);
        else for (int slot : {481,0,6}) {
            // Shared MO palettes and page 13 precede area-specific transfers.
            std::ifstream input(areaBlock(slot==481 ? 0 : area,slot),std::ios::binary);
            if (!input && (slot==481 || (slot==0 && area>=44))) continue;
            if (!input) throw std::runtime_error("Missing FDAT image block");
            auto word = [&]() {
                unsigned char b[2];
                if (!input.read(reinterpret_cast<char*>(b),2))
                    throw std::runtime_error("Truncated FDAT image");
                return b[0]+256*b[1];
            };
            while (true) {
                int x=word(), y=word();
                if (x==65535 && y==65535) break;
                int w=word(), h=word();
                if (!w || !h || x+w>1024 || y+h>512 ||
                    word()!=x || word()!=y || word()!=w || word()!=h)
                    throw std::runtime_error("Invalid FDAT transfer rectangle");
                for (int row=0; row<h; ++row) {
                    // Rows cannot straddle a 32 KiB streaming buffer.
                    int left = 32768-int(input.tellg())%32768;
                    if (left<2*w) input.ignore(left);
                    for (int col=0;col<w;++col) {
                        auto address=(y+row)*1024+x+col;
                        vram[address]=uint16_t(word());
                        written[address]=true;
                    }
                }
            }
        }

        // A page can be drawn with multiple palettes, so atlas keys include both.
        std::map<std::pair<int,int>,int> pages;
        for (const auto& c:corners)
            if (c.textured) pages.try_emplace({c.page&511,c.clut},int(pages.size()));
        if (pages.size()>63) throw std::runtime_error("Too many texture pages");
        width=2048;
        height=256*(int(pages.size())/8+1);
        pixels.assign(width*height,WHITE);
        std::vector<bool> covered(width*height);
        for (auto [key,index]:pages) {
            auto [page,clut]=key;
            int depth=page>>7;
            if (depth>2) throw std::runtime_error("Unsupported page depth");
            int perWord=4>>depth;
            for (int y=0;y<256;++y) for (int x=0;x<256;++x) {
                int address=((page&16)*16+y)*1024+((page%16*64+x/perWord)%1024);
                if (!written[address]) continue;
                unsigned value=vram[address];
                if (depth<2) {
                    unsigned entry=(value>>((x%perWord)*(4<<depth))) & (depth ? 255 : 15);
                    unsigned palette=(clut&32767)*16+entry;
                    if (palette>=vram.size() || !written[palette]) continue;
                    value=vram[palette];
                }
                auto channel=[&](int bit){return static_cast<unsigned char>(((value>>bit)&31)*255/31);};
                int pixel=(index/8*256+y)*width+index%8*256+x;
                covered[pixel]=true;
                // Only the all-zero PSX color is transparent. 0x8000 is visible black.
                unsigned char alpha=cutout && !value ? 0 : 255;
                pixels[pixel]={channel(0),channel(5),channel(10),alpha};
            }
            if (!tim.empty()) {
                for (const auto& patch:patches) {
                    if (patch.depth!=depth || (depth!=2 && patch.clut!=clut)) continue;
                    int left=(patch.x-page%16*64)*perWord;
                    int top=patch.y-(page&16)*16;
                    for (int y=std::max(0,top);y<std::min(256,top+patch.height);++y)
                        for (int x=std::max(0,left);x<std::min(256,left+patch.width);++x)
                            pixels[(index/8*256+y)*width+index%8*256+x]=
                                patch.colors[(y-top)*patch.width+x-left];
                }
                continue;
            }
            const auto relative = std::filesystem::path("areas") / std::to_string(area) /
                ("page_"+std::to_string(page)+"_clut_"+std::to_string(clut)+".png");
            const auto replacement = "assets/override"/relative;
            auto row = [&](int y) { return pixels.data()+(index/8*256+y)*width+index%8*256; };
            if (exportPages) {
                const auto target = "assets/png"/relative;
                std::filesystem::create_directories(target.parent_path());
                std::vector<Color> buffer(256*256);
                for (int y=0;y<256;++y) std::copy_n(row(y),256,buffer.data()+256*y);
                Image image{buffer.data(),256,256,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                if (!ExportImage(image,target.string().c_str()))
                    throw std::runtime_error("Cannot export "+target.string());
            } else if (std::filesystem::is_regular_file(replacement)) {
                Image image = LoadImage(replacement.string().c_str());
                if (image.data && image.width==256 && image.height==256) {
                    ImageFormat(&image,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
                    if (image.format==PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 && image.data) {
                        auto colors=static_cast<const Color*>(image.data);
                        for (int y=0;y<256;++y) std::copy_n(colors+256*y,256,row(y));
                    }
                } else {
                    TraceLog(LOG_WARNING,"Expected 256x256 PNG: %s",replacement.string().c_str());
                }
                if (image.data) UnloadImage(image);
            }
        }
        uv.reserve(corners.size());
        for (const auto& c:corners) {
            int page=c.textured ? pages.at({c.page&511,c.clut}) : int(pages.size());
            if (c.textured && !covered.at((page/8*256+int(c.uv.y))*width+page%8*256+int(c.uv.x)))
                ++missingCorners;
            uv.push_back({(page%8*256+c.uv.x+0.5f)/width,(page/8*256+c.uv.y+0.5f)/height});
        }
    }
};
