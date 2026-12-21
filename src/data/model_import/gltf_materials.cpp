#include "gltf_materials.h"

namespace pictor::model_import {
namespace {

constexpr std::string_view shared_image_prefix = "../shared/";

/// External image of a cell import: `../shared/<rel>` reads from the shared
/// root, other relative URIs from the cell directory.
void fetch_cell_image(Source& source, std::string_view uri, ImportedModelTexture& result) {
    if (uri.starts_with(shared_image_prefix)) {
        const auto path = relative_reference(uri.substr(shared_image_prefix.size()), {}, true);
        result.encoded_bytes = source.fetch_shared(path);
        result.reference = std::string(shared_image_prefix) + path;
        return;
    }
    result.reference = relative_reference(uri, {}, true);
    result.encoded_bytes = source.fetch(result.reference);
}

ImportedModelTexture read_image(Source& source, const GltfData& data,
                                const JsonObject& image, size_t index) {
    ImportedModelTexture result;
    if (const auto* field = image.find("uri")) {
        if (image.has("bufferView")) invalid("glTF image declares both URI and bufferView");
        const auto uri = string(*field);
        if (!uri.starts_with("data:")) {
            result.mime_type = string(image, "mimeType");
            if (source.fetches_images()) fetch_cell_image(source, uri, result);
            else result.reference = relative_reference(uri, {}, true);
            return result;
        }
        auto decoded = decode_data_uri(source, uri);
        result.mime_type = std::move(decoded.mime);
        result.encoded_bytes = std::move(decoded.bytes);
    } else {
        result.mime_type = string(required(image, "mimeType"));
        const auto bytes = data.view(integer(required(image, "bufferView")));
        source.charge_bytes(bytes.size());
        result.encoded_bytes.assign(bytes.begin(), bytes.end());
    }
    if (result.mime_type.empty()) invalid("missing embedded glTF image MIME type");
    result.reference = "embedded:image/" + std::to_string(index);
    return result;
}

bool boolean(const Json& value) {
    if (!value.is_bool()) invalid("expected glTF boolean");
    return value.as_bool();
}

/// Optional number in [min, max]; absent keeps `fallback`.
float bounded(const JsonObject& obj, std::string_view key, float fallback, double min, double max) {
    const auto* field = obj.find(key);
    if (!field) return fallback;
    const auto value = number(*field);
    if (value < min || value > max) invalid("glTF material " + std::string(key) + " out of range");
    return finite_float(value);
}

constexpr double unbounded = std::numeric_limits<float>::max();

class MaterialReader {
public:
    MaterialReader(const GltfData& data, ModelImportResult& result)
        : textures_(array(data.root(), "textures")),
          image_count_(array(data.root(), "images").size()), result_(result) {}

    ImportedModelMaterial read(const JsonObject& item, size_t index) const;

private:
    std::optional<size_t> texture(const JsonObject& owner, std::string_view key, bool require_uv0) const;
    void read_pbr(const JsonObject& pbr, ImportedModelMaterial& material) const;
    void read_extensions(const JsonObject& extensions, ImportedModelMaterial& material) const;
    static MaterialAlphaMode alpha_mode(std::string_view mode);

