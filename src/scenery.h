#pragma once
#include "events.h"
#include "morph.h"
#include <map>

// FDAT section four references shared scenery from MO.T in groups of three.
// Build one static batch per area. Keep these out of the walkable floor mesh.
struct Scenery {
    std::vector<Vector3> vertices;
    std::vector<TileVertex> corners;
    int count=0;

    explicit Scenery(int area) {
        std::map<int,std::vector<TileVertex>> models;
        for (auto& r:readEvents(area)) {
            auto half=[&](int p) { return int16_t(r[p]+256*r[p+1]); };
            int kind=half(4);
            // 218..222 are flat labels. Higher IDs include entrances and triggers.
            if (kind<0 || kind>=218) continue;
            auto [it,created]=models.try_emplace(kind);
            auto& mesh=it->second;
            if (created) {
                auto name=std::to_string(10000+kind*3).substr(1)+".bin";
                auto key=std::filesystem::path("models/ST/COM/MO")/name;
                auto file="assets/override"/key;
                if (!std::filesystem::exists(file)) file="assets"/key;
                auto positions=loadGeometry(file,&mesh);
                if (positions.empty()) throw std::runtime_error("Missing scenery model "+file.string());
                MorphPlayer animation;
                animation.load(file);
                if (animation.count()) {
                    animation.pose({},mesh,positions);
                    for (size_t j=0;j<mesh.size();++j) mesh[j].position=positions[j];
                }
            }
            Vector3 base{2.f*(r[0]-64)+half(8)/2048.f,
                         2.f*(64-r[1])-half(10)/2048.f,
                         2.f*(r[2]-64)+half(12)/2048.f};
            auto rotation=MatrixRotateY(-half(6)*(2.f*PI/4096.f));
            for (auto v:mesh) {
                vertices.push_back(Vector3Add(base,Vector3Transform(v.position,rotation)));
                corners.push_back(v);
            }
            ++count;
        }
    }
};
