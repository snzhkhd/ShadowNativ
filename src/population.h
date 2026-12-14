#pragma once
#include "placements.h"
#include "behavior.h"
#include "flight.h"
#include "morph.h"
#include "scene.h"
#include "navigation.h"
#include <map>
#include <random>

// One GPU mesh and set of animation targets per model. The dynamic vertex
// buffer is updated immediately before drawing each individual pose.
class Population {
    struct Model {
        Scene scene;
        MorphPlayer animation;
        std::vector<TileVertex> corners;
        std::vector<Vector3> vertices;

        void load(const std::filesystem::path& file) {
            vertices=loadGeometry(file,&corners);
            animation.load(file);
            scene.upload(vertices,-1,corners,creatureTexture(file));
        }
    };
    struct Actor {
        CreaturePlacement spawn;
        Model* model;
        MorphPlayer::Cursor cursor{};
    };
    std::map<std::filesystem::path,Model> models;
    std::vector<Actor> actors;
    int selected=-1;
    float accumulator=0;

    static Matrix transform(const Actor& actor) {
        const auto p=actor.spawn.position;
        return MatrixMultiply(MatrixRotateY(actor.spawn.yaw),MatrixTranslate(p.x,p.y,p.z));
    }

public:
    bool paused=false;
    bool visible=true;

    void load(int area) {
        actors.clear();
        models.clear();
        selected=-1;
        accumulator=0;
        // Repeatable preview rolls, independent of the renderer's random state.
        std::mt19937 rolls(0x53540000u+area);
        for (auto& placement:readCreatures(area)) {
            if (!behavior::passesChance(placement.chance,rolls()&32767u)) continue;
            if (placement.rawYaw==65535) {
                placement.rawYaw=(rolls()&32767u)>>3;
                placement.yaw=placement.rawYaw*(2.f*PI/4096.f);
            }
            auto [it,created]=models.try_emplace(placement.model);
            if (created) it->second.load(placement.model);
            actors.push_back({placement,&it->second});
        }
    }

    void update(float seconds) {
        if (paused) return;
        accumulator+=std::clamp(seconds,0.f,0.1f)*30.f;
        while (accumulator>=1.f) {
            accumulator-=1.f;
            for (auto& actor:actors) actor.model->animation.advance(actor.cursor,1.f);
        }
    }

    bool focus(Flight& flight,const navigation::Grid& walls,int index=-1) {
        if (actors.empty()) return false;
        selected=(index<0 ? selected+1 : index)%int(actors.size());
        auto& actor=actors[selected];
        auto box=actor.model->scene.bounds;
        auto center=Vector3Transform(Vector3Lerp(box.min,box.max,0.5f),transform(actor));
        // Prefer a frontal view. Try other azimuths if a nearby wall blocks it.
        float distance=std::max(0.5f,Vector3Distance(box.min,box.max)*1.15f);
        float best=0,heading=0;
        Vector3 eye=center;
        for (int i=0;i<16;++i) {
            float angle=actor.spawn.yaw+i*PI/8;
            Vector3 direction{std::sin(angle),0,std::cos(angle)};
            auto hit=walls.nearest({center,direction},distance+0.08f);
            float available=std::min(distance,hit.distance-0.08f);
            if (available>best) {
                best=available;
                eye=Vector3Add(center,Vector3Scale(direction,best));
                heading=-angle;
            }
            if (best>=distance) break;
        }
        flight.place(eye,heading);
        visible=true;
        return true;
    }

    void draw(Material material,bool wire,bool textures) {
        if (!visible) return;
        for (const auto& actor:actors) {
            auto& m=*actor.model;
            if (m.animation.count()) {
                m.animation.pose(actor.cursor,m.corners,m.vertices);
                m.scene.updatePositions(m.vertices);
            }
            m.scene.draw(material,wire,transform(actor),textures);
        }
    }

    void hud() const {
        DrawText(TextFormat("B: actors %d   N: inspect   Space: %s",int(actors.size()),
            paused?"resume":"pause"),20,74,16,SKYBLUE);
        if (selected>=0 && visible) {
            auto& a=actors[selected].spawn;
            DrawText(TextFormat("Record %d   Tile %d   Model %d",a.id,a.tile,a.slot),20,98,16,LIGHTGRAY);
        }
    }
};
