#include "scenery.h"
#include "travel.h"
#include "flight.h"
#include "morph.h"
#include "atlas.h"
#include "scene.h"
#include "population.h"
#include <iostream>
#include <string>

namespace fs = std::filesystem;

int main(int argc, char** argv) try {
    const std::string option = argc>1 ? argv[1] : "0";
    if (option=="--check-actors") return checkActors();
    if (option=="--export-pages") {
        SetTraceLogLevel(LOG_WARNING);
        for (int i=0;i<48;++i) if (fs::exists(areaBlock(i,1))) {
            std::vector<TileVertex> corners;
            readArea(i,4,&corners);
            AreaAtlas atlas(i,corners,true);
            std::cout << "Exported area " << i << '\n';
        }
        return 0;
    }
    if (option=="--check-all") {
        int count=0,placements=0,props=0,missing=0;
        for (int i=0;i<48;++i) if (fs::exists(areaBlock(i,1))) {
            std::cout << "Area " << i << " " << readArea(i).size()/3 << " triangles\n";
            readArea(i,5);
            std::vector<TileVertex> corners;
            readArea(i,4,&corners);
            AreaAtlas atlas(i,corners);
            Scenery scenery(i);
            props+=scenery.count;
            if (i==4) {
                int pillars=0,rocks=0;
                if (scenery.motions.size()!=4) throw std::runtime_error("Missing cemetery animations");
                auto original=scenery.vertices;
                for (auto& motion:scenery.motions) motion.playing=true;
                for (int tick=0;tick<80;++tick) scenery.update(1.f/30,{15,1,18});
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
                Scenery revisit(i,scenery.activated());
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
            if (!scenery.corners.empty()) {
                AreaAtlas objectAtlas(i,scenery.corners);
                missing+=objectAtlas.missingCorners;
                std::cout<<"Scenery "<<i<<" "<<scenery.count<<" missing "<<objectAtlas.missingCorners<<"/"<<scenery.corners.size()<<"\n";
            }
            auto profiles=behavior::readProfiles(i);
            for (const auto& actor:readCreatures(i)) {
                if (size_t(actor.kind)>=profiles.size()) throw std::runtime_error("Invalid kind");
                if (!fs::is_regular_file(actor.model)) throw std::runtime_error(actor.model.string());
                ++placements;
            }
            ++count;
        }
        std::cout<<props<<" props, "<<missing<<" missing UVs\n";
        const auto surface = readArea(0,5);
        auto visual = readArea(0);
        navigation::Grid collision(surface), fallback(visual);
        auto start = navigation::spawn;
        auto forward = navigation::walk(collision,fallback,start,{1,0,0});
        auto blocked = navigation::walk(collision,fallback,start,{-1,0,0});
        if (std::abs(forward.x-start.x-1)>0.001f || std::abs(forward.y-start.y)>0.001f ||
            blocked.x<=-6.f || blocked.x>=start.x)
            throw std::runtime_error("Entrance passage check failed");
        for (float stride:{0.02f,0.1f,0.5f}) {
            auto eye=start;
            int steps=int(std::round(5.5f/stride));
            for (int i=0;i<steps;++i) eye=navigation::walk(collision,fallback,eye,{stride,0,0});
            if (Vector3Distance(eye,{0,start.y-2,start.z})>0.001f)
                throw std::runtime_error("Tower staircase descent failed");
            for (int i=0;i<steps;++i) eye=navigation::walk(collision,fallback,eye,{-stride,0,0});
            if (Vector3Distance(eye,start)>0.001f)
                throw std::runtime_error("Tower staircase ascent failed");
        }
        Flight entrance;
        auto corner=navigation::walk(collision,fallback,start,{15.5f,0,0});
        entrance.place(corner,PI/2);
        auto right=entrance.right();
        auto leftPath=navigation::walk(collision,fallback,corner,Vector3Scale(right,-3));
        auto wall=navigation::walk(collision,fallback,corner,Vector3Scale(right,3));
        if (std::abs(corner.x-10)>0.001f || leftPath.z<0.99f ||
            Vector3Distance(wall,corner)>0.4f || Vector3Transform(leftPath,entrance.view()).x>-2.99f)
            throw std::runtime_error("Expected a left turn at the first corridor");
        auto towerDoors=travel::passages(0);
        auto exit=travel::nearby(towerDoors,leftPath,Vector3Add(leftPath,{0,0,1}));
        if (!exit || exit->area!=4 || travel::nearby(towerDoors,leftPath,corner))
            throw std::runtime_error("First door interaction failed");
        auto hallDoors=travel::passages(4);
        auto back=travel::nearby(hallDoors,Vector3Subtract(exit->eye,{0,0,1}),{0,0,0});
        if (!back || back->area!=0 || Vector3Distance(back->eye,{10,corner.y,0})>0.01f)
            throw std::runtime_error("Tower return passage failed");
        std::array<std::vector<travel::Passage>,48> routes;
        for (int i=0;i<48;++i) if (fs::exists(areaBlock(i,1))) routes[i]=travel::passages(i);
        int links=0,returns=0,animatedDoors=0;
        for (int i=0;i<48;++i) if (fs::exists(areaBlock(i,1))) {
            auto mesh=readArea(i,5),geometry=readArea(i);
            navigation::Grid grid(mesh),walls(geometry);
            auto placements=readCreatures(i);
            auto definitions=behavior::readProfiles(i);
            auto barriers=Scenery(i).obstacles;
            for (auto& door:routes[i]) {
                for (auto& actor:placements) {
                    if (!Vector3Equals(actor.cellOrigin,door.sourceCell) || definitions.at(actor.kind).type!=65535) continue;
                    MorphPlayer animation;
                    animation.load(actor.model);
                    if (animation.count()<2) continue;
                    std::vector<TileVertex> corners;
                    auto end=loadGeometry(actor.model,&corners),begin=end;
                    animation.pose({0,4096},corners,end);
                    animation.pose({1,0},corners,begin);
                    for (size_t j=0;j<end.size();++j)
                        if (Vector3Distance(end[j],begin[j])>0.01f)
                            throw std::runtime_error("Door clips do not meet: "+actor.model.string());
                    ++animatedDoors;
                    break;
                }
                ++links;
                auto& dest=routes[door.area];
                auto pos=Vector3Subtract(door.door,Vector3Scale(door.approach,2));
                for (auto& other:dest) {
                    if (other.area!=i || Vector3Distance(other.eye,Vector3Add(pos,{0,navigation::eyeHeight,0}))>0.31f) continue;
                    auto stop=navigation::walk(grid,walls,other.eye,Vector3Scale(door.approach,3),
                        [&](Vector3 from,Vector3 to) {return barriers.blocks(from,to) || travel::blocks(routes[i],from,to);});
                    if (travel::nearby(routes[i],stop,Vector3Add(stop,door.approach))==&door) ++returns;
                    else std::cout<<"Passage blocked "<<i<<" to "<<door.area<<"\n";
                    break;
                }
            }
        }
        std::cout<<animatedDoors<<" animated doors, "<<links<<" passages, "<<returns<<" return approaches\n";
        if (links!=returns) throw std::runtime_error("Door return approach failed");
        int models=0, textured=0, animated=0, clips=0;
        for (const auto& entry : fs::recursive_directory_iterator("assets/models")) {
            if (entry.path().extension()!=".bin") continue;
            std::vector<TileVertex> corners;
            if (loadGeometry(entry.path(),&corners).empty()) throw std::runtime_error(entry.path().string());
            auto tim = creatureTexture(entry.path());
            if (!tim.empty()) {
                AreaAtlas atlas(-1,corners,false,tim);
                if (atlas.missingCorners) std::cout << entry.path() << " missing " << atlas.missingCorners << "/" << corners.size() << "\n";
                if (atlas.missingCorners < corners.size()) ++textured;
            }
            MorphPlayer player;
            player.load(entry.path());
            if (player.count()) {
                ++animated;
                std::vector<Vector3> preview;
                for (size_t c=0;c<player.count();++c) {
                    for (int phase=0;phase<=4096;phase+=512) {
                        player.pose({c,float(phase)},corners,preview);
                        for (auto v:preview) if (!std::isfinite(Vector3LengthSqr(v)) || Vector3LengthSqr(v)>10000.f)
                            throw std::runtime_error("Invalid animated bounds: "+entry.path().string());
                    }
                    player.next();
                    ++clips;
                }
            }
            ++models;
        }
        std::cout << placements << " actor records\n";
        std::cout << animated << " animated models, " << clips << " clips\n";
        std::cout << count << " areas, " << models << " models, " << textured << " with creature textures\n";
        return count && models ? 0 : 1;
    }
    const bool model = option=="--model";
    if (model && argc<3) throw std::runtime_error("Specify a model block");
    int area = model ? -1 : std::stoi(option);
    if (!model && (area<0 || area>=48)) throw std::runtime_error("Invalid area");
    int next = model ? 3 : 2;
    const std::string command = argc>next ? argv[next] : "";
    std::vector<TileVertex> corners;
    fs::path modelFile;
    std::vector<fs::path> siblings;
    if (model) {
        modelFile=fs::absolute(argv[2]).lexically_normal();
        for (const auto& file:fs::directory_iterator(modelFile.parent_path()))
            if (file.is_regular_file() && file.path().extension()==".bin" && !creatureTexture(file.path()).empty())
                siblings.push_back(file.path());
        if (std::find(siblings.begin(),siblings.end(),modelFile)==siblings.end()) siblings.push_back(modelFile);
        std::sort(siblings.begin(),siblings.end());
    }
    auto tim = model ? creatureTexture(modelFile) : fs::path{};
    auto vertices = model ? loadGeometry(modelFile,&corners) : readArea(area,4,&corners);
    if (vertices.empty()) throw std::runtime_error("No valid triangles");
    std::cout << vertices.size()/3 << " triangles\n";
    if (command=="--check") return 0;
    MorphPlayer player;
    if (model) player.load(modelFile);
    const bool doorCapture=command=="--door-capture" || command=="--opening-capture";
    const bool capture = doorCapture || command=="--grave-use" || command=="--graves-capture" || command=="--scenery-capture" || command=="--turn-capture" || command=="--capture" || command=="--spawn-capture" || command=="--creature-capture";
    const int captureTick = command=="--creature-capture" && argc>next+2 ? std::stoi(argv[next+2]) :
        capture && model && argc>next+1 ? std::stoi(argv[next+1]) : 0;
    if (captureTick<0 || captureTick>3600) throw std::runtime_error("Invalid capture tick");
    SetConfigFlags(capture ? FLAG_WINDOW_HIDDEN : FLAG_WINDOW_RESIZABLE);
    InitWindow(1200,800,"Shadow Tower | Native");
    if (!IsWindowReady()) return 2;
    SetTargetFPS(60);
    rlSetClipPlanes(0.005,1500);
    {
        Scene scene;
        std::optional<Scene> objects;
        Material material = LoadMaterialDefault();
        // Discard holes before depth writes so actors remain visible through railings.
        Material sceneryMaterial=LoadMaterialDefault();
        sceneryMaterial.shader=LoadShaderFromMemory(nullptr,R"glsl(#version 330
            in vec2 fragTexCoord;
            in vec4 fragColor;
            uniform sampler2D texture0;
            out vec4 finalColor;
            void main() {
                vec4 pixel=texture(texture0,fragTexCoord);
                if (pixel.a<0.5) discard;
                finalColor=pixel*fragColor;
            }
        )glsl");
        Flight flight;
        bool textures = true, wire = false, secondary = false, walking = false;
        auto visual = vertices;
        std::vector<unsigned char> zones;
        auto surface = model ? std::vector<Vector3>{} : readArea(area,5,nullptr,&zones);
        std::optional<navigation::Grid> collision, fallback;
        Population population;
        std::optional<Scenery> props;
        std::array<Scenery::Memory,48> objectMemory{};
        std::vector<travel::Passage> doors;
        auto indexArea = [&]() {
            population.load(area);
            auto& scenery=props.emplace(area,objectMemory.at(area));
            objects.reset();
            if (!scenery.vertices.empty())
                objects.emplace().upload(scenery.vertices,area,scenery.corners,{},true);
            doors=travel::passages(area);
            travel::blackOutPortals(doors,visual,corners);
            collision.emplace(surface);
            fallback.emplace(visual);
        };
        if (!model) indexArea();
        scene.upload(vertices,area,corners,tim);
        flight.frame(player.bounds(scene.bounds,corners),!model);
        auto spawnPlayer = [&]() {
            flight.place(navigation::spawn,PI/2);
            walking=true;
        };
        if (argc==1 || (area==0 && command=="--spawn-capture")) spawnPlayer();
        if (area==0 && command=="--turn-capture") {
            auto eye=navigation::walk(*collision,*fallback,navigation::spawn,{13.5f,0,0});
            flight.place(eye,PI/2+0.20f);
            walking=true;
        }
        if (area==0 && doorCapture) {
            auto corner=navigation::walk(*collision,*fallback,navigation::spawn,{15.5f,0,0});
            flight.place(navigation::walk(*collision,*fallback,corner,{0,0,3}),PI);
            walking=true;
        }
        if (area==4 && command=="--scenery-capture") {
            flight.place({0,navigation::eyeHeight,13},PI);
            walking=true;
        }
        if (area==4 && command=="--graves-capture") {
            flight.place({14.f,navigation::eyeHeight,14},PI-0.27f);
            walking=true;
        }
        if (area==4 && command=="--grave-use") {
            flight.place({14,navigation::eyeHeight,16.6f},PI);
            walking=true;
            auto* grave=props->nearby(flight.camera,*collision);
            if (!grave || grave->kind!=28) throw std::runtime_error("Grave is not accessible");
            grave->playing=true;
            for (int tick=0;tick<80;++tick) props->update(1.f/30,flight.camera.position);
            objects->updatePositions(props->vertices);
        }
        bool debug=!walking;
        travel::Crossing crossing;
        int frame=0;
        while (!WindowShouldClose()) {
            if (IsKeyPressed(KEY_F1)) debug=!debug;
            int step = crossing.active() ? 0 : IsKeyPressed(KEY_RIGHT)-IsKeyPressed(KEY_LEFT);
            if (model && step) {
                int index=int(std::find(siblings.begin(),siblings.end(),modelFile)-siblings.begin());
                int total=int(siblings.size());
                modelFile=siblings[(index+step+total)%total];
                tim=creatureTexture(modelFile);
                vertices=loadGeometry(modelFile,&corners);
                player.load(modelFile);
                scene.upload(vertices,area,corners,textures ? tim : fs::path{});
                flight.frame(player.bounds(scene.bounds,corners));
            }
            if (walking && !secondary && !step && !crossing.active() && (IsKeyPressed(KEY_E) || (doorCapture && frame==0))) {
                if (auto door=travel::nearby(doors,flight.camera.position,flight.camera.target))
                    crossing.start(*door);
                else if (auto* object=props->nearby(flight.camera,*collision))
                    object->playing=true;
            }
            auto destination=crossing.advance(doorCapture ? 1.f/30 : GetFrameTime());
            if (!model && (step || destination)) {
                objectMemory.at(area)=props->activated();
                if (destination) area=destination->area;
                else do { area = (area+step+48)%48; } while (!fs::exists(areaBlock(area,1)));
                surface = readArea(area,5,nullptr,&zones);
                visual = readArea(area,4,&corners);
                indexArea();
                vertices = secondary ? surface : visual;
                scene.upload(vertices,secondary || !textures ? -1 : area,corners);
                if (destination) {
                    flight.place(destination->eye,destination->heading);
                    std::cout<<"Entered area "<<area<<'\n';
                } else {
                    debug=true;
                    walking=false;
                    flight.frame(player.bounds(scene.bounds,corners),true);
                }
            }
            if (!model && !crossing.active() && IsKeyPressed(KEY_C)) {
                secondary = !secondary;
                vertices = secondary ? surface : visual;
                scene.upload(vertices,secondary || !textures ? -1 : area,corners);
            }
            if ((!model || !tim.empty()) && !secondary && IsKeyPressed(KEY_T)) {
                textures = !textures;
                scene.upload(vertices,textures ? area : -1,corners,textures ? tim : fs::path{});
            }
            if ((!model || !tim.empty()) && !secondary && textures && IsKeyPressed(KEY_R))
                scene.upload(vertices,area,corners,tim);
            if (!crossing.active() && IsKeyPressed(KEY_F)) {
                debug = true;
                walking = false;
                flight.frame(player.bounds(scene.bounds,corners),!model);
            }
            if (area==0 && !crossing.active() && IsKeyPressed(KEY_HOME)) spawnPlayer();
            if (!model && !crossing.active() && IsKeyPressed(KEY_G)) {
                if (walking) { walking=false; debug=true; }
                else if (auto eye = navigation::land(*collision,flight.camera.position)) {
                    flight.camera.target = Vector3Add(flight.camera.target,Vector3Subtract(*eye,flight.camera.position));
                    flight.camera.position = *eye;
                    walking = true;
                }
            }
            if (!model) {
                if (IsKeyPressed(KEY_B)) population.visible=!population.visible;
                if (IsKeyPressed(KEY_SPACE)) population.paused=!population.paused;
                if ((!crossing.active() && IsKeyPressed(KEY_N)) || command=="--creature-capture") {
                    int target=argc>next+1 ? std::max(0,std::stoi(argv[next+1])) : -1;
                    if (population.focus(flight,*fallback,target)) { walking=false; debug=true; }
                }
            }
            if (IsKeyPressed(KEY_TAB)) wire = !wire;
            auto old = flight.camera.position;
            if (!crossing.active()) flight.update(GetFrameTime(),walking);
            if (walking) {
                auto delta = Vector3Subtract(flight.camera.position,old);
                auto eye = navigation::walk(*collision,*fallback,old,{delta.x,0,delta.z},
                    [&](Vector3 from,Vector3 to) { return !secondary && (travel::blocks(doors,from,to) || props->obstacles.blocks(from,to) || population.blocksPlayer(from,to)); });
                auto correction = Vector3Subtract(eye,flight.camera.position);
                flight.camera.target = Vector3Add(flight.camera.target,correction);
                flight.camera.position = eye;
            }
            if (player.count()) {
                if (IsKeyPressed(KEY_SPACE)) player.paused = !player.paused;
                if (IsKeyPressed(KEY_N)) {
                    player.next();
                    flight.frame(player.bounds(scene.bounds,corners));
                }
                for (int tick=0;tick<captureTick;++tick)
                    player.sample(1.f/30,corners,vertices);
                player.sample(capture ? 0.f : GetFrameTime(),corners,vertices);
                scene.updatePositions(vertices);
            }
            if (!model) {
                if (objects && !population.paused && props->update(GetFrameTime(),flight.camera.position))
                    objects->updatePositions(props->vertices);
                size_t triangle=0;
                Ray down{flight.camera.position,{0,-1,0}};
                auto hit=collision->nearest(down,4.f,&triangle);
                int zone=hit.hit ? zones.at(triangle) : 255;
                if (capture) {
                    int steps=walking ? (doorCapture ? 1 : 5) : captureTick;
                    for (int tick=0;tick<steps;++tick)
                        population.update(1.f/30,flight.camera.position,*collision,*fallback,zone,walking,props->obstacles);
                    population.report();
                } else population.update(GetFrameTime(),flight.camera.position,*collision,*fallback,zone,walking && !secondary,props->obstacles);
            }
            BeginDrawing();
            ClearBackground(crossing.active() ? BLACK : Color{21,25,31,255});
            BeginMode3D(flight.camera);
            rlSetMatrixModelview(flight.view());
            scene.draw(material,wire);
            if (objects && !secondary) objects->draw(sceneryMaterial,wire,MatrixIdentity(),textures);
            if (!model && !secondary) population.draw(material,wire,textures,crossing,walking);
            EndMode3D();
            const char* prompt=nullptr;
            if (!crossing.active() && walking && !secondary) {
                if (travel::nearby(doors,flight.camera.position,flight.camera.target)) prompt="[E]  Enter";
                else if (props->nearby(flight.camera,*collision)) prompt="[E]  Use";
            }
            if (prompt) {
                int x=GetScreenWidth()/2,y=GetScreenHeight()-90;
                DrawRectangle(x-80,y-7,160,36,Fade(BLACK,0.75f));
                DrawText(prompt,x-MeasureText(prompt,20)/2,y,20,RAYWHITE);
            }
            if (debug) {
                if (!model) population.hud();
                DrawText(TextFormat("%s   /   %i triangles",model ? (modelFile.filename().string()+"   [Left / Right]").c_str() : ("Area "+std::to_string(area)+"   [Left / Right]").c_str(),int(vertices.size()/3)),20,18,20,RAYWHITE);
                if (player.count()) DrawText(TextFormat("N: clip %d/%d    Space: %s    T: textures",
                    int(player.current()+1),int(player.count()),player.paused?"resume":"pause"),20,48,16,SKYBLUE);
                if (!model) DrawText(TextFormat("G: walk/fly    T: textures    R: reload    C: FDAT %d    %s    XYZ  %.2f  %.2f  %.2f",
                    secondary ? 5 : 4, walking ? "Walk" : "Flight",flight.camera.position.x,
                    flight.camera.position.y,flight.camera.position.z),20,48,16,SKYBLUE);
                DrawText(walking ? "Mouse look    WASD move    Shift run    Left Alt cursor    F1 hide info    G fly" : "RMB look    WASD move    Q/E height    Shift boost    F frame    Tab wire    Home spawn (area 0)",20,GetScreenHeight()-32,16,LIGHTGRAY);
            }
            if (crossing.active()) DrawRectangle(0,0,GetScreenWidth(),GetScreenHeight(),Fade(BLACK,crossing.darkness()));
            bool snapshot=capture && (!doorCapture || frame==(command=="--opening-capture" ? 20 : 65));
            if (snapshot) TakeScreenshot("scene.png");
            EndDrawing();
            if (snapshot) break;
            if (doorCapture) ++frame;
        }
        UnloadMaterial(sceneryMaterial);
        UnloadMaterial(material);
    }
    CloseWindow();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
