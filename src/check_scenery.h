#pragma once
#include "scenery.h"

// Integration checks against the local, unmodified area 4 data.
inline void checkCemetery(Scenery& scenery) {
    int pillars=0,rocks=0;
    if (scenery.motions.size()!=4) throw std::runtime_error("Missing cemetery animations");
    Camera3D eye{{14,navigation::eyeHeight,17.45f},{14,navigation::eyeHeight,16},{0,1,0},60,CAMERA_PERSPECTIVE};
    auto grave=scenery.nearby(eye);
    if (!grave || grave->record!=19 || grave->range!=1200) throw std::runtime_error("Grave interaction failed");
    eye.position.z=18-1201.f/2048;
    if (scenery.nearby(eye)) throw std::runtime_error("Grave interaction outside range");
    auto checkGates=[&]() {
        auto mesh=readArea(4,5,nullptr,nullptr,scenery.closedTiles());
        auto world=readArea(4);
        navigation::Grid grid(mesh),view(world);
        for (auto& m:scenery.motions) if (m.kind==16) {
            for (float sign:{-1.f,1.f}) {
                Vector3 pos{m.base.x,navigation::eyeHeight,m.base.z+sign*0.95f};
                auto target=Vector3Add(pos,{0,0,-sign});
                auto stop=navigation::walk(grid,view,pos,{0,0,-sign*1.9f});
                bool use=scenery.nearby({stop,target,{0,1,0},60,CAMERA_PERSPECTIVE})==&m;
                if (grid.occludes(pos,Vector3Add(pos,{0,0,-sign*1.9f}))!=m.closed())
                    throw std::runtime_error("Door visibility mismatch");
                bool crossed=(stop.z-m.base.z)*sign<0;
                if (crossed==m.closed() || use!=m.usable())
                    throw std::runtime_error("Door collision or interaction mismatch");
            }
        }
    };
    checkGates();
    {
        Scenery test(4);
        auto mesh=readArea(4,5,nullptr,nullptr,test.closedTiles());
        auto world=readArea(4);
        navigation::Grid grid(mesh),view(world);
        using Rise=behavior::GraveRise;
        Rise rise;
        auto approach=[&](int record,float x,float z) {
            Vector3 pos{x,navigation::eyeHeight,z-1.5f};
            for (int step=0;step<30;++step) {
                pos=navigation::walk(grid,view,pos,{0,0,.05f},
                    [&](Vector3 from,Vector3 to){return test.obstacles.blocks(from,to);});
                auto event=test.nearby({pos,{x,pos.y,z},{0,1,0},60,CAMERA_PERSPECTIVE});
                if (!event || event->record!=record) continue;
                event->playing=true;
                return pos;
            }
            throw std::runtime_error("Cannot approach grave "+std::to_string(record));
        };
        auto advance=[&](Vector3 pos) {
            test.update(1.f/30,pos);
            rise.advance(test.phaseOf(Rise::record));
        };
        auto pos=approach(12,18,16);
        for (int i=0;i<80;++i) advance(pos);
        if (test.phaseOf(12)!=4095 || rise.state!=Rise::State::Waiting)
            throw std::runtime_error("Wrong grave released skeleton");
        pos=approach(19,14,18);
        for (int tick=1;tick<=51;++tick) {
            advance(pos);
            auto expected=tick<43 ? Rise::State::Waiting :
                tick<=50 ? Rise::State::Rising : Rise::State::Released;
            if (rise.state!=expected || (tick>=43 && tick<=50 && rise.depth!=(50-tick)*384))
                throw std::runtime_error("Skeleton release timing mismatch");
        }
        Scenery restored(4,test.activated());
        rise.advance(restored.phaseOf(Rise::record));
        if (rise.state!=Rise::State::Released || restored.nearby({pos,{14,pos.y,18},{0,1,0},60,CAMERA_PERSPECTIVE}))
            throw std::runtime_error("Grave reset after returning");
    }
    auto graveFloor=[&](const Scenery& state) {
        auto mesh=readArea(4,5,nullptr,nullptr,state.closedTiles());
        navigation::Grid grid(mesh);
        auto hit=grid.nearest({{14,1,18},{0,-1,0}},4);
        auto world=readArea(4);
        navigation::Grid view(world);
        navigation::ShaftDrop shaft;
        Vector3 pos{18,navigation::eyeHeight,15};
        for (int i=0;i<20 && !shaft.falling;++i)
            pos=navigation::walk(grid,view,pos,{0,0,.05f},navigation::NoBodies{},navigation::stepHeight,&shaft);
        bool open=state.phaseOf(12)>=0xc00;
        if (shaft.falling!=open) throw std::runtime_error("Grave shaft entry mismatch");
        for (int i=0;i<60;++i) pos.y=shaft.step(pos.y);
        if (open && (shaft.falling || std::abs(pos.y-navigation::eyeHeight+4)>.001f))
            throw std::runtime_error("Grave shaft landing mismatch");
        if (open) {
            auto exit=navigation::walk(grid,view,pos,{0,0,1.5f});
            if (exit.z-pos.z<1.f) throw std::runtime_error("Stuck under grave");
        }
        return hit.distance;
    };
    auto closedDepth=graveFloor(scenery);
    auto original=scenery.vertices;
    for (auto& motion:scenery.motions) motion.playing=true;
    for (int tick=0;tick<32;++tick) scenery.update(1.f/30,{15,1,18});
    checkGates();
    for (int tick=32;tick<80;++tick) scenery.update(1.f/30,{15,1,18});
    for (auto& motion:scenery.motions) {
        auto end=motion.first+scenery.models.at(motion.kind).mesh.size();
        float change=0;
        for (size_t j=motion.first;j<end;++j)
            change=std::max(change,Vector3Distance(original[j],scenery.vertices[j]));
        if (change<0.01f) throw std::runtime_error("Stationary event model");
        if (motion.mode==0xfc && (motion.phase!=4095 || motion.usable()))
            throw std::runtime_error("Grave did not latch");
    }
    for (int tick=0;tick<150;++tick) scenery.update(1.f/30,{0,1,0});
    for (auto& motion:scenery.motions)
        if (motion.usable()!=(motion.mode==0xff)) throw std::runtime_error("Invalid object reset");
    checkGates();
    Scenery revisit(4,scenery.activated());
    if (closedDepth>=graveFloor(revisit)) throw std::runtime_error("Grave floor did not change");
    if (revisit.activated().count()!=2) throw std::runtime_error("Lost grave state");
    for (auto& motion:revisit.motions)
        if (motion.mode==0xfc && motion.phase!=4095) throw std::runtime_error("Lost open pose");
    for (auto& body:scenery.obstacles.bodies) {
        pillars+=body.radius==0.125f;
        rocks+=body.radius==0.25f;
        auto from=Vector3Add(body.feet,{1,0,0});
        if (!body.blocks(from,body.feet) || body.blocks(body.feet,from))
            throw std::runtime_error("Invalid scenery collision");
    }
    if (pillars!=8 || rocks!=5) throw std::runtime_error("Missing cemetery obstacles");
}
