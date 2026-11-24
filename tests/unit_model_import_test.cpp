#include "pictor/data/model_importer.h"

#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace {

using Bytes = std::vector<uint8_t>;
namespace fs = std::filesystem;

void check(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

class Fixtures {
public:
    Fixtures() : root_(fs::current_path() / ("model-import-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        check(fs::create_directory(root_), "create model fixture directory");
        fs::create_directory(root_ / "materials");
    }
    ~Fixtures() {
        std::error_code error;
        fs::remove_all(root_, error);
    }
    void write(const fs::path& filename, std::string_view text) const {
        std::ofstream file(root_ / filename, std::ios::binary);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        check(static_cast<bool>(file), "write model fixture");
    }
    void write(std::string_view filename, const Bytes& bytes) const {
        write(filename, {reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    }
    pictor::ModelImportResult import(std::string_view filename) const {
        return pictor::ModelImporter{}.import_file(root_ / filename);
    }
private:
    fs::path root_;
};

void reject(const Fixtures& files, std::string_view name, std::string_view reason) {
    const auto result = files.import(name);
    check(!result.success && result.parts.empty() && result.error_message.find(reason) != std::string::npos,
          "expected " + std::string(reason) + ", got: " + result.error_message);
}

void test_obj(const Fixtures& files) {
    files.write("mesh.OBJ",
        "mtllib materials/colors.mtl\no panel\ng front\n"
        "v 0 0 0\nv 2 0 0\nv 2 1 0\nv 0 1 0\n"
        "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nvn 0 0 1\n"
        "usemtl painted\nf -4/1/1 -3/2/1 -2/3/1 -1/4/1\n"
        "g back\nusemtl plain\nf 1//1 3//1 4//1\n");
    files.write("materials/colors.mtl",
        "newmtl painted\nKd 0.5 0.25 1\nmap_Kd base color.png\n"
        "map_Bump -bm 0.4 bump.png\nmap_Ks gloss.png\nnewmtl plain\nKd 1 1 1\n");
    const auto result = files.import("mesh.OBJ");
    check(result.success, result.error_message);
    check(result.format == pictor::ModelFormat::OBJ && result.parts.size() == 2, "OBJ parts");
    const auto& front = result.parts[0];
    check(front.name == "panel/front/0" && front.vertices.size() == 4 &&
          front.indices == std::vector<uint32_t>{0, 1, 2, 0, 2, 3}, "OBJ polygon fan");
    check(front.vertices[2].normal.z == 1 && front.vertices[2].texcoord[1] == 1, "OBJ normal and UV");
    const auto& material = result.materials.at(front.material_slot);
    check(material.name == "painted" && material.base_color[0] == 0.5f &&
          result.textures.at(material.base_color_texture.value()).reference == "materials/base color.png" &&
          result.textures.at(material.bump_texture.value()).reference == "materials/bump.png" &&
          result.textures.at(material.specular_texture.value()).reference == "materials/gloss.png", "OBJ MTL");
    check(result.materials.at(result.parts[1].material_slot).name == "plain" &&
          result.bounds.min.x == 0 && result.bounds.max.x == 2 && result.bounds.max.y == 1, "OBJ bounds");
    const auto desc = result.to_model_descriptor("panel");
    check(desc.skin_meshes[0].vertex_data == front.vertices.data() &&
          desc.skin_meshes[0].material_slot == front.material_slot &&
          desc.material_slots[front.material_slot] == "painted" &&
          desc.skin_meshes[0].index_count == 6 && desc.texture_paths.size() == 3, "OBJ descriptor");

    files.write("invalid.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 4\n");
    reject(files, "invalid.obj", "face index out of range");
    files.write("invalid.obj", "mtllib ../colors.mtl\n");
    reject(files, "invalid.obj", "escapes");
    files.write("invalid.obj", "mtllib materials/invalid.mtl\n");
    files.write("materials/invalid.mtl", "newmtl sample\nmap_Kd C:/image.png\n");
    reject(files, "invalid.obj", "invalid resource path");
}

void u32(Bytes& bytes, uint32_t value) {
    for (unsigned i = 0; i < 32; i += 8) bytes.push_back(static_cast<uint8_t>(value >> i));
}

Bytes triangle() {
    Bytes bytes;
    for (const auto& position : std::array<std::array<float, 3>, 3>{{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}}) {
        for (float value : position) u32(bytes, std::bit_cast<uint32_t>(value));
        for (float value : {0.0f, 0.0f, 1.0f}) u32(bytes, std::bit_cast<uint32_t>(value));
        bytes.insert(bytes.end(), {255, 128, 0, 0});
    }
    bytes.insert(bytes.end(), {0, 0, 1, 0, 2, 0});
    return bytes;
}

std::string base64(const Bytes& bytes) {
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const auto remaining = bytes.size() - i;
        const unsigned a = bytes[i];
        const unsigned b = remaining > 1 ? bytes[i + 1] : 0;
        const unsigned c = remaining > 2 ? bytes[i + 2] : 0;
        text += alphabet[a >> 2];
        text += alphabet[((a & 3) << 4) | (b >> 4)];
        text += remaining > 1 ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
        text += remaining > 2 ? alphabet[c & 63] : '=';
    }
    return text;
}

std::string json(std::string_view buffer_uri) {
    std::string text = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":90)";
    if (!buffer_uri.empty()) text += ",\"uri\":\"" + std::string(buffer_uri) + "\"";
    text += R"(}],
      "bufferViews":[{"buffer":0,"byteLength":84,"byteStride":28},
                     {"buffer":0,"byteOffset":84,"byteLength":6}],
      "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
                   {"bufferView":0,"byteOffset":12,"componentType":5126,"count":3,"type":"VEC3"},
                   {"bufferView":0,"byteOffset":24,"componentType":5121,"normalized":true,"count":3,"type":"VEC2"},
                   {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
      "images":[{"uri":"colors%20base.png"},{"uri":"data:image/png;base64,iVBORw0KGgo="}],
      "textures":[{"source":1},{"source":0}],
      "materials":[{"name":"color","pbrMetallicRoughness":{"baseColorFactor":[0.5,1,1,1],
                    "baseColorTexture":{"index":1}}}],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},
                               "indices":3,"material":0}]}],
      "nodes":[{"children":[1],"translation":[3,5,7]},
               {"mesh":0,"matrix":[-2,0,0,0,0,3,0,0,0,0,1,0,2,0,0,1]},
               {"mesh":0,"translation":[100,100,100]}],
      "scenes":[{"nodes":[0]},{"nodes":[2]}],"scene":0})";
    return text;
}

