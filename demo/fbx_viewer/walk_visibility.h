#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace pictor_fbx_viewer {
class WalkVisibility {
public:
    void load(const std::string& path, size_t draws);
    void update(const float* eye,const float* center,float fov,float aspect,float nearClip,float farClip);
    /// @implements SPEC-PC-GLB-WALK
    bool includes(size_t index) const {return visible_.empty() || visible_[index];}
    /// @implements SPEC-PC-GLB-WALK
    size_t count() const {return count_;}
private:
    int areas_=0,rows_=0,blockers_=0;
    std::vector<double> area_centers_,area_radii_,centers_,radii_,planes_;
    std::vector<int64_t> area_ids_,selected_;
    std::vector<uint8_t> active_,visible_;
    /// @implements SPEC-PC-GLB-WALK
    size_t count_=0;
};
}
