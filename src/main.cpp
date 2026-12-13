#include "flight.h"
#include "area.h"
#include "scene.h"
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char** argv) try {
    const std::string option = argc>1 ? argv[1] : "0";
    if (option=="--check-all") {
        int count=0;
        for (int i=0;i<48;++i) if (fs::exists(areaBlock(i,1))) {
            std::cout << "Area " << i << " " << readArea(i).size()/3 << " triangles\n";
            ++count;
        }
        int models=0;
        for (const auto& entry : fs::recursive_directory_iterator("assets/models")) {
            if (entry.path().extension()!=".bin") continue;
            if (loadGeometry(entry.path()).empty()) throw std::runtime_error(entry.path().string());
            ++models;
        }
        std::cout << count << " areas, " << models << " models\n";
        return count && models ? 0 : 1;
    }
    const bool model = option=="--model";
    if (model && argc<3) throw std::runtime_error("Specify a model block");
    int area = model ? -1 : std::stoi(option);
    if (!model && (area<0 || area>=48)) throw std::runtime_error("Invalid area");
    int next = model ? 3 : 2;
    const std::string command = argc>next ? argv[next] : "";
    auto vertices = model ? loadGeometry(argv[2]) : readArea(area);
    if (vertices.empty()) throw std::runtime_error("No valid triangles");
    std::cout << vertices.size()/3 << " triangles\n";
    if (command=="--check") return 0;
    const bool capture = command=="--capture";
    SetConfigFlags(capture ? FLAG_WINDOW_HIDDEN : FLAG_WINDOW_RESIZABLE);
    InitWindow(1200,800,"Shadow Tower | Native");
    if (!IsWindowReady()) return 2;
    SetTargetFPS(60);
    rlSetClipPlanes(0.005,1500);
    {
        Scene scene;
        scene.upload(vertices);
        Material material = LoadMaterialDefault();
        Flight flight;
        flight.frame(scene.bounds,!model);
        bool wire = false;
        while (!WindowShouldClose()) {
            int step = IsKeyPressed(KEY_RIGHT)-IsKeyPressed(KEY_LEFT);
            if (!model && step) {
                do { area = (area+step+48)%48; } while (!fs::exists(areaBlock(area,1)));
                vertices = readArea(area);
                scene.upload(vertices);
                flight.frame(scene.bounds,!model);
            }
            if (IsKeyPressed(KEY_F)) flight.frame(scene.bounds,!model);
            // New game XYZ from sub_8003E874, eye offset from sub_8003E734.
            // Assume zero temporary height corrections and look toward +X.
            if (area==0 && IsKeyPressed(KEY_HOME))
                flight.place({-6.f,(1600.f-0x5C0)/2048.f,-2.f},PI/2);
            if (IsKeyPressed(KEY_TAB)) wire = !wire;
            flight.update(GetFrameTime());
            BeginDrawing();
            ClearBackground({21,25,31,255});
            BeginMode3D(flight.camera);
            scene.draw(material,wire);
            EndMode3D();
            DrawText(TextFormat("%s   /   %i triangles",model ? argv[2] : ("Area "+std::to_string(area)+"   [Left / Right]").c_str(),int(vertices.size()/3)),20,18,20,RAYWHITE);
            DrawText("RMB look    WASD move    Q/E height    Shift boost    F frame    Tab wire    Home spawn (area 0)",20,GetScreenHeight()-32,16,LIGHTGRAY);
            if (capture) TakeScreenshot("scene.png");
            EndDrawing();
            if (capture) break;
        }
        UnloadMaterial(material);
    }
    CloseWindow();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}

