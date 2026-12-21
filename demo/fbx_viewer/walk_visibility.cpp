#include "walk_visibility.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <string_view>
extern "C" int partition_query(int,const double*,const double*,int,const int64_t*,const double*,
    const double*,int,const double*,const uint8_t*,const double*,const double*,double,double,double,uint8_t*,int64_t*);
namespace pictor_fbx_viewer {
namespace {
/// @implements SPEC-PC-GLB-WALK
template<typename T> void read(std::istream& stream,std::vector<T>& out,size_t n){
    out.resize(n);
    if(!stream.read(reinterpret_cast<char*>(out.data()),static_cast<std::streamsize>(n*sizeof(T))))
        throw std::runtime_error("truncated walk visibility table");
}
}
/// @implements SPEC-PC-GLB-WALK
void WalkVisibility::load(const std::string& path,size_t draws){
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    const auto bytes=f.tellg();
    f.seekg(0);
    char magic[8];std::array<uint32_t,3> sizes{};
    if(!f.read(magic,8)||std::string_view(magic,8)!="PCWALK01"||
       !f.read(reinterpret_cast<char*>(sizes.data()),sizeof(sizes)))throw std::runtime_error("invalid walk visibility header");
    if(!sizes[0] || sizes[0]>65536 || sizes[1]!=draws || draws>1000000 || sizes[2]>32)
        throw std::runtime_error("walk visibility dimensions do not match mesh");
    const uint64_t expected=20ull+32ull*sizes[0]+(40ull+128ull*sizes[2])*draws;
    if(expected>512ull*1024*1024 || bytes!=static_cast<std::streamoff>(expected))
        throw std::runtime_error("invalid walk visibility size");
    areas_=sizes[0];rows_=sizes[1];blockers_=sizes[2];
    read(f,area_centers_,3ull*areas_);read(f,area_radii_,areas_);read(f,area_ids_,draws);
    read(f,centers_,3*draws);read(f,radii_,draws);read(f,planes_,draws*16*blockers_);
    if(std::any_of(area_ids_.begin(),area_ids_.end(),[&](int64_t x){return x<0 || x>=areas_;}))
        throw std::runtime_error("invalid area index");
    selected_.resize(draws);visible_.resize(draws);active_.resize(areas_);
}
/// @implements SPEC-PC-GLB-WALK
void WalkVisibility::update(const float* eye,const float* center,float fov,float aspect,float nearClip,float farClip){
    if(visible_.empty())return;
    double pos[3],dir[3];
    for(int i=0;i<3;++i){pos[i]=eye[i];dir[i]=center[i]-eye[i];}
    const double length=std::hypot(dir[0],dir[1],dir[2]);if(length<1e-8)return;
    for(double& v:dir)v/=length;
    const double cone=std::atan(std::tan(fov*.00872664626)*std::hypot(double(aspect),1.));
    const double padded=cone+.13962634;
    if(padded>=1.57079632){std::fill(visible_.begin(),visible_.end(),1);count_=visible_.size();return;}
    count_=partition_query(areas_,area_centers_.data(),area_radii_.data(),rows_,area_ids_.data(),
        centers_.data(),radii_.data(),blockers_,planes_.data(),nullptr,pos,dir,farClip/std::cos(cone)+32.,
        padded,nearClip,active_.data(),selected_.data());
    std::fill(visible_.begin(),visible_.end(),0);
    for(size_t i=0;i<count_;++i)visible_[selected_[i]]=1;
}
}
