#include "ray_scene.h"
#include <algorithm>
#include <bit>
#include <limits>
#include <numeric>
#include <stdexcept>
namespace pictor_fbx_viewer {
namespace {
using Row = std::array<float,4>;
struct Triangle { std::array<Row,3> corners; };
class Builder {
public:
    explicit Builder(const PackedMesh& mesh) {
        for (const auto& part : mesh.submeshes) {
            for (size_t i=part.index_start; i<size_t(part.index_start)+part.index_count; i+=3) {
                Triangle face{};
                for (size_t c=0;c<3;++c) {
                    const auto& vertex=mesh.vertices.at(mesh.indices.at(i+c));
                    std::copy_n(vertex.position,3,face.corners[c].begin());
                    face.corners[c][3]=part.base_color[c];
                }
                faces_.push_back(face);
            }
        }
    }
    std::vector<Row> pack() {
        if (faces_.empty()) throw std::invalid_argument("empty ray scene");
        rows_.reserve(1+faces_.size()*7);
        rows_.emplace_back();
        partition(0,faces_.size());
        rows_[0][0]=std::bit_cast<float>(node_count());
        for (const auto& face:faces_) rows_.insert(rows_.end(),face.corners.begin(),face.corners.end());
        return std::move(rows_);
    }
private:
    uint32_t node_count() const {return static_cast<uint32_t>((rows_.size()-1)/2);}
    void partition(size_t first,size_t last) {
        Row lo{},hi{};
        lo.fill(std::numeric_limits<float>::max());hi.fill(std::numeric_limits<float>::lowest());
        for (size_t i=first;i<last;++i) for(const auto& p:faces_[i].corners) {
            for(size_t c=0;c<3;++c){lo[c]=std::min(lo[c],p[c]);hi[c]=std::max(hi[c],p[c]);}
        }
        size_t offset=rows_.size();
        lo[3]=std::bit_cast<float>(last==first+1?static_cast<uint32_t>(first):UINT32_MAX);
        rows_.push_back(lo);rows_.push_back(hi);
        if (last-first>1) {
            size_t axis=0;
            for(size_t c=1;c<3;++c) if(hi[c]-lo[c]>hi[axis]-lo[axis]) axis=c;
            const size_t mid=first+(last-first)/2;
            auto center=[axis](const Triangle& t){return t.corners[0][axis]+t.corners[1][axis]+t.corners[2][axis];};
            std::nth_element(faces_.begin()+first,faces_.begin()+mid,faces_.begin()+last,
                             [&](const Triangle& a,const Triangle& b){return center(a)<center(b);});
            partition(first,mid);partition(mid,last);
        }
        rows_[offset+1][3]=std::bit_cast<float>(node_count());
    }
    std::vector<Triangle> faces_;
    std::vector<Row> rows_;
};
}
std::vector<std::array<float,4>> pack_ray_scene(const PackedMesh& mesh) {
    return Builder(mesh).pack();
}
}
