#pragma once
#include "geometry.h"
#include <raymath.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>

// Rigid MO animation. sub_8003569C selects the frame, sub_80034E68
// traverses its packet list and sub_800349D0 updates each node.
class Rig {
    struct Frame {
        unsigned tick;
        std::vector<Matrix> parts;
    };
    struct Node {
        int parent=0, part=-1;
        std::array<int,3> angles{},offset{},scale{4096,4096,4096};
        Matrix world{};
        bool busy=false,ready=false;

        Matrix local() const {
            constexpr float unit=2*PI/4096.f;
            // Reflect PS1 Y to the renderer's upward axis.
            auto r=MatrixRotateXYZ({-angles[0]*unit,angles[1]*unit,-angles[2]*unit});
            auto m=MatrixMultiply(MatrixScale(scale[0]/4096.f,scale[1]/4096.f,scale[2]/4096.f),r);
            m.m12=offset[0]/2048.f;
            m.m13=-offset[1]/2048.f;
            m.m14=offset[2]/2048.f;
            return m;
        }
    };
    std::vector<std::vector<Frame>> clips;

    static Matrix resolve(std::array<Node,128>& nodes,int id) {
        if (!id) return MatrixIdentity();
        auto& n=nodes.at(id);
        if (n.busy) throw std::runtime_error("Cyclic MO hierarchy");
        if (!n.ready) {
            n.busy=true;
            n.world=MatrixMultiply(n.local(),resolve(nodes,n.parent));
            n.ready=true;
            n.busy=false;
        }
        return n.world;
    }
public:
    size_t count() const { return clips.size(); }

    void load(const std::vector<unsigned char>& data) {
        auto half=[&](size_t p) { return data.at(p)+256*data.at(p+1); };
        auto word=[&](size_t p) { return unsigned(half(p))+65536u*half(p+2); };
        if (!half(6) || word(20)!=24 || !half(4) || half(4)>100) return;
        const size_t tmd=word(8),mapping=word(12);
        if (tmd+12>data.size() || word(tmd)!=65) return;
        auto parts=word(tmd+8);
        if (!parts || parts>128 || mapping+4*parts>data.size()) return;
        std::vector<unsigned> ids;
        for (unsigned j=0;j<parts;++j) ids.push_back(word(mapping+4*j));
        size_t matrices=0;
        for (int c=0;c<half(4);++c) {
            size_t p=word(24+4*c);
            unsigned frames=word(p+4);
            if (!frames || frames>2048 || (matrices+=frames*parts)>1000000)
                throw std::runtime_error("Invalid MO clip size");
            p+=8;
            std::array<Node,128> nodes{};
            auto& clip=clips.emplace_back();
            for (unsigned f=0;f<frames;++f) {
                size_t end=p+4*half(p);
                int packets=half(p+2);
                unsigned tick=word(p+4);
                if (end>data.size() || (f && tick<clip.back().tick))
                    throw std::runtime_error("Invalid MO keyframe");
                p+=8;
                for (int j=0;j<packets;++j) {
                    int id=half(p),cmd=data.at(p+2);
                    size_t next=p+4*data.at(p+3);
                    if (next<=p || next>end) throw std::runtime_error("Invalid MO command");
                    auto& node=nodes.at(id);
                    size_t q=p+4;
                    if ((cmd&15)==8) node=Node{};
                    if (cmd==3) {
                        auto parent=word(q);
                        node.parent=parent==65535 ? 0 : int(parent);
                    }
                    if (cmd==2) {
                        auto at=std::find(ids.begin(),ids.end(),half(q));
                        if (at!=ids.end()) node.part=int(at-ids.begin());
                    }
                    if ((cmd&15)==1) {
                        bool relative=cmd&16;
                        if (cmd&32) {
                            for (int& angle:node.angles) {
                                int delta=int32_t(word(q))/360;
                                angle=((relative ? angle : 0)+delta)&4095;
                                q+=4;
                            }
                        }
                        if (cmd&64) {
                            for (int& scale:node.scale) {
                                int value=int16_t(half(q));
                                scale=relative ? int(int64_t(scale)*value/4096) : value;
                                q+=2;
                            }
                            q+=2;
                        }
                        if (cmd&128) {
                            for (int& offset:node.offset) {
                                unsigned value=word(q)+(relative ? unsigned(offset) : 0u);
                                offset=int((value+0x80000)&0xfffff)-0x80000;
                                q+=4;
                            }
                        }
                        if (q!=next) throw std::runtime_error("Wrong MO transform length");
                    }
                    p=next;
                }
                if (p!=end) throw std::runtime_error("MO keyframe length mismatch");
                auto& frame=clip.emplace_back(Frame{tick,std::vector<Matrix>(parts,MatrixIdentity())});
                for (auto& n:nodes) n.ready=false;
                for (size_t id=1;id<nodes.size();++id)
                    if (nodes[id].part>=0) frame.parts[nodes[id].part]=resolve(nodes,int(id));
            }
        }
    }

    void pose(size_t index,float phase,const std::vector<TileVertex>& corners,std::vector<Vector3>& out) const {
        const auto& clip=clips.at(index);
        unsigned tick=unsigned(std::clamp(phase,0.f,4096.f)*clip.back().tick/4096.f);
        auto it=std::upper_bound(clip.begin(),clip.end(),tick,
            [](unsigned t,const Frame& f){return t<f.tick;});
        const auto& frame=it==clip.begin() ? clip.front() : *std::prev(it);
        out.resize(corners.size());
        for (size_t i=0;i<corners.size();++i)
            out[i]=Vector3Transform(corners[i].position,frame.parts.at(corners[i].part));
    }
};
