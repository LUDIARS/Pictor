#include "model_import_internal.h"

#include <algorithm>

namespace pictor::model_import {

std::string path_string(const std::filesystem::path& path) {
    const auto utf8 = path.generic_u8string();
    return {utf8.begin(), utf8.end()};
}

ModelFormat detect_file_format(std::string_view path) {
    const auto dot = path.rfind('.');
    if (dot == path.npos) return ModelFormat::UNKNOWN;
    std::string extension(path.substr(dot + 1));
    for (auto& ch : extension) {
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
    }
    static constexpr std::pair<std::string_view, ModelFormat> formats[] = {
        {"fbx", ModelFormat::FBX}, {"obj", ModelFormat::OBJ}, {"pmx", ModelFormat::MMD_PMX},
        {"pmd", ModelFormat::MMD_PMD}, {"gltf", ModelFormat::GLTF}, {"glb", ModelFormat::GLB},
        {"dae", ModelFormat::COLLADA}
    };
    for (const auto& [name, format] : formats) {
        if (extension == name) return format;
    }
    return ModelFormat::UNKNOWN;
}

std::vector<uint8_t> Source::fetch_from(const std::string& root, std::string_view path) {
    if (root.empty()) invalid("model source root is not configured");
    if (!budget_.consume(0, 1, 1)) invalid("too many model files");
    FileSystemResourceLoader bounded(root, budget_.remaining().bytes);
    std::string error;
    auto bytes = bounded.fetch_utf8(path, &error);
    if (!error.empty()) invalid(error);
    charge_bytes(bytes.size());
    return bytes;
}

std::string relative_reference(std::string_view uri, std::string_view owner, bool uri_encoded) {
    if (uri.empty() || uri.size() > 4096) invalid("invalid resource path length");
    std::string path;
    path.reserve(uri.size());
    for (size_t i = 0; i < uri.size(); ++i) {
        char ch = uri[i];
        if (uri_encoded && ch == '%') {
            if (uri.size() - i < 3) invalid("invalid resource URI escape");
            unsigned value = 0;
            const char* end = uri.data() + i + 3;
            const auto decoded = std::from_chars(uri.data() + i + 1, end, value, 16);
            if (decoded.ec != std::errc{} || decoded.ptr != end) invalid("invalid resource URI escape");
            ch = static_cast<char>(value);
            i += 2;
        } else if (uri_encoded && (ch == '?' || ch == '#')) {
            invalid("resource URI query or fragment is unsupported");
        }
        if (static_cast<unsigned char>(ch) < 32 || ch == ':') invalid("invalid resource path");
        path.push_back(ch == '\\' ? '/' : ch);
    }
    if (path.front() == '/') invalid("absolute resource path rejected");
    const std::filesystem::path relative{std::u8string(path.begin(), path.end())};
    for (const auto& component : relative) {
        if (component == "..") invalid("resource path escapes its directory");
    }
    const std::filesystem::path parent{std::u8string(owner.begin(), owner.end())};
    auto resolved = (parent.parent_path() / relative).lexically_normal();
    if (!resolved.has_filename() || resolved.filename() == ".") invalid("empty resource filename");
    return path_string(resolved);
}

void finish_part(ModelImportResult& result, ImportedModelPart part, size_t& name_bytes) {
    if (part.indices.empty()) invalid("mesh part has no triangles");
    if (result.parts.size() >= max_parts) invalid("too many mesh parts");
    charge(name_bytes, part.name.size(), max_name_bytes, "model part names exceed the byte budget");
    const auto& first = part.vertices[part.indices.front()].position;
    part.bounds = {first, first};
    for (auto index : part.indices) {
        const auto& p = part.vertices[index].position;
        part.bounds.min = {std::min(part.bounds.min.x, p.x), std::min(part.bounds.min.y, p.y),
                           std::min(part.bounds.min.z, p.z)};
        part.bounds.max = {std::max(part.bounds.max.x, p.x), std::max(part.bounds.max.y, p.y),
                           std::max(part.bounds.max.z, p.z)};
    }
    result.bounds = result.parts.empty() ? part.bounds : result.bounds.merge(part.bounds);
    result.parts.push_back(std::move(part));
}

} // namespace pictor::model_import
