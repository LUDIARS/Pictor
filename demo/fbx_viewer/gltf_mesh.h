#pragma once
#include "packed_mesh.h"
#include <filesystem>

namespace pictor_fbx_viewer {
struct GraphVariant {
    std::string graph_hash;
    std::vector<std::pair<std::string, float>> required_attributes;
    std::string shader_path;
};
PackedMesh load_gltf_mesh(const std::filesystem::path& file, bool packaged_cell, const GraphVariant& variant);
}
