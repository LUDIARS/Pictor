#pragma once
#include "packed_mesh.h"
namespace pictor_fbx_viewer {
// std430 vec4 stream at scene binding 4. Header x is the node count.
// Each preorder node stores lo.xyz/leaf index and hi.xyz/escape index.
// Each triangle stores three positions; their w values hold linear base RGB.
std::vector<std::array<float,4>> pack_ray_scene(const PackedMesh& mesh);
}
