#pragma once

#include "pictor/core/parse_limits.h"
#include "pictor/data/model_importer.h"
#include "pictor/visus/resource_loader.h"

#include <lorica/input_budget.hpp>

#include <charconv>
#include <cmath>
#include <span>
#include <stdexcept>
#include <string_view>

namespace pictor::model_import {

inline constexpr size_t max_asset_bytes = parse_limits::kMaxModelImportBytes;
inline constexpr size_t max_files = parse_limits::kMaxModelImportFiles;
inline constexpr size_t max_name_bytes = parse_limits::kMaxModelImportNameBytes;
inline constexpr size_t max_vertices = 2'000'000;
inline constexpr size_t max_indices = 6'000'000;
inline constexpr size_t max_parts = 16'384;

[[noreturn]] inline void invalid(std::string_view message) {
    throw std::runtime_error(std::string(message));
}

inline void charge(size_t& used, size_t count, size_t limit, std::string_view what) {
    if (count > limit - used) invalid(what);
    used += count;
}

inline float finite_float(double value) {
    if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<float>::max())
        invalid("non-finite or out-of-range model number");
    return static_cast<float>(value);
}

inline std::string_view text_view(std::span<const uint8_t> bytes) {
    if (bytes.empty()) return {};
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

/// Bounded reader for one import. A cell import also has a shared root
/// (`pack_root/shared`) and fetches external image bytes; both roots draw on
/// the same budget: bytes read or decoded (max_asset_bytes) and files opened
/// (max_files).
class Source {
public:
    explicit Source(std::string root) : root_(std::move(root)) {}
    std::vector<uint8_t> fetch(std::string_view path) { return fetch_from(root_, path); }
    void charge_bytes(size_t bytes) {
        if (!budget_.consume(bytes, 0, 0)) invalid("model byte budget exceeded");
    }

    void enable_cell_images(std::string shared_root) { shared_root_ = std::move(shared_root); }
    bool fetches_images() const { return !shared_root_.empty(); }
    std::vector<uint8_t> fetch_shared(std::string_view path) { return fetch_from(shared_root_, path); }

private:
    std::vector<uint8_t> fetch_from(const std::string& root, std::string_view path);
    std::string root_;
    std::string shared_root_;
    lorica::input_budget budget_{{max_asset_bytes, max_files, max_files, 0}};
};

std::string relative_reference(std::string_view uri, std::string_view owner = {}, bool uri_encoded = false);
std::string path_string(const std::filesystem::path& path);
ModelFormat detect_file_format(std::string_view path);
ModelImportResult load_obj(Source& source, std::span<const uint8_t> bytes, ModelFormat format);
ModelImportResult load_gltf(Source& source, std::span<const uint8_t> bytes, ModelFormat format);
/// Appends `part` to `result`. `name_bytes` is the importer's running total of
/// part name bytes, charged against max_name_bytes.
void finish_part(ModelImportResult& result, ImportedModelPart part, size_t& name_bytes);

} // namespace pictor::model_import
