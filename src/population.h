#pragma once
#include "simulation.h"
#include "travel.h"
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
        behavior::Brain brain{};
        CreaturePlacement initial=spawn;
        bool active=false;
    };
    std::map<std::filesystem::path,Model> models;
    std::vector<Actor> actors;
    std::array<behavior::Profile,16> profiles;
    unsigned tick=0;
    behavior::ZoneHistory zone;
    std::mt19937 random;
    int selected=-1;
    bool cemetery=false;
    behavior::GraveRise grave;
    bool hidden(const Actor& actor) const {
        return cemetery && actor.initial.id==behavior::GraveRise::slot &&
            grave.state==behavior::GraveRise::State::Waiting;
    }

    static Matrix transform(const Actor& actor) {
        const auto p=actor.spawn.position;
        return MatrixMultiply(MatrixRotateY(actor.spawn.yaw),MatrixTranslate(p.x,p.y,p.z));
    }

public:
    bool paused=false;
    bool visible=true;

    void load(int area) {
        tick=0;
        zone={};
        profiles=behavior::readProfiles(area);
        random.seed(0x53540000u+area);
        actors.clear();
        models.clear();
        selected=-1;
        cemetery=area==behavior::GraveRise::area;
        if (cemetery && grave.state==behavior::GraveRise::State::Rising)
            grave={behavior::GraveRise::State::Released,0};
        // Repeatable preview rolls, independent of the renderer's random state.
        std::mt19937 rolls(0x53540000u+area);
        for (auto& placement:readCreatures(area)) {
            if (!behavior::passesChance(placement.chance,rolls()&32767u)) continue;
            if (placement.rawYaw==65535) {
                placement.rawYaw=(rolls()&32767u)>>3;
                placement.yaw=-placement.rawYaw*(2.f*PI/4096.f);
            }
            auto [it,created]=models.try_emplace(placement.model);
            if (created) it->second.load(placement.model);
            actors.push_back({placement,&it->second});
        }
    }

    bool blocksPlayer(Vector3 from,Vector3 to) const {
        if (!visible) return false;
        for (const auto& actor:actors) {
            const auto& a=actor.spawn;
            if (actor.active && creatureBody(a.position,profiles.at(a.kind)).blocks(from,to)) return true;
        }
        return false;
    }

    void step(Vector3 observer,const navigation::Grid& collision,const navigation::Grid& visual,
              int floorZone,bool walking,const navigation::Obstacles& obstacles,int gravePhase) {
        if (cemetery) grave.advance(gravePhase);
        zone.observe(floorZone);
        unsigned ordinal=0;
        for (auto& actor:actors) {
            auto& a=actor.spawn;
            auto& animation=actor.model->animation;
            const auto& profile=profiles.at(a.kind);
            if (cemetery && a.id==behavior::GraveRise::slot) {
                if (hidden(actor)) continue;
                if (grave.state==behavior::GraveRise::State::Rising) {
                    auto& brain=actor.brain;
                    brain.action=behavior::GraveRise::action;
                    const auto& action=profile.actions.at(brain.action);
                    brain.phase+=action.speed;
                    actor.cursor={size_t(action.clip),float(brain.phase)};
                    a.position.y=actor.initial.position.y-grave.depth/2048.f;
                    actor.active=true;
                    ++ordinal;
                    continue;
                }
            }
            auto sense=behavior::evaluate(a.position,observer,a.rawYaw,tick,ordinal);
            bool active=zone.active(a.zone,sense.horizontal,actor.active) &&
                (!walking || actor.active || behavior::canSpawn(a.id,sense.horizontal));
            if (!active && actor.active) {
                a=actor.initial;
                actor.brain={};
                actor.cursor={};
            }
            actor.active=active;
            if (!active) continue;
            ++ordinal;
            if (stepActor(a,actor.brain,profile,observer,sense,random,collision,visual,walking && visible,obstacles)) {
                int clip=profile.actions[actor.brain.action].clip;
                if (size_t(clip)<animation.count()) actor.cursor={size_t(clip)};
            }
            if (actor.brain.action>=0) actor.cursor.phase=float(actor.brain.phase);
            else if (profile.type!=65535) animation.advance(actor.cursor,1.f);
        }
        ++tick;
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

    void draw(Material material,bool wire,bool textures,const travel::Crossing& crossing,bool walking) {
        if (!visible) return;
        for (const auto& actor:actors) {
            if (hidden(actor)) continue;
            if (walking && !actor.active && profiles.at(actor.spawn.kind).type!=65535) continue;
            auto& m=*actor.model;
            if (m.animation.count()) {
                auto cursor=actor.cursor;
                if (crossing.active() && profiles.at(actor.spawn.kind).type==65535 &&
                    Vector3Equals(actor.spawn.cellOrigin,crossing.cell()) && m.animation.count()>=2)
                    cursor={crossing.arriving() ? 1u : 0u,crossing.phase()};
                m.animation.pose(cursor,m.corners,m.vertices);
                m.scene.updatePositions(m.vertices);
            }
            m.scene.draw(material,wire,transform(actor),textures);
        }
    }

    void report() const {
        if (cemetery) std::cout<<"Grave state "<<int(grave.state)<<" depth "<<grave.depth<<"\n";
        if (selected<0) return;
        const auto& a=actors[selected];
        std::cout << "Record " << a.spawn.id << ", zone " << a.spawn.zone << "/" << zone.current
                  << ", active " << a.active << ", alert " << a.brain.aware
                  << ", action index " << a.brain.action << ", contacts " << a.brain.hits << "\n";
    }

    void hud() const {
        DrawText(TextFormat("B: actors %d   N: inspect   Space: %s",int(actors.size()),
            paused?"resume":"pause"),20,74,16,SKYBLUE);
        for (const auto& actor:actors) if (actor.active && actor.brain.feedback>0 && visible) {
            DrawText("CONTACT",GetScreenWidth()/2-50,GetScreenHeight()-80,20,ORANGE);
            break;
        }
        if (selected>=0 && visible) {
            auto& a=actors[selected].spawn;
            auto& brain=actors[selected].brain;
            if (brain.action>=0)
                DrawText(TextFormat("%s   Action %02X   Angle %d   Range %.2f   Contacts %d",
                    brain.aware?"Alert":"Idle",profiles[a.kind].actions[brain.action].code,
                    brain.perception.angleError,brain.perception.horizontal/2048.f,int(brain.hits)),20,122,16,GOLD);
            DrawText(TextFormat("Record %d   Tile %d   Model %d   Zone %d/%d   %s",a.id,a.tile,a.slot,a.zone,zone.current,actors[selected].active?"active":"dormant"),20,98,16,LIGHTGRAY);
        }
    }
};
