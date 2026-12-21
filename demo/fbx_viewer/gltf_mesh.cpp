#include "gltf_mesh.h"
#include "pictor/data/model_importer.h"
#include "pictor/visus/resource_loader.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace pictor_fbx_viewer {
PackedMesh load_gltf_mesh(const std::filesystem::path& file, bool packaged_cell, const GraphVariant& variant) {
    pictor::ModelImporter importer;
    const auto directory = std::filesystem::absolute(file).parent_path();
    if (packaged_cell && directory.filename() != "cells")
        throw std::runtime_error("--cell expects a GLB in the package's cells directory");
    auto model = packaged_cell ? importer.import_cell(directory.parent_path(), file.filename())
                               : importer.import_file(file);
    if (!model.success) throw std::runtime_error(model.error_message);
    if (model.parts.empty()) throw std::runtime_error("glTF contains no drawable primitives");
    PackedMesh mesh;
    mesh.gltf = true;
    const auto utf8 = directory.generic_u8string();
    const std::string root(utf8.begin(), utf8.end());
    size_t remaining = size_t{160} << 20;
    for (auto& texture : model.textures) {
        if (texture.encoded_bytes.empty()) {
            std::string error;
            pictor::FileSystemResourceLoader loader(root, remaining);
            texture.encoded_bytes = loader.fetch_utf8(texture.reference, &error);
            if (!error.empty()) throw std::runtime_error(error);
        }
        if (texture.encoded_bytes.empty() || texture.encoded_bytes.size() > remaining)
            throw std::runtime_error("glTF image data empty or over budget");
        remaining -= texture.encoded_bytes.size();
        mesh.images.push_back(std::move(texture.encoded_bytes));
    }
    for (const auto& part : model.parts) {
        const auto& material = model.materials.at(part.material_slot);
        SubMesh sub;
        sub.debug_name = part.name;
        if (!variant.graph_hash.empty() && variant.graph_hash == material.author_graph_sha256) {
            sub.authored_variant = std::all_of(variant.required_attributes.begin(), variant.required_attributes.end(),
                [&](const auto& required) {
                    const auto field = part.constant_attributes.find(required.first);
                    return field != part.constant_attributes.end() && field->second == required.second;
                });
        }
        sub.base_color = material.base_color;
        sub.gltf_images = {material.base_color_texture, material.metallic_roughness_texture, material.bump_texture};
        sub.gltf_surface = {material.metallic, material.roughness, material.normal_scale,
                            material.clearcoat, material.clearcoat_roughness, material.bump_texture ? 1.f : 0.f};
        sub.index_start = static_cast<uint32_t>(mesh.indices.size());
        sub.index_count = static_cast<uint32_t>(part.indices.size());
        const auto first = static_cast<uint32_t>(mesh.vertices.size());
        for (const auto& vertex : part.vertices) {
            TexturedSkinnedVertex out{{vertex.position.x, vertex.position.y, vertex.position.z},
                                     {vertex.normal.x, vertex.normal.y, vertex.normal.z},
                                     {vertex.texcoord[0], vertex.texcoord[1]}, {}, {}};
            mesh.vertices.push_back(out);
        }
        for (auto index : part.indices) mesh.indices.push_back(first + index);
        mesh.submeshes.push_back(std::move(sub));
    }
    if (!variant.graph_hash.empty() && std::none_of(mesh.submeshes.begin(), mesh.submeshes.end(),
        [](const auto& sub){ return sub.authored_variant; }))
        throw std::runtime_error("no primitive matches the authored material hash and attribute values");
    const auto& lo = model.bounds.min;
    const auto& hi = model.bounds.max;
    mesh.center = {(lo.x+hi.x)*0.5f, (lo.y+hi.y)*0.5f, (lo.z+hi.z)*0.5f};
    mesh.radius = std::max(0.01f, 0.5f * std::hypot(hi.x-lo.x, hi.y-lo.y, hi.z-lo.z));
    return mesh;
}
}
