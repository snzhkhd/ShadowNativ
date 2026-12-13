#pragma once
#include <filesystem>
#include <raylib.h>
#include <fstream>
#include <vector>
#include <cstdint>
#include <stdexcept>
#include <algorithm>

inline std::filesystem::path creatureTexture(const std::filesystem::path& model) {
    auto parent = model.parent_path();
    auto group = parent.parent_path().filename().string();
    auto stem = model.stem().string();
    if ((group.rfind("CHR",0)!=0 && parent.filename()!="VS_CRT") ||
        stem.size()!=4 || stem.find_first_not_of("0123456789")!=std::string::npos) return {};
    int slot = std::stoi(stem);
    if (slot%5!=0 && slot%5!=4) return {};
    auto name = std::to_string(10000+slot-slot%5+1).substr(1)+".tim";
    auto file = parent.parent_path().parent_path().parent_path().parent_path() /
        "textures"/"ST"/group/parent.filename()/name;
    return std::filesystem::is_regular_file(file) ? file : std::filesystem::path{};
}

// A creature texture slot contains consecutive TIMs, followed by sector padding.
struct TimPatch {
    int x,y,width,height,depth,clut;
    std::vector<Color> colors;
};

inline int loadTimChain(const std::filesystem::path& file, std::vector<uint16_t>& vram,
                        std::vector<bool>& written, std::vector<TimPatch>& patches) {
    std::ifstream input(file,std::ios::binary);
    auto word = [&]() -> uint32_t {
        unsigned char bytes[2];
        if (!input.read(reinterpret_cast<char*>(bytes),2))
            throw std::runtime_error("Truncated TIM: "+file.string());
        return bytes[0]+256u*bytes[1];
    };
    auto dword = [&]() {
        auto low=word();
        return low | (word()<<16);
    };
    int count=0;
    auto folder=file.parent_path();
    auto mods=std::filesystem::path("assets/override/ST")/folder.parent_path().filename()/folder.filename();
    bool hasMods=std::filesystem::is_directory(mods);
    while (input.peek()==16) {
        if (dword()!=16) throw std::runtime_error("Invalid TIM signature");
        auto mode=dword();
        if (mode!=8 && mode!=9 && mode!=2) throw std::runtime_error("Unsupported TIM mode");
        int palette=0;
        for (int part=0;part<(mode==2 ? 1 : 2);++part) {
            auto length=dword();
            auto x=word(),y=word(),w=word(),h=word();
            if (!w || !h || x+w>1024 || y+h>512 || length!=12+2*w*h)
                throw std::runtime_error("Invalid TIM rectangle: "+file.string());
            if (!part && mode!=2) palette=int(y*64+x/16);
            else if (hasMods) {
                auto suffix=count ? "_"+std::to_string(count+1000).substr(1) : "";
                auto path=mods/(file.stem().string()+suffix+".png");
                if (std::filesystem::is_regular_file(path)) {
                    int depth=int(mode&3);
                    int width=int(w)*(4>>depth);
                    Image image=LoadImage(path.string().c_str());
                    if (image.data && image.width==width && image.height==int(h)) {
                        Color* colors=LoadImageColors(image);
                        if (colors) {
                            patches.push_back({int(x),int(y),width,int(h),depth,palette,
                                               std::vector<Color>(colors,colors+width*h)});
                            UnloadImageColors(colors);
                        }
                    } else TraceLog(LOG_WARNING,"Expected %ix%i PNG: %s",width,int(h),path.string().c_str());
                    if (image.data) UnloadImage(image);
                }
            }
            for (unsigned row=0;row<h;++row) for (unsigned col=0;col<w;++col) {
                auto offset=(y+row)*1024+x+col;
                vram.at(offset)=uint16_t(word());
                written.at(offset)=true;
            }
        }
        ++count;
    }
    if (!count) throw std::runtime_error("No TIM found in "+file.string());
    return count;
}
