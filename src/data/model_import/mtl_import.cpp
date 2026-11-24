#include "obj_text.h"

namespace pictor::model_import {
namespace {

std::string_view map_path(std::string_view args) {
    args = trim(args);
    while (args.starts_with('-')) {
        const auto option = token(args);
        size_t count = 1;
        if (option == "-mm") count = 2;
        else if (option == "-o" || option == "-s" || option == "-t") {
            for (size_t i = 0; i < 3; ++i) {
                auto rest = args;
                const auto word = token(rest);
                if (word.empty()) break;
                double value = 0;
                const auto end = word.data() + word.size();
                const auto parsed = float_parse::parse_double(word.data(), end, value);
                if (parsed.ec != std::errc{} || parsed.ptr != end) break;
                args = rest;
            }
            args = trim(args);
            continue;
        } else if (option != "-blendu" && option != "-blendv" && option != "-boost" &&
                   option != "-texres" && option != "-clamp" && option != "-bm" &&
                   option != "-imfchan" && option != "-type" && option != "-cc") {
            invalid("unsupported MTL texture option");
        }
        for (size_t i = 0; i < count; ++i) {
            if (token(args).empty()) invalid("missing MTL texture option argument");
        }
        args = trim(args);
    }
    return args;
}

} // namespace

size_t ObjMaterials::slot(std::string_view name) {
    if (name.size() > 4096) invalid("OBJ material name too long");
    if (const auto found = slots_.find(name); found != slots_.end()) return found->second;
    if (result_.materials.size() >= max_parts) invalid("too many OBJ materials");
    const auto index = result_.materials.size();
    ImportedModelMaterial material;
    material.name = name;
    slots_.emplace(material.name, index);
    result_.materials.push_back(std::move(material));
    return index;
}

size_t ObjMaterials::texture(std::string_view path, std::string_view owner) {
    auto ref = relative_reference(path, owner);
    if (const auto found = textures_.find(ref); found != textures_.end()) return found->second;
    if (result_.textures.size() >= max_parts) invalid("too many OBJ textures");
    const auto index = result_.textures.size();
    textures_.emplace(ref, index);
    result_.textures.push_back({std::move(ref), {}, {}});
    return index;
}

void ObjMaterials::read(Source& source, const std::string& reference) {
    const auto bytes = source.fetch(reference);
    auto text = text_view(bytes);
    std::optional<size_t> current;
    while (!text.empty()) {
        auto args = line(text);
        const auto key = token(args);
        if (key == "newmtl") {
            const auto name = trim(args);
            if (name.empty()) invalid("missing MTL material name");
            current = slot(name);
            continue;
        }
        if (!current) continue;
        auto& material = result_.materials[*current];
        if (key == "Kd") {
            for (size_t i = 0; i < 3; ++i) material.base_color[i] = obj_number(token(args));
        } else if (key == "map_Kd") {
            material.base_color_texture = texture(map_path(args), reference);
        } else if (key == "map_Bump" || key == "map_bump" || key == "bump") {
            material.bump_texture = texture(map_path(args), reference);
        } else if (key == "map_Ks") {
            material.specular_texture = texture(map_path(args), reference);
        }
    }
}

} // namespace pictor::model_import
