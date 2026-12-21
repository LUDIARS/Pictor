#pragma once
#include "ray_scene.h"
#include <array>

struct GLFWwindow;

namespace pictor_fbx_viewer {
class WalkCamera {
public:
    using Vec = std::array<float, 3>;
    void initialize(const float* eye, const float* target, std::vector<std::array<float,4>> geometry);
    void update(GLFWwindow* window, float dt);
    void view(float* eye, float* center) const;
    void reset();
private:
    float ray(const Vec& origin, const Vec& dir, float limit) const;
    void step(float dx, float dz);
    std::vector<std::array<float,4>> geometry_;
    Vec start_{}, position_{};
    float start_yaw_=0, start_pitch_=0, yaw_=0, pitch_=0;
    double last_x_=0, last_y_=0;
    bool dragging_=false;
};
}
