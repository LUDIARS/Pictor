#include "gltf_materials.h"

namespace pictor::model_import {
namespace {

ImportedModelTexture read_image(Source& source, const GltfData& data,
                                const JsonObject& image, size_t index) {
    ImportedModelTexture result;
    if (const auto* field = image.find("uri")) {
        if (image.has("bufferView")) invalid("glTF image declares both URI and bufferView");
        const auto uri = string(*field);
        if (!uri.starts_with("data:")) {
            result.reference = relative_reference(uri, {}, true);
            result.mime_type = string(image, "mimeType");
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

} // namespace

void read_gltf_materials(Source& source, const GltfData& data, ModelImportResult& result) {
    const auto& images = array(data.root(), "images");
    const auto& textures = array(data.root(), "textures");
    const auto& materials = array(data.root(), "materials");
    if (images.size() > max_parts || textures.size() > max_parts || materials.size() >= max_parts)
        invalid("too many glTF images, textures or materials");
    for (size_t i = 0; i < images.size(); ++i)
        result.textures.push_back(read_image(source, data, at(images, i), i));
    for (size_t i = 0; i < materials.size(); ++i) {
        const auto& item = at(materials, i);
        ImportedModelMaterial material;
        material.name = string(item, "name");
        if (material.name.empty()) material.name = "material/" + std::to_string(i);
        if (const auto* pbr = item.find("pbrMetallicRoughness")) {
            const auto& attributes = object(*pbr);
            if (attributes.has("baseColorFactor")) {
                const auto& color = array(attributes, "baseColorFactor");
                if (color.size() != 4) invalid("invalid glTF baseColorFactor");
                for (size_t c = 0; c < 4; ++c) {
                    const auto value = number(color[c]);
                    if (value < 0 || value > 1) invalid("glTF baseColorFactor out of range");
                    material.base_color[c] = static_cast<float>(value);
                }
            }
            if (const auto* ref = attributes.find("baseColorTexture")) {
                const auto& info = object(*ref);
                if (integer(info, "texCoord", 0) != 0) invalid("glTF baseColorTexture requires TEXCOORD_0");
                const auto& texture = at(textures, integer(required(info, "index")));
                const auto index = integer(required(texture, "source"));
                if (index >= images.size()) invalid("glTF texture source is out of range");
                material.base_color_texture = index;
            }
        }
        result.materials.push_back(std::move(material));
    }
    ImportedModelMaterial default_material;
    default_material.name = "default";
    result.materials.push_back(std::move(default_material));
}

} // namespace pictor::model_import
