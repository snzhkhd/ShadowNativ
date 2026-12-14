#pragma once

#include <raylib.h>
#include <raymath.h>
#include <algorithm>
#include <cmath>

class Flight {
    float yaw = 0, pitch = 0, radius = 1;
    bool looking = false;

    Vector3 forward() const {
        return {std::sin(yaw)*std::cos(pitch), std::sin(pitch),
                -std::cos(yaw)*std::cos(pitch)};
    }

public:
    Camera3D camera{{0, 0, 3}, {0, 0, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};

    // Loaded vertices already have Y up. Reflect Z at the view boundary
    // so placements, animation, collision and AI retain the original XZ axes.
    Matrix view() const {
        auto render=camera;
        render.position.z=-render.position.z;
        render.target.z=-render.target.z;
        return MatrixMultiply(MatrixScale(1,1,-1),GetCameraMatrix(render));
    }

    Vector3 right() const {
        return {-std::cos(yaw),0,-std::sin(yaw)};
    }

    void frame(BoundingBox box, bool overview = false) {
        yaw = 0;
        pitch = overview ? -0.98f : -0.25f;
        radius = std::max(0.1f, 0.5f * Vector3Distance(box.min, box.max));
        // Fit a sphere around the box, including in portrait windows.
        const float aspect = IsWindowReady() && GetScreenHeight() > 0
            ? float(std::max(1, GetScreenWidth())) / GetScreenHeight() : 1.f;
        const float halfAngle = std::atan(std::tan(camera.fovy * DEG2RAD * 0.5f)
                                          * std::min(1.f, aspect));
        float distance = 1.1f * radius / std::sin(halfAngle);
        camera.target = Vector3Lerp(box.min, box.max, 0.5f);
        if (overview) {
            distance = 0.2f;
            const auto up = Vector3CrossProduct({1,0,0},forward());
            const float tangent = std::tan(camera.fovy * DEG2RAD * 0.5f);
            for (float x : {box.min.x,box.max.x})
                for (float y : {box.min.y,box.max.y})
                    for (float z : {box.min.z,box.max.z}) {
                        auto delta = Vector3Subtract({x,y,z},camera.target);
                        float margin = std::max(std::abs(delta.x)/aspect,
                                                std::abs(Vector3DotProduct(up,delta)));
                        distance = std::max(distance,1.15f*margin/tangent-Vector3DotProduct(forward(),delta));
                    }
        }
        camera.position = Vector3Subtract(camera.target, Vector3Scale(forward(), distance));
    }

    void place(Vector3 eye, float heading) {
        radius = 2.f;
        yaw = heading;
        pitch = 0;
        camera.position = eye;
        camera.target = Vector3Add(eye,forward());
    }

    void update(float dt, bool walking) {
        const bool focused = IsWindowFocused() && !IsWindowHidden();
        const bool held = focused && (walking ? !IsKeyDown(KEY_LEFT_ALT) : IsMouseButtonDown(MOUSE_BUTTON_RIGHT));
        if (held != looking) {
            looking = held;
            if (held) DisableCursor();
            else EnableCursor();
        } else if (held) {
            const auto delta = GetMouseDelta();
            yaw -= delta.x * 0.003f;
            pitch = std::clamp(pitch - delta.y * 0.003f, -1.55f, 1.55f);
        }
        if (!focused || (walking && !held)) return;

        const Vector3 front = forward();
        const auto axis = walking ? Vector3{std::sin(yaw),0,-std::cos(yaw)} : front;
        Vector3 movement = Vector3Add(
            Vector3Scale(axis, float(IsKeyDown(KEY_W) - IsKeyDown(KEY_S))),
            Vector3Scale(right(), float(IsKeyDown(KEY_D) - IsKeyDown(KEY_A))));
        if (!walking) movement.y += float(IsKeyDown(KEY_E) - IsKeyDown(KEY_Q));
        const bool fast = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        const float step = (walking ? 2.f : radius) * (fast ? 3.f : 0.6f) * std::clamp(dt, 0.f, 0.1f);
        camera.position = Vector3Add(camera.position,
                                     Vector3Scale(Vector3Normalize(movement), step));
        camera.target = Vector3Add(camera.position, Vector3Scale(front, radius));
    }
};
