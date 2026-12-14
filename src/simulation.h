#pragma once
#include "actions.h"
#include "placements.h"
#include "navigation.h"
#include <iostream>

inline navigation::Body creatureBody(Vector3 feet,const behavior::Profile& profile) {
    if (profile.type==65535) return {feet,0,0};
    return {feet,profile.radius/2048.f,profile.height/2048.f};
}

inline bool stepActor(CreaturePlacement& actor,behavior::Brain& brain,const behavior::Profile& profile,
                      Vector3 observer,behavior::Perception sense,std::mt19937& random,
                      const navigation::Grid& collision,const navigation::Grid& visual,bool solidObserver=false,
                      const navigation::Obstacles& obstacles={}) {
    // Approximate sight from the upper body, using the current door mesh.
    auto origin=actor.position;
    origin.y+=0.75f*profile.height/2048.f;
    bool visible=sense.update && profile.type!=65535 &&
        sense.horizontal<=profile.sight*256 && !collision.occludes(origin,observer) &&
        !obstacles.occludes(origin,observer);
    bool changed=brain.update(profile,actor.rawYaw,sense,random,visible);
    if (!sense.update || brain.action<0) return false;
    const auto& action=profile.actions.at(brain.action);
    auto contact=behavior::contact(action,brain.phase,sense,profile,observer.y,actor.position.y);
    if (!visible && contact==behavior::Contact::Hit) contact=behavior::Contact::OutOfReach;
    if (contact!=behavior::Contact::None) {
        brain.last=contact;
        if (contact==behavior::Contact::Hit) { ++brain.hits; brain.feedback=8; }
    }
    Vector3 delta=behavior::motion(action,brain.phase,brain.targetYaw,actor.rawYaw);
    actor.yaw=-actor.rawYaw*(2.f*PI/4096.f);
    if (delta.x || delta.z) {
        auto eye=actor.position;
        eye.y+=navigation::eyeHeight;
        auto body=creatureBody(actor.position,profile);
        auto feet=Vector3Subtract(observer,{0,navigation::eyeHeight,0});
        constexpr float creatureStepLimit=0.18f;
        eye=navigation::walk(collision,visual,eye,delta,[&](Vector3 from,Vector3 to) {
            if (obstacles.blocks(from,to,body.radius,body.height)) return true;
            // In the moving creature's frame the player travels in reverse.
            return solidObserver && body.blocks(feet,Vector3Add(feet,Vector3Subtract(from,to)));
        },creatureStepLimit);
        actor.position={eye.x,eye.y-navigation::eyeHeight,eye.z};
    }
    return changed;
}

// Exercise every record independently, including low-probability encounters.
inline int checkActors() {
    int transitions=0,contacts=0,active=0,noticed=0,moved=0,turned=0,objects=0,disabled=0;
    for (int area=0;area<48;++area) {
        if (!std::filesystem::exists(areaBlock(area,1))) continue;
        auto profiles=behavior::readProfiles(area);
        auto surface=readArea(area,5),world=readArea(area);
        navigation::Grid collision(surface),visual(world);
        std::mt19937 random(area);
        for (auto actor:readCreatures(area)) {
            if (!actor.chance) { ++disabled; continue; }
            auto& profile=profiles.at(actor.kind);
            auto initial=actor.position;
            int angle=actor.rawYaw;
            behavior::Brain brain;
            bool alert=false,walking=false,turning=false;
            for (unsigned tick=0;tick<300;++tick) {
                Vector3 observer=Vector3Add(initial,tick<150 ? Vector3{0.5f,0.5f,0.5f} : Vector3{-2,0.5f,-1});
                auto sense=behavior::evaluate(actor.position,observer,actor.rawYaw,tick,0);
                if (stepActor(actor,brain,profile,observer,sense,random,collision,visual)
                    && brain.stride>=0 && brain.action!=brain.stride) ++transitions;
                if (!std::isfinite(Vector3Length(actor.position))) throw std::runtime_error("Invalid actor position");
                alert |= brain.aware;
                walking |= Vector3Distance(initial,actor.position)>0.001f;
                turning |= actor.rawYaw!=angle;
            }
            if (profile.type==65535) {
                if (alert || walking || turning || brain.action>=0) throw std::runtime_error("Object ran creature logic");
                ++objects;
            } else {
                contacts+=brain.hits;
                ++active;
                noticed+=alert;
                moved+=walking;
                turned+=turning;
            }
        }
    }
    std::cout << active << " creature candidates, " << noticed << " alerted, " << moved << " moved, "
              << turned << " turned, " << objects << " objects, " << disabled << " disabled, " << transitions << " stride entries, " << contacts << " contacts\n";
    return (noticed && moved && turned && objects) ? 0 : 1;
}
