#include "gltf_geometry.h"
#include "gltf_materials.h"
#include "model_import_contract.h" /* augur-inject:import:814533a2 */
#include "../../../contracts/gltf_import.contract.hpp" /* augur-inject:contract-predicate:f6329ec5 */

namespace pictor::model_import {
namespace {

class GltfScene {
public:
    GltfScene(const GltfData& data, ModelImportResult& result)
        : data_(data), nodes_(array(data.root(), "nodes")), geometry_(data, result) {}
    void project();

private:
    void visit(size_t index, const Transform& parent, size_t depth);
    const GltfData& data_;
    const JsonArray& nodes_;
    GltfGeometry geometry_;
    std::vector<bool> has_parent_;
    std::vector<bool> visited_;
};

void GltfScene::visit(size_t index, const Transform& parent, size_t depth) {
    constexpr size_t max_depth = 128;
    if (depth > max_depth) invalid("glTF node hierarchy is too deep");
    const auto& node = at(nodes_, index);
    if (visited_[index]) invalid("glTF node hierarchy contains a cycle or repeated node");
    visited_[index] = true;
    const auto world = parent * node_transform(node);
    if (const auto* mesh = node.find("mesh")) geometry_.mesh(integer(*mesh), world);
    for (const auto& child : array(node, "children")) visit(integer(child), world, depth + 1);
}

void GltfScene::project() {
    const auto& scenes = array(data_.root(), "scenes");
    if (nodes_.size() > max_parts) invalid("too many glTF nodes");
    has_parent_.resize(nodes_.size());
    visited_.resize(nodes_.size());
    for (size_t i = 0; i < nodes_.size(); ++i) {
        for (const auto& child : array(at(nodes_, i), "children")) {
            const auto index = integer(child);
            if (index >= nodes_.size()) invalid("glTF child node index out of range");
            if (has_parent_[index]) invalid("glTF node has more than one parent");
            has_parent_[index] = true;
        }
    }

    const auto identity = Transform::identity();
    if (!scenes.empty() || data_.root().has("scene")) {
        const auto& scene = at(scenes, integer(data_.root(), "scene", 0));
        for (const auto& root : array(scene, "nodes")) {
            const auto index = integer(root);
            if (index >= nodes_.size() || has_parent_[index]) invalid("invalid glTF scene root node");
            visit(index, identity, 1);
        }
    } else if (!nodes_.empty()) {
        for (size_t i = 0; i < nodes_.size(); ++i) {
            if (!has_parent_[i]) visit(i, identity, 1);
        }
        for (bool visited : visited_) {
            if (!visited) invalid("glTF node hierarchy contains a cycle");
        }
    } else {
        const auto& meshes = array(data_.root(), "meshes");
        for (size_t i = 0; i < meshes.size(); ++i) geometry_.mesh(i, identity);
    }
}

} // namespace

ModelImportResult load_gltf(Source& source, std::span<const uint8_t> bytes, ModelFormat format) { return ::augur::invoke_observed(::augur::ContractSpec{"C-2", "1a052fed", "src/data/model_import/gltf_import.cpp:70"}, pictor::model_import::gltf_contract, [&]() -> ModelImportResult { /* augur-inject:contract-wrap:1a052fed */
    GltfData data(source, bytes, format);
    ModelImportResult result;
    result.format = format;
    if (!array(data.root(), "skins").empty()) result.diagnostics.push_back("glTF skins omitted");
    if (!array(data.root(), "animations").empty()) result.diagnostics.push_back("glTF animations omitted");
    read_gltf_materials(source, data, result);
    GltfScene(data, result).project();
    if (result.parts.empty()) invalid("glTF scene has no triangles");
    result.success = true;
    return result;
}, source, bytes, format); /* augur-inject:contract-end:1a052fed */ }

} // namespace pictor::model_import
