#include "gltf_geometry.h"

#include <algorithm>

namespace pictor::model_import {
namespace {

std::optional<Accessor> optional_attribute(const GltfData& data, const JsonObject& attrs,
                                           std::string_view key, size_t components, size_t count) {
    const auto* ref = attrs.find(key);
    if (!ref) return std::nullopt;
    auto accessor = data.accessor(integer(*ref), components);
    if (accessor.count != count) invalid("glTF vertex attribute count mismatch");
    return accessor;
}

bool floating(const Accessor& accessor) {
    return accessor.component_type == 5126 && !accessor.normalized;
}

uint32_t max_index_component(size_t type) {
    if (type == 5121) return 0xff;
    if (type == 5123) return 0xffff;
    if (type == 5125) return 0xffffffff;
    invalid("invalid glTF index accessor componentType");
}

} // namespace

void GltfGeometry::mesh(size_t index, const Transform& world) {
    const auto& item = at(array(data_.root(), "meshes"), index);
    const auto name = string(item, "name", "mesh");
    if (name.size() > 4096) invalid("glTF mesh name too long");
    const auto& primitives = array(item, "primitives");
    if (primitives.empty()) invalid("glTF mesh has no primitives");
    const NormalTransform normals(world);
    for (const auto& primitive_value : primitives) primitive(object(primitive_value), name, world, normals);
}

void GltfGeometry::primitive(const JsonObject& item, std::string_view name,
                             const Transform& world, const NormalTransform& normals) {
    if (result_.parts.size() >= max_parts) invalid("too many glTF mesh parts");
    if (integer(item, "mode", 4) != 4) invalid("unsupported glTF primitive mode (TRIANGLES required)");
    const auto& attrs = object(required(item, "attributes"));
    const auto position = data_.accessor(integer(required(attrs, "POSITION")), 3);
    if (!floating(position)) invalid("unsupported glTF POSITION componentType");
    const auto normal = optional_attribute(data_, attrs, "NORMAL", 3, position.count);
    if (normal && !floating(*normal)) invalid("unsupported glTF NORMAL componentType");
    const auto uv = optional_attribute(data_, attrs, "TEXCOORD_0", 2, position.count);
    if (uv && !floating(*uv) &&
        !(uv->normalized && (uv->component_type == 5121 || uv->component_type == 5123)))
        invalid("unsupported glTF TEXCOORD_0 componentType");

    std::optional<Accessor> indices;
    size_t count = position.count;
    if (const auto* ref = item.find("indices")) {
        indices = data_.accessor(integer(*ref), 1);
        count = indices->count;
        if (indices->normalized) invalid("glTF indices cannot be normalized");
    }
    if (count % 3 != 0) invalid("glTF triangle index count must be a multiple of three");
    charge(vertex_count_, position.count, max_vertices, "too many glTF vertices");
    charge(index_count_, count, max_indices, "too many glTF indices");
    if (indices) {
        const auto reserved = max_index_component(indices->component_type);
        for (size_t i = 0; i < count; ++i) {
            const auto value = indices->unsigned_value(i, 0);
            if (value >= position.count || value == reserved) invalid("glTF vertex index out of range");
        }
    }

    ImportedModelPart part;
    part.name = std::string(name) + "/" + std::to_string(result_.parts.size());
    const auto material_count = array(data_.root(), "materials").size();
    if (const auto* material = item.find("material")) {
        part.material_slot = integer(*material);
        if (part.material_slot >= material_count) invalid("glTF material index out of range");
    } else {
        part.material_slot = material_count;
    }
    if (!result_.materials.at(part.material_slot).author_graph_sha256.empty()) {
        for (const auto& [key, ref] : attrs) {
            if (!key.starts_with("_") || !position.count) continue;
            const size_t index = integer(ref);
            const auto& entry = at(array(data_.root(), "accessors"), index);
            if (string(entry, "type") != "SCALAR") continue;
            const auto attr = data_.accessor(index, 1);
            if (attr.count != position.count) invalid("custom glTF attribute count mismatch");
            const float first = attr.value(0, 0);
            size_t i = 1;
            while (i < attr.count && attr.value(i, 0) == first) ++i;
            if (i == attr.count) part.constant_attributes.emplace(key, first);
        }
    }
    part.vertices.reserve(position.count);
    part.indices.reserve(count);
    for (size_t i = 0; i < position.count; ++i) {
        ImportedModelVertex vertex;
        vertex.position = world.position({position.value(i, 0), position.value(i, 1), position.value(i, 2)});
        if (normal) vertex.normal = normals.apply({normal->value(i, 0), normal->value(i, 1), normal->value(i, 2)});
        if (uv) vertex.texcoord = {uv->value(i, 0), uv->value(i, 1)};
        part.vertices.push_back(vertex);
    }
    for (size_t i = 0; i < count; ++i)
        part.indices.push_back(indices ? indices->unsigned_value(i, 0) : static_cast<uint32_t>(i));
    if (normals.mirrored) {
        for (size_t i = 0; i < count; i += 3) std::swap(part.indices[i + 1], part.indices[i + 2]);
    }
    finish_part(result_, std::move(part));
}

} // namespace pictor::model_import
