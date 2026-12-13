#pragma once

// Internal: cell package manifest reader for WorldPartitionStream.

#include "pictor/culling/world_partition_stream.h"

#include <filesystem>
#include <string>

namespace pictor::world_partition_manifest {

/// Reads `manifest_path` with a bounded loader rooted at its parent
/// directory and validates it into `out`. Returns false with a short reason
/// in `error` on failure; `out` is unspecified then.
bool read(const std::filesystem::path& manifest_path, WorldPartitionManifest& out, std::string& error);

} // namespace pictor::world_partition_manifest
