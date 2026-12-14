#pragma once
#include "atlas.h"
#include <raymath.h>
#include <rlgl.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

// The GPU resource must be destroyed before the window closes.
class Scene {
    Mesh mesh{};
    Texture2D texture{};
public:
    BoundingBox bounds{};
    Scene() = default;
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    ~Scene() { if (texture.id) UnloadTexture(texture); if (mesh.vertices) UnloadMesh(mesh); }

    void upload(const std::vector<Vector3>& vertices, int area, const std::vector<TileVertex>& corners,
                const std::filesystem::path& tim = {},bool cutout=false) {
        if (vertices.empty() || vertices.size()%3 || vertices.size()>10000000)
            throw std::runtime_error("Invalid triangle list");
        if (mesh.vertices) UnloadMesh(mesh);
        mesh = {};
        if (texture.id) UnloadTexture(texture);
        texture = {};
        if (area>=0 || !tim.empty()) {
            AreaAtlas atlas(area,corners,false,tim,cutout);
            if (atlas.uv.size()!=vertices.size()) throw std::runtime_error("Mismatched texture coordinates");
            if (atlas.missingCorners < corners.size()) {
                Image image{atlas.pixels.data(),atlas.width,atlas.height,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
                texture = LoadTextureFromImage(image);
                if (!texture.id) throw std::runtime_error("Texture upload failed");
                mesh.texcoords = static_cast<float*>(MemAlloc(unsigned(vertices.size()*2*sizeof(float))));
                for (size_t i=0;i<vertices.size();++i) {
                    mesh.texcoords[i*2] = atlas.uv[i].x;
                    mesh.texcoords[i*2+1] = atlas.uv[i].y;
                }
            }
        }
        mesh.vertexCount = int(vertices.size());
        mesh.triangleCount = mesh.vertexCount/3;
        mesh.vertices = static_cast<float*>(MemAlloc(mesh.vertexCount*3*sizeof(float)));
        mesh.colors = static_cast<unsigned char*>(MemAlloc(mesh.vertexCount*4));
        bounds = {vertices.front(),vertices.front()};
        for (int i=0; i<mesh.vertexCount; i+=3) {
            const auto normal = Vector3Normalize(Vector3CrossProduct(
                Vector3Subtract(vertices[i+1],vertices[i]),Vector3Subtract(vertices[i+2],vertices[i])));
            const float light = 0.26f + 0.74f*std::abs(Vector3DotProduct(normal,{0.38f,0.84f,0.38f}));
            for (int j=i;j<i+3;++j) {
                const auto p = vertices[j];
                bounds.min = Vector3Min(bounds.min,p);
                bounds.max = Vector3Max(bounds.max,p);
                mesh.vertices[j*3] = p.x;
                mesh.vertices[j*3+1] = p.y;
                mesh.vertices[j*3+2] = p.z;
                if (texture.id) {
                    auto color = corners[j].color;
                    mesh.colors[j*4] = color.r;
                    mesh.colors[j*4+1] = color.g;
                    mesh.colors[j*4+2] = color.b;
                    mesh.colors[j*4+3] = 255;
                    continue;
                }
                mesh.colors[j*4] = static_cast<unsigned char>(223*light);
                mesh.colors[j*4+1] = static_cast<unsigned char>(206*light);
                mesh.colors[j*4+2] = static_cast<unsigned char>(173*light);
                mesh.colors[j*4+3] = 255;
            }
        }
        UploadMesh(&mesh,area<0);
    }

    void updatePositions(const std::vector<Vector3>& vertices) {
        if (vertices.size()!=size_t(mesh.vertexCount)) throw std::runtime_error("Unexpected vertex count");
        for (int i=0;i<mesh.vertexCount;++i) {
            mesh.vertices[3*i]=vertices[i].x;
            mesh.vertices[3*i+1]=vertices[i].y;
            mesh.vertices[3*i+2]=vertices[i].z;
        }
        UpdateMeshBuffer(mesh,0,mesh.vertices,mesh.vertexCount*3*sizeof(float),0);
    }

    void draw(Material material, bool wire, Matrix transform = MatrixIdentity(), bool textured = true) const {
        rlDisableBackfaceCulling();
        if (wire) rlEnableWireMode();
        auto& diffuse = material.maps[MATERIAL_MAP_DIFFUSE].texture;
        const auto original = diffuse;
        if (texture.id && !wire && textured) diffuse = texture;
        DrawMesh(mesh,material,transform);
        diffuse = original;
        if (wire) rlDisableWireMode();
        rlEnableBackfaceCulling();
    }
};
