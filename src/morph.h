#pragma once
#include "rig.h"
#include <raymath.h>
#include <fstream>
#include <stdexcept>
#include <cmath>
#include <algorithm>
#include <cstdint>

// Single-object MO clips store signed displacements relative to the TMD pose.
class MorphPlayer {
    struct Segment { int from, to; int duration; };
    std::vector<std::vector<Vector3>> poses;
    std::vector<std::vector<Segment>> clips;
public:
    // The animation data is shared, but every actor advances its own cursor.
    struct Cursor {
        size_t clip = 0;
        float phase = 0;
    };
private:
    Rig rig;
    Cursor preview;
public:
    bool paused = false;
    size_t count() const { return clips.size()+rig.count(); }
    size_t current() const { return preview.clip; }
    void next() {
        if (!count()) return;
        preview = {(preview.clip+1)%count()};
    }

    void load(const std::filesystem::path& file) {
        *this = MorphPlayer{};
        std::ifstream input(file,std::ios::binary|std::ios::ate);
        auto length=input.tellg();
        if (length<24 || length>64*1024*1024) return;
        std::vector<unsigned char> data(static_cast<size_t>(length));
        if (!input.seekg(0).read(reinterpret_cast<char*>(data.data()),length)) return;
        if (data[6] || data[7]) { rig.load(data); return; }
        auto half=[&](size_t p) { return data.at(p)+256*data.at(p+1); };
        auto word=[&](size_t p) -> size_t { return half(p)+65536u*half(p+2); };
        const auto n=word(4), tmd=word(8), table=word(12);
        if (word(16)!=20 || !n || n>100 || tmd+20>data.size() || table>=tmd ||
            word(tmd)!=65 || word(tmd+8)!=1) return;
        const auto vertices=word(tmd+16), start=word(table);
        if (start<=table || start>tmd || (start-table)%4 || !vertices) return;
        auto num=(start-table)/4;
        // Two M24 variants have a final target pointing at the TMD header.
        // Exclude the missing pose and clips that depend on it.
        bool missingLast = num && word(start-4)==tmd;
        if (missingLast) --num;
        if (!num || num>256 || vertices>tmd/8/num) return;
        poses.resize(num);
        for (size_t i=0;i<num;++i) {
            size_t p=word(table+4*i);
            if (p<start || p+8*vertices>tmd) throw std::runtime_error("Invalid morph data");
            for (size_t j=0;j<vertices;++j,p+=8) {
                auto delta=[&](size_t q){ return static_cast<int16_t>(half(q))/2048.f; };
                poses[i].push_back({delta(p),-delta(p+2),delta(p+4)});
            }
        }
        for (size_t i=0;i<n;++i) {
            size_t p=word(20+i*4), frames=word(p);
            if (!frames || frames>4096) throw std::runtime_error("Invalid morph clip");
            auto& seq=clips.emplace_back();
            for (size_t j=0;j<frames;++j) {
                auto q=word(p+4+j*4);
                auto duration=half(q);
                int from=data.at(q+3),to=data.at(q+2);
                if (missingLast && (size_t(from)==num || size_t(to)==num)) {
                    clips.pop_back();
                    break;
                }
                if (size_t(from)>=num || size_t(to)>=num) throw std::runtime_error("Invalid morph target");
                seq.push_back({from,to,duration});
            }
        }
    }

    BoundingBox bounds(BoundingBox box,const std::vector<TileVertex>& corners) const {
        if (clips.empty()) return box;
        for (const auto& frame:clips[preview.clip]) {
            for (int pose:{frame.from,frame.to}) {
                for (const auto& corner:corners) {
                    auto point=Vector3Add(corner.position,poses[pose].at(corner.vertexIndex));
                    box.min=Vector3Min(box.min,point);
                    box.max=Vector3Max(box.max,point);
                }
            }
        }
        return box;
    }

    void sample(float dt,const std::vector<TileVertex>& corners,std::vector<Vector3>& out) {
        advance(preview,paused ? 0.f : 30.f*std::clamp(dt,0.f,0.1f));
        pose(preview,corners,out);
    }

    void advance(Cursor& cursor,float ticks) const {
        if (!count()) return;
        // A standalone preview has no action packet. Use 256 phase units per tick.
        cursor.phase=std::fmod(cursor.phase+ticks*256.f,4096.f);
    }

    void pose(const Cursor& cursor,const std::vector<TileVertex>& corners,std::vector<Vector3>& out) const {
        if (rig.count()) return rig.pose(cursor.clip,cursor.phase,corners,out);
        if (clips.empty()) return;
        // sub_80033CFC accumulates segment lengths in a 4096-unit cycle.
        // Zero-duration segments are skipped at internal boundaries.
        const auto& seq=clips.at(cursor.clip);
        int phase=std::clamp(int(cursor.phase),0,4096);
        const Segment* selected=&seq.back();
        int weight=4096;
        for (const auto& frame:seq) {
            if (phase<frame.duration) {
                selected=&frame;
                weight=(phase*4096)/frame.duration;
                break;
            }
            phase-=frame.duration;
        }
        auto [from,to,duration]=*selected;
        out.resize(corners.size());
        for (size_t i=0;i<corners.size();++i) {
            auto index=corners[i].vertexIndex;
            auto displacement=Vector3Lerp(poses[from].at(index),poses[to].at(index),weight/4096.f);
            out[i]=Vector3Add(corners[i].position,displacement);
        }
    }
};
