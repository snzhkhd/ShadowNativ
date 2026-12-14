#include "travel.h"
#include "flight.h"
#include "navigation.h"
#include <iostream>
#include <random>

int main() {
    travel::Crossing crossing;
    travel::Passage door{};
    door.area=4;
    door.sourceCell={10,-6,2};
    door.returnDoor={0,0,0};
    crossing.start(door);
    int loads=0;
    for (int i=0;i<150;++i) {
        if (i==10) crossing.start({});
        if (auto dest=crossing.advance(1.f/60)) {
            if (dest->area!=4 || crossing.darkness()!=1 || !crossing.arriving()) return 12;
            ++loads;
        }
        if (!Vector3Equals(crossing.cell(),loads ? door.returnDoor : door.sourceCell)) return 13;
    }
    if (loads!=1 || crossing.active() || crossing.darkness()!=0) return 14;
    Flight camera;
    for (int i=0;i<8;++i) {
        Vector3 eye{3,2,-7};
        camera.place(eye,i*PI/4);
        auto view=camera.view();
        auto right=Vector3Transform(Vector3Add(eye,camera.right()),view);
        auto ahead=Vector3Transform(camera.camera.target,view);
        if (Vector3Distance(right,{1,0,0})>0.001f || Vector3Distance(ahead,{0,0,-1})>0.001f) return 11;
    }
    // Negative grid coordinates, a floor gap, overhead obstruction and a wall.
    const std::vector<Vector3> triangles{
        {-4,0,-4},{4,0,-4},{4,0,4}, {-4,0,-4},{4,0,4},{-4,0,4},
        {-2,0,-2},{-2,2,-2},{-2,0,2}, {-2,2,-2},{-2,2,2},{-2,0,2},
        {0,0.5f,0},{2,0.5f,0},{2,0.5f,2}
    };
    navigation::Grid grid(triangles);
    auto landed = navigation::land(grid,{-1,2,-1});
    if (!landed || std::abs(landed->y-navigation::eyeHeight)>0.001f) return 1;
    if (navigation::land(grid,{5,2,0}) || navigation::land(grid,{1,0.3f,0.25f})) return 2;
    auto stop = navigation::walk(grid,grid,*landed,{-4,0,0});
    if (stop.x<=-2 || stop.x>-1.7f) return 3;
    auto edge = navigation::walk(grid,grid,*landed,{8,0,0});
    if (edge.x>4 || edge.x<3.9f) return 4;
    navigation::Body body{{0,0,-1},0.25f,1.f};
    navigation::Obstacles obstacles{{body}};
    if (!obstacles.occludes({-1,.5f,-1},{1,.5f,-1}) ||
         obstacles.occludes({-1,2,-1},{1,2,-1}) ||
         obstacles.occludes({-1,.5f,-1},{-.5f,.5f,-1})) return 15;
    if (!grid.occludes({-3,1,-1},{-1,1,-1}) || grid.occludes({-1,1,-1},{-1,1,-1})) return 16;
    auto occupied=[&](Vector3 a,Vector3 b) { return body.blocks(a,b); };
    auto stopped=navigation::walk(grid,grid,*landed,{2,0,0},occupied);
    if (stopped.x>-.625f || stopped.x<-.71f) return 7;
    auto slide=navigation::walk(grid,grid,stopped,{.1f,0,-1},occupied);
    if (slide.z> -1.99f) return 8;
    if (body.blocks({-.1f,0,-1},{-.2f,0,-1})) return 9;
    if (body.blocks({-1,1,-1},{0,1,-1}) || body.blocks({-1,-1,-1},{0,-1,-1})) return 10;
    std::mt19937 rng(12345);
    std::uniform_real_distribution<float> sample(-6,6);
    for (int i=0;i<10000;++i) {
        Ray ray{{sample(rng),sample(rng),sample(rng)},
                Vector3Normalize({sample(rng),sample(rng),sample(rng)})};
        float expected = 8;
        for (size_t j=0;j<triangles.size();j+=3) {
            auto hit = GetRayCollisionTriangle(ray,triangles[j],triangles[j+1],triangles[j+2]);
            if (hit.hit) expected=std::min(expected,hit.distance);
        }
        if (std::abs(grid.nearest(ray,8).distance-expected)>0.0001f) return 5;
    }
    std::cout << "10000 ray queries matched exhaustive search\n";
}
