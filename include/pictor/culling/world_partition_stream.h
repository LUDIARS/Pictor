#pragma once

#include "pictor/culling/world_partition.h"
#include "pictor/data/model_importer.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace pictor {

// ============================================================
// World Partition cell streaming
//
// A cell package is a directory:
//   <pack_root>/manifest.json   (any name; its parent is pack_root)
//   <pack_root>/cells/<cell>.glb
//   <pack_root>/shared/...      (images referenced as ../shared/<rel>)
//
// WorldPartitionStream decides which cells to load / unload / draw around a
// focus point. It owns no GPU resources and never loads by itself: the host
// calls update(), loads the requested cells (load_cell), uploads them, and
// reports the outcome with mark_cell_loaded / mark_cell_unloaded.
// ============================================================

struct WorldPartitionCellDesc {
    std::string id;
    std::array<int32_t, 3> coord{};
    std::string file;              // single .glb name beneath <pack_root>/cells
    AABB bounds{};
    uint32_t triangle_count = 0;
    bool always_resident = false;
};

struct WorldPartitionManifest {
    uint32_t version = 1;
    float cell_size = 32.0f;
    float3 origin{};
    AABB bounds{};
    std::vector<WorldPartitionCellDesc> cells;
};

/// Radii are distances from the focus point to a cell AABB. Limits of 0 are
/// unlimited.
struct WorldPartitionStreamConfig {
    float load_radius = 160.0f;
    float unload_radius = 200.0f;     // < load_radius is raised to load_radius
    uint32_t max_loaded_cells = 128;
    uint32_t max_loads_per_update = 4;
};

/// Cell indices into WorldPartitionManifest::cells.
struct WorldPartitionUpdate {
    std::vector<uint32_t> cells_to_load;    // always_resident first, then nearest first
    std::vector<uint32_t> cells_to_unload;
    std::vector<uint32_t> visible_cells;    // loaded cells to draw this frame
};

class WorldPartitionStream {
public:
    /// Upper bound on manifest cells (DoS guard). The manifest JSON parser
    /// accepts at most 100,000 values and a cell takes at least 12, so a
    /// larger value could never be reached.
    static constexpr uint32_t kMaxCells = 8192;

    /// Reads and validates the manifest; pack_root becomes its parent
    /// directory. On failure the previous state is kept and `error` (when
    /// non-null) receives a short reason. On success every cell starts
    /// unloaded.
    bool load_manifest(const std::filesystem::path& manifest_path, std::string* error = nullptr);

    void configure(const WorldPartitionStreamConfig& config);
    const WorldPartitionStreamConfig& config() const { return config_; }

    /// Plans this frame's streaming work. `frustum` (optional) narrows
    /// visible_cells to cells intersecting it. Does not change state.
    WorldPartitionUpdate update(const float3& focus_position, const Frustum* frustum = nullptr) const;

    /// Imports the cell's GLB (ModelImporter::import_cell). Thread-safe with
    /// respect to other const calls.
    ModelImportResult load_cell(uint32_t cell_index) const;

    void mark_cell_loaded(uint32_t cell_index);
    void mark_cell_unloaded(uint32_t cell_index);
    bool is_cell_loaded(uint32_t cell_index) const;

    const WorldPartitionManifest& manifest() const { return manifest_; }
    const std::filesystem::path& pack_root() const { return pack_root_; }
    uint32_t loaded_count() const { return loaded_count_; }
    /// Cell AABBs registered with object index == cell index.
    const WorldPartition& partition() const { return partition_; }

private:
    void collect_load_candidates(const float3& focus, std::vector<uint32_t>& out) const;

    WorldPartitionManifest manifest_;
    std::filesystem::path pack_root_;
    WorldPartitionStreamConfig config_;
    WorldPartition partition_;
    std::vector<uint8_t> loaded_;   // 1 per manifest cell
    uint32_t loaded_count_ = 0;
};

} // namespace pictor
