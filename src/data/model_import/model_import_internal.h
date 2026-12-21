#pragma once

#include "pictor/data/model_importer.h"
#include "pictor/visus/resource_loader.h"

#include <charconv>
#include <cmath>
#include <span>
#include <stdexcept>
#include <string_view>

namespace pictor::model_import {

inline constexpr size_t max_asset_bytes = size_t{128} << 20;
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
/// the same byte budget.
class Source {
public:
    explicit Source(std::string root) : root_(std::move(root)) {}
    std::vector<uint8_t> fetch(std::string_view path) { return fetch_from(root_, path); }
    /// A cell import carries more aggregate resource bytes than one file may hold.
    size_t byte_budget() const { return fetches_images() ? (size_t{160} << 20) : max_asset_bytes; }
    void charge_bytes(size_t bytes) { charge(bytes_, bytes, byte_budget(), "model byte budget exceeded"); }

    void enable_cell_images(std::string shared_root) { shared_root_ = std::move(shared_root); }
    bool fetches_images() const { return !shared_root_.empty(); }
    std::vector<uint8_t> fetch_shared(std::string_view path) { return fetch_from(shared_root_, path); }

private:
    std::vector<uint8_t> fetch_from(const std::string& root, std::string_view path);
    std::string root_;
    std::string shared_root_;
    size_t bytes_ = 0;
};

std::string relative_reference(std::string_view uri, std::string_view owner = {}, bool uri_encoded = false);
std::string path_string(const std::filesystem::path& path);
ModelFormat detect_file_format(std::string_view path);
ModelImportResult load_obj(Source& source, std::span<const uint8_t> bytes, ModelFormat format);
ModelImportResult load_gltf(Source& source, std::span<const uint8_t> bytes, ModelFormat format);
void finish_part(ModelImportResult& result, ImportedModelPart part);

} // namespace pictor::model_import
