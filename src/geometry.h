#pragma once

#include <filesystem>
#include <vector>
#include <raylib.h>

// Coordinates are in tile units, Y up. UVs are raw PSX texture page pixels.
struct TileVertex {
    Vector3 position;
    Vector2 uv;
    unsigned short clut;
    unsigned short page;
    bool textured;
    unsigned part = 0;
    unsigned vertexIndex = 0;
    Color color = WHITE;
};

std::vector<std::vector<TileVertex>> loadTexturedTiles(const std::filesystem::path& file);
std::vector<std::vector<Vector3>> loadTiles(const std::filesystem::path& file);
std::vector<Vector3> loadGeometry(const std::filesystem::path& file, std::vector<TileVertex>* corners = nullptr);
