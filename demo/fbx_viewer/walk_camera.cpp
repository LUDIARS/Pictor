#include "walk_camera.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>

namespace pictor_fbx_viewer {
namespace {
using Vec = WalkCamera::Vec;
/// @implements SPEC-PC-GLB-WALK
Vec cross(Vec a,Vec b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
/// @implements SPEC-PC-GLB-WALK
float dot(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
constexpr float eyeHeight=1.65f;
}
/// @implements SPEC-PC-GLB-WALK
void WalkCamera::initialize(const float* eye,const float* target,std::vector<std::array<float,4>> geometry){
    std::copy_n(eye,3,start_.begin());
    start_yaw_=std::atan2(target[0]-eye[0],target[2]-eye[2]);
    start_pitch_=std::atan2(target[1]-eye[1],std::hypot(target[0]-eye[0],target[2]-eye[2]));
    geometry_=std::move(geometry);
    reset();
}
/// @implements SPEC-PC-GLB-WALK
void WalkCamera::reset(){position_=start_;yaw_=start_yaw_;pitch_=start_pitch_;dragging_=false;}

/// @implements SPEC-PC-GLB-WALK
float WalkCamera::ray(const Vec& origin,const Vec& dir,float limit) const {
    const auto count=std::bit_cast<uint32_t>(geometry_[0][0]);
    float nearest=limit;
    for(uint32_t i=0;i<count;){
        const auto& lo=geometry_[1+2*i];
        const auto& hi=geometry_[2+2*i];
        float enter=0,leave=nearest;
        for(int k=0;k<3;++k){
            if(std::abs(dir[k])<1e-8f){
                if(origin[k]<lo[k] || origin[k]>hi[k]) {leave=-1;break;}
                continue;
            }
            float a=(lo[k]-origin[k])/dir[k],b=(hi[k]-origin[k])/dir[k];
            enter=std::max(enter,std::min(a,b));leave=std::min(leave,std::max(a,b));
        }
        if(enter>leave){i=std::bit_cast<uint32_t>(hi[3]);continue;}
        ++i;
        const auto leaf=std::bit_cast<uint32_t>(lo[3]);
        if(leaf==UINT32_MAX) continue;
        const auto* p=&geometry_[1+2*count+3*leaf];
        Vec edge{}, other{}, offset{};
        for(int k=0;k<3;++k){edge[k]=p[1][k]-p[0][k];other[k]=p[2][k]-p[0][k];offset[k]=origin[k]-p[0][k];}
        const Vec h=cross(dir,other);
        const float det=dot(edge,h);
        if(std::abs(det)<1e-8f)continue;
        const float u=dot(offset,h)/det;
        const Vec q=cross(offset,edge);
        const float v=dot(dir,q)/det;
        if(u<0 || v<0 || u+v>1)continue;
        const float t=dot(other,q)/det;
        if(t>=0 && t<nearest)nearest=t;
    }
    return nearest;
}

/// @implements SPEC-PC-GLB-WALK
void WalkCamera::step(float dx,float dz){
    const float distance=std::hypot(dx,dz);
    if(distance<1e-6f)return;
    const Vec direction{dx/distance,0,dz/distance};
    for(float offset:{0.0f,-0.7f,-1.12f}){
        Vec origin=position_;origin[1]+=offset;
        if(ray(origin,direction,distance+.20f)<distance+.20f)return;
    }
    const Vec foot{position_[0]+dx,position_[1]-eyeHeight+.35f,position_[2]+dz};
    const float ground=ray(foot,{0,-1,0},1.05f);
    if(ground<1.05f)position_={foot[0],foot[1]-ground+eyeHeight,foot[2]};
}
/// @implements SPEC-PC-GLB-WALK
void WalkCamera::update(GLFWwindow* w,float dt){
    dt=std::clamp(dt,0.f,.1f);
    auto down=[&](int key){return glfwGetKey(w,key)==GLFW_PRESS?1.f:0.f;};
    if(down(GLFW_KEY_HOME))reset();
    yaw_+=(down(GLFW_KEY_LEFT)-down(GLFW_KEY_RIGHT))*1.6f*dt;
    pitch_+=(down(GLFW_KEY_UP)-down(GLFW_KEY_DOWN))*1.2f*dt;
    double x,y;glfwGetCursorPos(w,&x,&y);
    const bool drag=glfwGetMouseButton(w,GLFW_MOUSE_BUTTON_RIGHT)==GLFW_PRESS;
    if(drag && dragging_){yaw_-=float(x-last_x_)*.003f;pitch_-=float(y-last_y_)*.003f;}
    dragging_=drag;last_x_=x;last_y_=y;pitch_=std::clamp(pitch_,-1.45f,1.45f);
    const float f=down(GLFW_KEY_W)-down(GLFW_KEY_S),r=down(GLFW_KEY_D)-down(GLFW_KEY_A);
    const float scale=dt*(down(GLFW_KEY_LEFT_SHIFT)?3.6f:1.8f)/std::max(1.f,std::hypot(f,r));
    step(scale*(f*std::sin(yaw_)-r*std::cos(yaw_)),0);
    step(0,scale*(f*std::cos(yaw_)+r*std::sin(yaw_)));
}
/// @implements SPEC-PC-GLB-WALK
void WalkCamera::view(float* eye,float* center) const {
    std::copy_n(position_.begin(),3,eye);
    center[0]=eye[0]+std::cos(pitch_)*std::sin(yaw_);
    center[1]=eye[1]+std::sin(pitch_);
    center[2]=eye[2]+std::cos(pitch_)*std::cos(yaw_);
}
}
