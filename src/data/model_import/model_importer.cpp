#include "model_import_internal.h"

#include <algorithm>

namespace pictor {

ModelDescriptor ModelImportResult::to_model_descriptor(const std::string& name) const & {
    ModelDescriptor descriptor;
    descriptor.name = name;
    descriptor.format = format;
    for (const auto& material : materials) descriptor.material_slots.push_back(material.name);
    for (const auto& texture : textures) descriptor.texture_paths.push_back(texture.reference);
    for (const auto& part : parts) {
        SkinMeshDescriptor mesh;
        mesh.name = part.name;
        mesh.layout = {{
            {VertexSemantic::POSITION, VertexAttributeType::FLOAT3, offsetof(ImportedModelVertex, position)},
            {VertexSemantic::NORMAL, VertexAttributeType::FLOAT3, offsetof(ImportedModelVertex, normal)},
            {VertexSemantic::TEXCOORD0, VertexAttributeType::FLOAT2, offsetof(ImportedModelVertex, texcoord)}
        }, sizeof(ImportedModelVertex)};
        mesh.vertex_data = part.vertices.data();
        mesh.vertex_count = static_cast<uint32_t>(part.vertices.size());
        mesh.vertex_data_size = part.vertices.size() * sizeof(ImportedModelVertex);
        mesh.index_data = part.indices.data();
        mesh.index_count = static_cast<uint32_t>(part.indices.size());
        mesh.index_data_size = part.indices.size() * sizeof(uint32_t);
        mesh.material_slot = part.material_slot;
        descriptor.skin_meshes.push_back(std::move(mesh));
    }
    return descriptor;
}

ModelImportResult ModelImporter::import_file(const std::filesystem::path& path) const {
    using namespace model_import;
    static constexpr std::pair<ModelFormat, decltype(&load_obj)> registry[] = {
        {ModelFormat::OBJ, load_obj}, {ModelFormat::GLTF, load_gltf}, {ModelFormat::GLB, load_gltf}
    };
    ModelImportResult failure;
    try {
        const auto filename = path_string(path.filename());
        failure.format = detect_file_format(filename);
        const auto loader = std::find_if(std::begin(registry), std::end(registry), [&](const auto& entry) {
            return entry.first == failure.format;
        });
        if (loader == std::end(registry)) invalid("unsupported static model format");
        Source source(path.has_parent_path() ? path_string(path.parent_path()) : ".");
        const auto content = source.fetch(filename);
        return loader->second(source, content, failure.format);
    } catch (const std::runtime_error& error) {
        failure.error_message = error.what();
    } catch (const std::bad_alloc&) {
        failure.error_message = "model import allocation failed";
    }
    return failure;
}

} // namespace pictor
