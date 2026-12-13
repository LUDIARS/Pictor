#include "pictor/culling/world_partition_stream.h"

#include "world_partition_manifest.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace pictor {
namespace {

bool finite(const float3& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

float squared(float radius) { return radius * radius; }

} // namespace

bool WorldPartitionStream::load_manifest(const std::filesystem::path& manifest_path, std::string* error) {
    WorldPartitionManifest manifest;
    std::string reason;
    if (!world_partition_manifest::read(manifest_path, manifest, reason)) {
        if (error) *error = std::move(reason);
        return false;
    }

    std::vector<AABB> bounds;
    bounds.reserve(manifest.cells.size());
    for (const auto& cell : manifest.cells) bounds.push_back(cell.bounds);
    const auto& b = manifest.bounds;
    const float extent = std::max({b.max.x - manifest.origin.x, b.max.y - manifest.origin.y,
                                   b.max.z - manifest.origin.z, manifest.cell_size});
    WorldPartitionConfig grid;
    grid.origin = manifest.origin;
    grid.cell_size = manifest.cell_size;
    grid.world_size = extent;
    partition_.configure(grid);
    partition_.rebuild(bounds.data(), static_cast<uint32_t>(bounds.size()));

    manifest_ = std::move(manifest);
    pack_root_ = manifest_path.has_parent_path() ? manifest_path.parent_path() : std::filesystem::path(".");
    loaded_.assign(manifest_.cells.size(), 0);
    loaded_count_ = 0;
    if (error) error->clear();
    return true;
}

void WorldPartitionStream::configure(const WorldPartitionStreamConfig& config) {
    config_ = config;
    if (!std::isfinite(config_.load_radius) || config_.load_radius < 0.0f) config_.load_radius = 0.0f;
    if (!std::isfinite(config_.unload_radius) || config_.unload_radius < config_.load_radius)
        config_.unload_radius = config_.load_radius;
}

void WorldPartitionStream::collect_load_candidates(const float3& focus, std::vector<uint32_t>& out) const {
    std::vector<const PartitionCell*> groups(partition_.cell_count());
    const auto group_count = partition_.query_radius(focus, config_.load_radius, groups.data(),
                                                     static_cast<uint32_t>(groups.size()));
    const float load_sq = squared(config_.load_radius);
    for (uint32_t g = 0; g < group_count; ++g) {
        for (const auto index : groups[g]->object_indices) {
            const auto& cell = manifest_.cells[index];
            if (!loaded_[index] && !cell.always_resident &&
                point_aabb_distance_sq(focus, cell.bounds) <= load_sq)
                out.push_back(index);
        }
    }
    for (uint32_t i = 0; i < manifest_.cells.size(); ++i) {
        if (!loaded_[i] && manifest_.cells[i].always_resident) out.push_back(i);
    }
}

WorldPartitionUpdate WorldPartitionStream::update(const float3& focus_position, const Frustum* frustum) const {
    WorldPartitionUpdate result;
    if (manifest_.cells.empty() || !finite(focus_position)) return result;

    const float unload_sq = squared(config_.unload_radius);
    for (uint32_t i = 0; i < manifest_.cells.size(); ++i) {
        if (!loaded_[i]) continue;
        const auto& cell = manifest_.cells[i];
        if (!cell.always_resident && point_aabb_distance_sq(focus_position, cell.bounds) > unload_sq) {
            result.cells_to_unload.push_back(i);
        } else if (!frustum || frustum->test_aabb(cell.bounds)) {
            result.visible_cells.push_back(i);
        }
    }

    std::vector<uint32_t> candidates;
    collect_load_candidates(focus_position, candidates);
    std::sort(candidates.begin(), candidates.end(), [&](uint32_t a, uint32_t b) {
        const auto& ca = manifest_.cells[a];
        const auto& cb = manifest_.cells[b];
        if (ca.always_resident != cb.always_resident) return ca.always_resident;
        const float da = point_aabb_distance_sq(focus_position, ca.bounds);
        const float db = point_aabb_distance_sq(focus_position, cb.bounds);
        return da != db ? da < db : a < b;
    });

    size_t budget = candidates.size();
    if (config_.max_loads_per_update != 0) budget = std::min<size_t>(budget, config_.max_loads_per_update);
    if (config_.max_loaded_cells != 0) {
        const size_t resident = loaded_count_ - result.cells_to_unload.size();
        const size_t room = config_.max_loaded_cells > resident ? config_.max_loaded_cells - resident : 0;
        budget = std::min(budget, room);
    }
    result.cells_to_load.assign(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(budget));
    return result;
}

ModelImportResult WorldPartitionStream::load_cell(uint32_t cell_index) const {
    if (cell_index >= manifest_.cells.size()) {
        ModelImportResult failure;
        failure.format = ModelFormat::GLB;
        failure.error_message = "world partition cell index out of range";
        return failure;
    }
    return ModelImporter{}.import_cell(pack_root_, manifest_.cells[cell_index].file);
}

void WorldPartitionStream::mark_cell_loaded(uint32_t cell_index) {
    if (cell_index >= loaded_.size() || loaded_[cell_index]) return;
    loaded_[cell_index] = 1;
    ++loaded_count_;
}

void WorldPartitionStream::mark_cell_unloaded(uint32_t cell_index) {
    if (cell_index >= loaded_.size() || !loaded_[cell_index]) return;
    loaded_[cell_index] = 0;
    --loaded_count_;
}

bool WorldPartitionStream::is_cell_loaded(uint32_t cell_index) const {
    return cell_index < loaded_.size() && loaded_[cell_index] != 0;
}

} // namespace pictor
