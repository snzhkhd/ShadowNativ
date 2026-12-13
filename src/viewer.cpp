#include <raylib.h>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    const fs::path root = argc > 1 ? argv[1] : "assets";
    const auto base = root / "png";
    if (!fs::is_directory(base)) {
        std::cerr << "Missing " << base << "\n";
        return 1;
    }
    std::vector<fs::path> paths;
    for (const auto& file : fs::recursive_directory_iterator(base))
        if (file.is_regular_file() && file.path().extension() == ".png")
            paths.push_back(file.path().lexically_relative(base));
    if (paths.empty()) return 1;
    std::sort(paths.begin(), paths.end());
    auto resolve = [&](const fs::path& key) {
        const auto mod = root / "override" / key;
        return (fs::is_regular_file(mod) ? mod : base / key).string();
    };
    if (argc > 2 && std::string(argv[2]) == "--check") {
        SetTraceLogLevel(LOG_WARNING);
        for (const auto& key : paths) {
            Image image = LoadImage(resolve(key).c_str());
            if (!image.data) return 2;
            UnloadImage(image);
        }
        std::cout << paths.size() << " images verified\n";
        return 0;
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(960, 640, "Shadow Tower | Texture browser");
    SetWindowMinSize(480, 320);
    SetTargetFPS(60);
    int current = 0, loaded = -1;
    const int count = static_cast<int>(paths.size());
    Texture2D texture{};
    while (!WindowShouldClose()) {
        int step = IsKeyPressed(KEY_RIGHT) - IsKeyPressed(KEY_LEFT);
        step += 50 * (IsKeyPressed(KEY_PAGE_DOWN) - IsKeyPressed(KEY_PAGE_UP));
        current = ((current + step) % count + count) % count;
        if (current != loaded || IsKeyPressed(KEY_R)) {
            if (texture.id) UnloadTexture(texture);
            texture = LoadTexture(resolve(paths[current]).c_str());
            loaded = current;
        }
        const float w = float(GetScreenWidth()), h = float(GetScreenHeight());
        BeginDrawing();
        ClearBackground({22,24,29,255});
        DrawText(paths[current].generic_string().c_str(), 20, 16, 20, RAYWHITE);
        if (texture.id) {
            float scale = std::min((w-48)/texture.width, (h-112)/texture.height);
            if (scale >= 1) scale = float(int(scale));
            DrawTextureEx(texture, {(w-texture.width*scale)/2,(h-texture.height*scale)/2},0,scale,WHITE);
        }
        DrawText(TextFormat("%d/%d   %dx%d   Arrows: browse   PgUp/PgDn: 50   R: reload",
                            current+1,count,texture.width,texture.height),16,int(h)-32,16,LIGHTGRAY);
        EndDrawing();
    }
    if (texture.id) UnloadTexture(texture);
    CloseWindow();
}