Bytes glb(std::string text, Bytes buffer) {
    while (text.size() % 4) text.push_back(' ');
    while (buffer.size() % 4) buffer.push_back(0);
    Bytes bytes;
    u32(bytes, 0x46546c67);
    u32(bytes, 2);
    u32(bytes, static_cast<uint32_t>(28 + text.size() + buffer.size()));
    u32(bytes, static_cast<uint32_t>(text.size()));
    u32(bytes, 0x4e4f534a);
    bytes.insert(bytes.end(), text.begin(), text.end());
    u32(bytes, static_cast<uint32_t>(buffer.size()));
    u32(bytes, 0x004e4942);
    bytes.insert(bytes.end(), buffer.begin(), buffer.end());
    return bytes;
}

void check_gltf(const Fixtures& files, std::string_view name, pictor::ModelFormat format) {
    auto result = files.import(name);
    check(result.success, result.error_message);
    check(result.format == format && result.parts.size() == 1 &&
          result.parts[0].vertices.size() == 3 && result.parts[0].indices == std::vector<uint32_t>{0, 2, 1},
          "glTF scene selection and mirrored winding");
    const auto& mesh = result.parts[0];
    const auto& material = result.materials.at(mesh.material_slot);
    const auto& texture = result.textures.at(material.base_color_texture.value());
    check(mesh.vertices[0].position.x == 5 && mesh.vertices[0].normal.z == 1 &&
          mesh.vertices[1].texcoord[0] == 1 && result.bounds.min.x == 3 &&
          result.bounds.max.x == 5 && result.bounds.max.y == 8 && result.bounds.max.z == 7,
          "glTF hierarchical matrix/TRS, stride, normalized UV and bounds");
    check(material.name == "color" && material.base_color[0] == 0.5f &&
          texture.reference == "colors base.png" && result.textures[1].mime_type == "image/png" &&
          result.textures[1].encoded_bytes.size() == 8, "glTF material and images");
}

std::string replace(std::string text, std::string_view from, std::string_view to) {
    const auto pos = text.find(from);
    check(pos != std::string::npos, "replace glTF fixture parameter");
    text.replace(pos, from.size(), to);
    return text;
}