    const JsonArray& textures_;
    size_t image_count_;
    ModelImportResult& result_;
};

/// Resolves a textureInfo to an image index. Only TEXCOORD_0 is imported: the
/// base color requires it, other slots on another set are omitted.
std::optional<size_t> MaterialReader::texture(const JsonObject& owner, std::string_view key,
                                              bool require_uv0) const {
    const auto* ref = owner.find(key);
    if (!ref) return std::nullopt;
    const auto& info = object(*ref);
    const auto& texture = at(textures_, integer(required(info, "index")));
    const auto image = integer(required(texture, "source"));
    if (image >= image_count_) invalid("glTF texture source is out of range");
    if (integer(info, "texCoord", 0) != 0) {
        if (require_uv0) invalid("glTF " + std::string(key) + " requires TEXCOORD_0");
        result_.diagnostics.push_back("glTF " + std::string(key) + " on a non-zero texCoord omitted");
        return std::nullopt;
    }
    return image;
}

void MaterialReader::read_pbr(const JsonObject& pbr, ImportedModelMaterial& material) const {
    if (pbr.has("baseColorFactor")) {
        const auto& color = array(pbr, "baseColorFactor");
        if (color.size() != 4) invalid("invalid glTF baseColorFactor");
        for (size_t c = 0; c < 4; ++c) {
            const auto value = number(color[c]);
            if (value < 0 || value > 1) invalid("glTF baseColorFactor out of range");
            material.base_color[c] = static_cast<float>(value);
        }
    }
    material.base_color_texture = texture(pbr, "baseColorTexture", true);
    material.metallic = bounded(pbr, "metallicFactor", material.metallic, 0, 1);
    material.roughness = bounded(pbr, "roughnessFactor", material.roughness, 0, 1);
    material.metallic_roughness_texture = texture(pbr, "metallicRoughnessTexture", false);
}

void MaterialReader::read_extensions(const JsonObject& extensions, ImportedModelMaterial& material) const {
    if (const auto* field = extensions.find("KHR_materials_emissive_strength")) {
        material.emissive_strength =
            bounded(object(*field), "emissiveStrength", material.emissive_strength, 0, unbounded);
    }
    if (const auto* field = extensions.find("KHR_materials_clearcoat")) {
        const auto& clearcoat = object(*field);
        material.clearcoat = bounded(clearcoat, "clearcoatFactor", material.clearcoat, 0, 1);
        material.clearcoat_roughness =
            bounded(clearcoat, "clearcoatRoughnessFactor", material.clearcoat_roughness, 0, 1);
    }
}

MaterialAlphaMode MaterialReader::alpha_mode(std::string_view mode) {
#pragma push_macro("OPAQUE")
#undef OPAQUE
    if (mode == "OPAQUE") return MaterialAlphaMode::OPAQUE;
#pragma pop_macro("OPAQUE")
    if (mode == "MASK") return MaterialAlphaMode::MASK;
    if (mode == "BLEND") return MaterialAlphaMode::BLEND;
    invalid("unknown glTF alphaMode: " + std::string(mode));
}

ImportedModelMaterial MaterialReader::read(const JsonObject& item, size_t index) const {
    ImportedModelMaterial material;
    material.name = string(item, "name");
    if (material.name.empty()) material.name = "material/" + std::to_string(index);
    if (const auto* extras = item.get_object("extras"))
        material.author_graph_sha256 = extras->get_string("authorGraphSHA256").value_or("");
    if (const auto* pbr = item.find("pbrMetallicRoughness")) read_pbr(object(*pbr), material);

    material.bump_texture = texture(item, "normalTexture", false);
    if (material.bump_texture) {
        material.normal_scale = bounded(object(*item.find("normalTexture")), "scale",
                                        material.normal_scale, -unbounded, unbounded);
    }
    material.occlusion_texture = texture(item, "occlusionTexture", false);
    if (material.occlusion_texture) {
        material.occlusion_strength = bounded(object(*item.find("occlusionTexture")), "strength",
                                              material.occlusion_strength, 0, 1);
    }
    if (item.has("emissiveFactor")) {
        const auto& emissive = array(item, "emissiveFactor");
        if (emissive.size() != 3) invalid("invalid glTF emissiveFactor");
        for (size_t c = 0; c < 3; ++c) {
            const auto value = number(emissive[c]);
            if (value < 0 || value > 1) invalid("glTF emissiveFactor out of range");
            material.emissive_factor[c] = static_cast<float>(value);
        }
    }
    material.emissive_texture = texture(item, "emissiveTexture", false);
    if (const auto* mode = item.find("alphaMode")) material.alpha_mode = alpha_mode(string(*mode));
    material.alpha_cutoff = bounded(item, "alphaCutoff", material.alpha_cutoff, 0, unbounded);
    if (const auto* sided = item.find("doubleSided")) material.double_sided = boolean(*sided);
    if (const auto* extensions = item.find("extensions")) read_extensions(object(*extensions), material);
    return material;
}

} // namespace

void read_gltf_materials(Source& source, const GltfData& data, ModelImportResult& result) {
    if (const auto* value = data.root().find("materials")) result.gltf_materials_json = visus_json::emit(*value);
    if (const auto* value = data.root().find("textures")) result.gltf_textures_json = visus_json::emit(*value);
    if (const auto* value = data.root().find("samplers")) result.gltf_samplers_json = visus_json::emit(*value);
    const auto& images = array(data.root(), "images");
    const auto& textures = array(data.root(), "textures");
    const auto& materials = array(data.root(), "materials");
    if (images.size() > max_parts || textures.size() > max_parts || materials.size() >= max_parts)
        invalid("too many glTF images, textures or materials");
    for (size_t i = 0; i < images.size(); ++i)
        result.textures.push_back(read_image(source, data, at(images, i), i));
    const MaterialReader reader(data, result);
    for (size_t i = 0; i < materials.size(); ++i)
        result.materials.push_back(reader.read(at(materials, i), i));
    ImportedModelMaterial default_material;
    default_material.name = "default";
    result.materials.push_back(std::move(default_material));
}

} // namespace pictor::model_import
