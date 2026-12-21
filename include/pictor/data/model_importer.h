#pragma once

#include "pictor/data/model_data_types.h"

#include <array>
#include <filesystem>
#include <optional>
#include <map>
#include <string_view>

namespace pictor {

struct ImportedModelVertex {
    float3 position{};
    float3 normal{};
    std::array<float, 2> texcoord{};
};

struct ImportedModelPart {
    std::string name;
    size_t material_slot = 0;
    // Uniform custom SCALAR values used to select authored shader branches.
    std::map<std::string, float> constant_attributes;
    std::vector<ImportedModelVertex> vertices;
    std::vector<uint32_t> indices;
    AABB bounds{};
};

struct ImportedModelTexture {
    /// Paths are relative to the model directory. Embedded images use an
    /// import-local reference and retain their encoded bytes. Cell imports
    /// (ModelImporter::import_cell) also fetch the bytes of external images.
    std::string reference;
    std::string mime_type;
    std::vector<uint8_t> encoded_bytes;
};

/// glTF 2.0 material.alphaMode. <wingdi.h> defines OPAQUE as a macro, so the
/// declaration shields itself from it.
#pragma push_macro("OPAQUE")
#undef OPAQUE
enum class MaterialAlphaMode : uint8_t { OPAQUE = 0, MASK = 1, BLEND = 2 };

/// Texture fields index ModelImportResult::textures. Defaults follow glTF 2.0;
/// OBJ/MTL imports fill only the fields MTL can express.
struct ImportedModelMaterial {
    std::string author_graph_sha256;
    std::string name;
    std::array<float, 4> base_color{1, 1, 1, 1};
    std::optional<size_t> base_color_texture;
    /// Normal map for glTF (normalTexture), bump map for MTL (map_Bump).
    std::optional<size_t> bump_texture;
    std::optional<size_t> specular_texture;

    float metallic = 1.0f;
    float roughness = 1.0f;
    std::optional<size_t> metallic_roughness_texture;
    float normal_scale = 1.0f;
    std::optional<size_t> occlusion_texture;
    float occlusion_strength = 1.0f;
    std::array<float, 3> emissive_factor{0.0f, 0.0f, 0.0f};
    std::optional<size_t> emissive_texture;
    /// KHR_materials_emissive_strength multiplier for emissive_factor.
    float emissive_strength = 1.0f;
    MaterialAlphaMode alpha_mode = MaterialAlphaMode::OPAQUE;
    float alpha_cutoff = 0.5f;
    bool double_sided = false;
    /// KHR_materials_clearcoat factors.
    float clearcoat = 0.0f;
    float clearcoat_roughness = 0.0f;
};
#pragma pop_macro("OPAQUE")

struct ModelImportResult {
    bool success = false;
    ModelFormat format = ModelFormat::UNKNOWN;
    std::string error_message;
    std::vector<std::string> diagnostics;
    std::vector<ImportedModelPart> parts;
    std::vector<ImportedModelMaterial> materials;
    std::vector<ImportedModelTexture> textures;
    AABB bounds{};

    // Original glTF material, texture and sampler tables for the game shader binder.
    std::string gltf_materials_json, gltf_textures_json, gltf_samplers_json;

    /// Mesh pointers in the descriptor borrow this result's storage.
    ModelDescriptor to_model_descriptor(const std::string& name) const &;
    ModelDescriptor to_model_descriptor(const std::string& name) const && = delete;
};

/// CPU import of OBJ and glTF. Secondary file references are resolved
/// beneath the input file's parent directory.
class ModelImporter {
public:
    ModelImportResult import_file(const std::filesystem::path& path) const;

    /// Imports `pack_root/cells/<filename>` from a cell package. `filename`
    /// must satisfy is_safe_cell_filename. Image URIs `../shared/<rel>`
    /// resolve beneath `pack_root/shared`, other relative image URIs beneath
    /// `pack_root/cells`; their encoded bytes are loaded under the same byte
    /// budget as the cell.
    ModelImportResult import_cell(const std::filesystem::path& pack_root,
                                  const std::filesystem::path& filename) const;

    /// A single `.glb` file name: no separators, drive or parent components.
    static bool is_safe_cell_filename(std::string_view filename);
};

} // namespace pictor
