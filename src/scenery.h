#pragma once
#include "events.h"
#include "behavior.h"
#include "navigation.h"
#include "morph.h"
#include <map>
#include <bitset>

// FDAT section four references shared scenery from MO.T in groups of three.
// Build one batch per area. Keep these out of the walkable floor mesh.
struct Scenery {
    std::vector<Vector3> vertices;
    std::vector<TileVertex> corners;
    navigation::Obstacles obstacles;
    int count=0;

    struct Model {
        std::vector<TileVertex> mesh;
        MorphPlayer animation;
    };
    struct Motion {
        int kind,mode,speed,record;
        size_t first;
        Vector3 base;
        Matrix transform;
        int phase=0;
        int tile=-1,alternate=-1;
        int range=0,height=0;
        bool directional=false;
        // 80055374 passes the player's feet to 8004F718. The angle
        // restriction only applies to definitions carrying bit 3.
        bool inRange(Camera3D camera) const {
            auto delta=Vector3Subtract(base,camera.position);
            auto units=[](float v){return int(std::round(v*2048));};
            int x=units(delta.x),z=units(delta.z),dy=units(delta.y)+1600;
            if (std::abs(x)>0x2800 || std::abs(z)>0x2800 ||
                dy>1600 || dy<-(height+0x300)) return false;
            if (behavior::horizontalDistance(x*x+z*z)>=range) return false;
            if (!directional) return true;
            auto front=Vector3Subtract(camera.target,camera.position);
            front.y=delta.y=0;
            return Vector3DotProduct(Vector3Normalize(front),Vector3Normalize(delta))>=std::cos(400*PI/2048);
        }
        bool closed() const { return tile>=0 && phase<0xc00; }
        bool playing=false;
        bool usable() const { return (mode==0xfc || mode==0xff) && !playing && !phase; }
        // sub_80050768, states 1..4. FC latches, FF returns after leaving.
        bool tick(float distance) {
            int before=phase;
            if (mode==0xfe) phase=(phase+4*speed)&4095;
            else if (playing) {
                phase=std::min(4095,phase+4*speed);
                if (phase==4095) playing=false;
            } else if (mode==0xff && phase && (phase<4095 || distance>=4.f))
                phase=phase<=4*speed ? 0 : phase-speed;
            return phase!=before;
        }
    };
    std::map<int,Model> models;
    std::vector<Motion> motions;
    float ticks=0;
    bool collisionChanged=false;
    TileSwaps closedTiles() const {
        TileSwaps swaps;
        for (auto& motion:motions) if (motion.closed())
            swaps.emplace_back(motion.tile,motion.alternate);
        return swaps;
    }

    Motion* nearby(Camera3D camera) {
        for (auto& motion:motions)
            if (motion.usable() && motion.inRange(camera)) return &motion;
        return nullptr;
    }

    int phaseOf(int record) const {
        for (auto& motion:motions) if (motion.record==record) return motion.phase;
        return 0;
    }

    bool update(float dt,Vector3 eye) {
        ticks+=30*std::clamp(dt,0.f,0.1f);
        int steps=int(ticks);
        ticks-=steps;
        bool dirty=false;
        std::vector<Vector3> pose;
        for (auto& motion:motions) {
            bool closed=motion.closed();
            int before=motion.phase;
            auto d=Vector3Subtract(eye,motion.base);
            float distance=std::hypot(d.x,d.z);
            for (int i=0;i<steps;++i) motion.tick(distance);
            if (closed!=motion.closed()) collisionChanged=true;
            if (before==motion.phase) continue;
            const auto& model=models.at(motion.kind);
            model.animation.pose({0,float(motion.phase)},model.mesh,pose);
            for (size_t j=0;j<pose.size();++j)
                vertices[motion.first+j]=Vector3Add(motion.base,Vector3Transform(pose[j],motion.transform));
            dirty=true;
        }
        return dirty;
    }

    using Memory=std::bitset<350>;
    Memory activated() const {
        Memory state;
        for (auto& motion:motions)
            if (motion.mode==0xfc && (motion.phase || motion.playing)) state.set(motion.record);
        return state;
    }

    explicit Scenery(int area,const Memory& used={}) {
        auto defs=objectDefinitions(area);
        std::vector<Vector3> positions;
        int record=-1;
        for (auto& r:readEvents(area)) {
            ++record;
            auto half=[&](int p) { return int16_t(r[p]+256*r[p+1]); };
            int kind=half(4);
            // 218..222 are flat labels. Higher IDs include entrances and triggers.
            if (kind<0 || kind>=218) continue;
            auto [it,created]=models.try_emplace(kind);
            auto& mesh=it->second.mesh;
            auto& animation=it->second.animation;
            if (created) {
                auto name=std::to_string(10000+kind*3).substr(1)+".bin";
                auto key=std::filesystem::path("models/ST/COM/MO")/name;
                auto file="assets/override"/key;
                if (!std::filesystem::exists(file)) file="assets"/key;
                positions=loadGeometry(file,&mesh);
                if (positions.empty()) throw std::runtime_error("Missing scenery model "+file.string());
                animation.load(file);
            }
            Vector3 base{2.f*(r[0]-64)+half(8)/2048.f,
                         2.f*(64-r[1])-half(10)/2048.f,
                         2.f*(r[2]-64)+half(12)/2048.f};
            auto rotation=MatrixRotateY(-half(6)*(2.f*PI/4096.f));
            // sub_8004EEBC and sub_800492F4 use the same event scale for
            // the model and the definition radius. Zero radius has no cylinder.
            const auto& def=defs.at(kind);
            int scale=(def[3]&16) ? r[16] : 128;
            int radius=((def[4]+256*def[5])*scale)>>7;
            float bottom=0,top=0;
            auto transform=MatrixMultiply(rotation,MatrixScale(scale/128.f,scale/128.f,scale/128.f));
            if (animation.count()) {
                int phase=(def[0]==50 && r[17]==0xfc && used.test(record)) ? 4095 : 0;
                animation.pose({0,float(phase)},mesh,positions);
                if (def[0]==50 && r[16] && (r[17]==0xfc || r[17]==0xff || r[17]==0xfe)) {
                    auto& m=motions.emplace_back(Motion{kind,r[17],r[16],record,vertices.size(),base,transform,phase});
                    m.range=def[6]+256*def[7];
                    m.height=((def[8]+256*def[9])*scale)>>7;
                    m.directional=(def[3]&8)!=0;
                    // Verified paired collision meshes for passage doors and grave covers.
                    if ((kind==16 || kind==28) && r[22]==1 && half(18)==half(14) &&
                        unsigned(half(18))<512 && unsigned(half(20))<512) {
                        m.tile=half(18);
                        m.alternate=half(20);
                    }
                }
            }
            for (size_t j=0;j<mesh.size();++j) {
                auto v=mesh[j];
                auto local=Vector3Transform(animation.count() ? positions[j] : v.position,transform);
                bottom=std::min(bottom,local.y);
                top=std::max(top,local.y);
                vertices.push_back(Vector3Add(base,local));
                corners.push_back(v);
            }
            if (radius && top>bottom)
                obstacles.bodies.push_back({{base.x,base.y+bottom,base.z},radius/2048.f,top-bottom});
            ++count;
        }
    }
};