void test_gltf(const Fixtures& files) {
    const auto bytes = triangle();
    const auto external = json("mesh.bin");
    files.write("mesh.bin", bytes);
    files.write("external.gltf", external);
    check_gltf(files, "external.gltf", pictor::ModelFormat::GLTF);
    auto padded = bytes;
    padded.push_back(0);
    files.write("mesh.bin", padded);
    check_gltf(files, "external.gltf", pictor::ModelFormat::GLTF);
    files.write("mesh.bin", bytes);
    files.write("embedded.gltf", json("data:application/octet-stream;base64," + base64(bytes)));
    check_gltf(files, "embedded.gltf", pictor::ModelFormat::GLTF);
    auto binary = glb(json({}), bytes);
    files.write("mesh.glb", binary);
    check_gltf(files, "mesh.glb", pictor::ModelFormat::GLB);

    auto image_bytes = bytes;
    image_bytes.insert(image_bytes.end(), {1, 2, 3, 4});
    auto image_json = replace(json({}), "\"byteLength\":90", "\"byteLength\":94");
    image_json = replace(image_json, "\"byteLength\":6}]",
                         "\"byteLength\":6},{\"buffer\":0,\"byteOffset\":90,\"byteLength\":4}]");
    image_json = replace(image_json, "{\"uri\":\"data:image/png;base64,iVBORw0KGgo=\"}",
                         "{\"bufferView\":2,\"mimeType\":\"image/png\"}");
    image_json = replace(image_json, "\"index\":1", "\"index\":0");
    files.write("image.glb", glb(image_json, image_bytes));
    const auto image_model = files.import("image.glb");
    check(image_model.success, image_model.error_message);
    check(image_model.materials[0].base_color_texture == 1 &&
          image_model.textures[1].encoded_bytes == Bytes{1, 2, 3, 4}, "GLB bufferView image");

    // Use a Unicode character beyond the Windows legacy code pages.
    const fs::path utf8_buffer{u8"mesh-\U0001f4e6.bin"};
    files.write(utf8_buffer, {reinterpret_cast<const char*>(bytes.data()), bytes.size()});
    files.write("unicode.gltf", json("mesh-%F0%9F%93%A6.bin"));
    check_gltf(files, "unicode.gltf", pictor::ModelFormat::GLTF);

    files.write("omitted.gltf", replace(external, "\"scene\":0", "\"scene\":0,\"skins\":[{}],\"animations\":[{}]"));
    const auto omitted = files.import("omitted.gltf");
    check(omitted.success && omitted.diagnostics.size() == 2, "glTF omission diagnostics");

    files.write("invalid.gltf", replace(external, "\"count\":3", "\"count\":4000000000"));
    reject(files, "invalid.gltf", "count out of range");
    files.write("invalid.gltf", replace(external, "\"byteStride\":28", "\"byteStride\":0"));
    reject(files, "invalid.gltf", "stride or alignment");
    files.write("invalid.gltf", replace(external, "\"byteLength\":84", "\"byteLength\":64"));
    reject(files, "invalid.gltf", "accessor exceeds bufferView");
    files.write("invalid.gltf", replace(external, "\"byteLength\":84", "\"byteLength\":92"));
    reject(files, "invalid.gltf", "bufferView exceeds buffer");
    files.write("invalid.gltf", replace(external, "\"scene\":0", "\"scene\":0,\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]"));
    reject(files, "invalid.gltf", "KHR_draco_mesh_compression");
    files.write("invalid.gltf", json("%2e%2e/mesh.bin"));
    reject(files, "invalid.gltf", "escapes");
    files.write("invalid.gltf", "{");
    reject(files, "invalid.gltf", "glTF JSON");
    files.write("invalid.gltf", replace(external, "\"byteLength\":90", "\"byteLength\":91"));
    reject(files, "invalid.gltf", "shorter than its byteLength");
    auto bad_index = bytes;
    bad_index[88] = 3;
    files.write("mesh.bin", bad_index);
    reject(files, "external.gltf", "vertex index out of range");
    binary[12] = static_cast<uint8_t>(binary[12] ^ 1u);
    files.write("invalid.glb", binary);
    reject(files, "invalid.glb", "chunk length mismatch");
    binary.pop_back();
    files.write("invalid.glb", binary);
    reject(files, "invalid.glb", "declared length mismatch");
}

} // namespace

int main() {
    try {
        const Fixtures files;
        test_obj(files);
        test_gltf(files);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
