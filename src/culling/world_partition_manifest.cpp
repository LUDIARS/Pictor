#include "world_partition_manifest.h"

#include "pictor/visus/resource_loader.h"
#include "../visus/visus_json.h"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace pictor::world_partition_manifest {
namespace {

// Manifest format (snake_case, mirrors WorldPartitionManifest):
// {"version":1,"cell_size":32,"origin":[x,y,z],"bounds":{"min":[..],"max":[..]},
//  "cells":[{"id":"c_0_0_0","coord":[0,0,0],"file":"c_0_0_0.glb",
//            "bounds":{"min":[..],"max":[..]},"triangle_count":0,"always_resident":false}]}

constexpr size_t kMaxIdBytes = 256;

// WorldPartition (world_partition.cpp) turns (position - origin) * (1 / cell_size)
// into int32 in float and packs 21 signed bits per axis into a cell key, and its
// configure() turns world_size / cell_size into uint32. Values the manifest can
// declare must keep those conversions in range: a float-to-int conversion out of
// range is undefined, and an index beyond 21 bits aliases another cell's key.
// Values and reasons: spec/plan/2026-11-11-lorica-adoption.md §7.
constexpr double kMinCellSize = 1e-3;     // 1 mm; also keeps 1 / cell_size finite in float
constexpr double kMaxCoordinate = 1e12;   // |x|; sums and differences stay far from float overflow
constexpr float kMaxCellIndex = static_cast<float>((1 << 20) - 2);  // 21-bit signed key, 2 cells of margin
constexpr float kMaxGridDivisions = static_cast<float>(1 << 21);

[[noreturn]] void invalid(std::string_view message) {
    throw std::runtime_error("world partition manifest: " + std::string(message));
}

std::string utf8_path(const std::filesystem::path& path) {
    const auto utf8 = path.generic_u8string();
    return {utf8.begin(), utf8.end()};
}

const VisusMetadata& object(const VisusValue& value, std::string_view what) {
    if (!value.is_object()) invalid(std::string(what) + " must be an object");
    return value.as_object();
}

const VisusValue& required(const VisusMetadata& obj, std::string_view key) {
    if (const auto* value = obj.find(key)) return *value;
    invalid("missing field: " + std::string(key));
}

double finite_number(const VisusValue& value, std::string_view what) {
    if (!value.is_number() || !std::isfinite(value.as_number()) ||
        std::abs(value.as_number()) > std::numeric_limits<float>::max())
        invalid(std::string(what) + " must be a finite number");
    return value.as_number();
}

double integral(const VisusValue& value, std::string_view what, double min, double max) {
    const auto n = finite_number(value, what);
    if (std::floor(n) != n || n < min || n > max) invalid(std::string(what) + " out of range");
    return n;
}

float coordinate(const VisusValue& value, std::string_view what) {
    const auto n = finite_number(value, what);
    if (std::abs(n) > kMaxCoordinate) invalid(std::string(what) + " coordinate out of range");
    return static_cast<float>(n);
}

float3 vec3(const VisusValue& value, std::string_view what) {
    if (!value.is_array() || value.as_array().size() != 3) invalid(std::string(what) + " must be [x,y,z]");
    const auto& a = value.as_array();
    return {coordinate(a[0], what), coordinate(a[1], what), coordinate(a[2], what)};
}

AABB aabb(const VisusValue& value, std::string_view what) {
    const auto& obj = object(value, what);
    AABB box{vec3(required(obj, "min"), what), vec3(required(obj, "max"), what)};
    if (box.min.x > box.max.x || box.min.y > box.max.y || box.min.z > box.max.z)
        invalid(std::string(what) + " has min > max");
    return box;
}

WorldPartitionCellDesc read_cell(const VisusValue& value) {
    const auto& obj = object(value, "cell");
    WorldPartitionCellDesc cell;
    const auto& id = required(obj, "id");
    if (!id.is_string() || id.as_string().empty() || id.as_string().size() > kMaxIdBytes)
        invalid("cell id must be a non-empty string");
    cell.id = id.as_string();
    const auto& file = required(obj, "file");
    if (!file.is_string() || !ModelImporter::is_safe_cell_filename(file.as_string()))
        invalid("unsafe cell file (expected a single .glb name): " + cell.id);
    cell.file = file.as_string();
    cell.bounds = aabb(required(obj, "bounds"), "cell bounds");
    if (const auto* coord = obj.find("coord")) {
        if (!coord->is_array() || coord->as_array().size() != 3) invalid("cell coord must be [x,y,z]");
        for (size_t i = 0; i < 3; ++i) {
            cell.coord[i] = static_cast<int32_t>(integral(coord->as_array()[i], "cell coord",
                std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()));
        }
    }
    if (const auto* triangles = obj.find("triangle_count")) {
        cell.triangle_count = static_cast<uint32_t>(
            integral(*triangles, "cell triangle_count", 0, std::numeric_limits<uint32_t>::max()));
    }
    if (const auto* resident = obj.find("always_resident")) {
        if (!resident->is_bool()) invalid("cell always_resident must be a boolean");
        cell.always_resident = resident->as_bool();
    }
    return cell;
}

// The same float arithmetic as WorldPartition::position_to_indices (cell key of
// each cell's AABB center) and WorldPartition::configure (grid divisions of the
// extent WorldPartitionStream::load_manifest passes as world_size).
void check_grid(const WorldPartitionManifest& manifest) {
    const auto& origin = manifest.origin;
    const float inv_cell_size = 1.0f / manifest.cell_size;
    for (const auto& cell : manifest.cells) {
        const auto c = cell.bounds.center();
        for (const float offset : {c.x - origin.x, c.y - origin.y, c.z - origin.z}) {
            if (!(std::abs(std::floor(offset * inv_cell_size)) <= kMaxCellIndex))
                invalid("cell lies outside the partition grid: " + cell.id);
        }
    }
    const auto& max = manifest.bounds.max;
    for (const float extent : {max.x - origin.x, max.y - origin.y, max.z - origin.z}) {
        if (!(extent / manifest.cell_size <= kMaxGridDivisions)) invalid("bounds exceed the partition grid");
    }
}

WorldPartitionManifest parse(const VisusMetadata& root) {
    WorldPartitionManifest manifest;
    manifest.version = static_cast<uint32_t>(integral(required(root, "version"), "version", 0, 1u << 30));
    if (manifest.version != 1) invalid("unsupported version");
    const auto cell_size = finite_number(required(root, "cell_size"), "cell_size");
    if (cell_size <= 0) invalid("cell_size must be positive");
    if (cell_size < kMinCellSize || cell_size > kMaxCoordinate) invalid("cell_size out of range");
    manifest.cell_size = static_cast<float>(cell_size);
    if (const auto* origin = root.find("origin")) manifest.origin = vec3(*origin, "origin");

    const auto& cells = required(root, "cells");
    if (!cells.is_array() || cells.as_array().empty()) invalid("cells must be a non-empty array");
    if (cells.as_array().size() > WorldPartitionStream::kMaxCells) invalid("too many cells");
    manifest.cells.reserve(cells.as_array().size());
    for (const auto& cell : cells.as_array()) manifest.cells.push_back(read_cell(cell));

    if (const auto* bounds = root.find("bounds")) {
        manifest.bounds = aabb(*bounds, "bounds");
    } else {
        manifest.bounds = manifest.cells.front().bounds;
        for (const auto& cell : manifest.cells) manifest.bounds = manifest.bounds.merge(cell.bounds);
    }
    check_grid(manifest);
    return manifest;
}

} // namespace

bool read(const std::filesystem::path& manifest_path, WorldPartitionManifest& out, std::string& error) {
    try {
        const auto filename = utf8_path(manifest_path.filename());
        if (filename.empty()) invalid("manifest path has no filename");
        const auto root = manifest_path.has_parent_path() ? utf8_path(manifest_path.parent_path()) : ".";
        FileSystemResourceLoader loader(root, visus_json::kMaxInputBytes);
        std::string fetch_error;
        const auto bytes = loader.fetch_utf8(filename, &fetch_error);
        if (!fetch_error.empty()) invalid(fetch_error);
        VisusValue document;
        std::string parse_error;
        const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        if (!visus_json::parse(text, document, &parse_error)) invalid("invalid JSON: " + parse_error);
        out = parse(object(document, "manifest"));
        return true;
    } catch (const std::runtime_error& e) {
        error = e.what();
    } catch (const std::bad_alloc&) {
        error = "world partition manifest: allocation failed";
    }
    return false;
}

} // namespace pictor::world_partition_manifest
