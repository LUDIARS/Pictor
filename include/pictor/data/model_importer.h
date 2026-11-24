#pragma once

#include "pictor/data/model_data_types.h"

#include <array>
#include <filesystem>
#include <optional>

namespace pictor {

struct ImportedModelVertex {
    float3 position{};
    float3 normal{};
    std::array<float, 2> texcoord{};
};

struct ImportedModelPart {
    std::string name;
    size_t material_slot = 0;
    std::vector<ImportedModelVertex> vertices;
    std::vector<uint32_t> indices;
    AABB bounds{};
};

struct ImportedModelTexture {
    /// Paths are relative to the model directory. Embedded images use an
    /// import-local reference and retain their encoded bytes.
    std::string reference;
    std::string mime_type;
    std::vector<uint8_t> encoded_bytes;
};

struct ImportedModelMaterial {
    std::string name;
    std::array<float, 4> base_color{1, 1, 1, 1};
    std::optional<size_t> base_color_texture;
    std::optional<size_t> bump_texture;
    std::optional<size_t> specular_texture;
};

struct ModelImportResult {
    bool success = false;
    ModelFormat format = ModelFormat::UNKNOWN;
    std::string error_message;
    std::vector<std::string> diagnostics;
    std::vector<ImportedModelPart> parts;
    std::vector<ImportedModelMaterial> materials;
    std::vector<ImportedModelTexture> textures;
    AABB bounds{};

    /// Mesh pointers in the descriptor borrow this result's storage.
    ModelDescriptor to_model_descriptor(const std::string& name) const &;
    ModelDescriptor to_model_descriptor(const std::string& name) const && = delete;
};

/// CPU import of OBJ and glTF. Secondary file references are resolved
/// beneath the input file's parent directory.
class ModelImporter {
public:
    ModelImportResult import_file(const std::filesystem::path& path) const;
};

} // namespace pictor
