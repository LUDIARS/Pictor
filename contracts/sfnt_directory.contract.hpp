#pragma once

#include "../src/data/model_import/model_import_contract.h"
#include "../src/text/sfnt_directory.h"

#include <cstdint>
#include <span>

namespace pictor::detail {
// C-3: a resolved face lies inside the file with all of its table records,
// a collection resolves to its first face (never another ttcf header), and a
// rejected directory carries no tables.
inline const auto sfnt_directory_contract = augur::post_only(
    [](const SfntDirectory& result, const std::span<const uint8_t>& file) {
        if (!result.ok()) return result.tables.empty();
        const uint64_t size = file.size();
        const uint64_t end = uint64_t(result.face_offset) + 12 + uint64_t(result.tables.size()) * 16;
        if (end > size) return false;
        auto u32 = [&](uint64_t at) {
            return (uint32_t(file[at]) << 24) | (uint32_t(file[at + 1]) << 16) |
                   (uint32_t(file[at + 2]) << 8) | uint32_t(file[at + 3]);
        };
        if (u32(result.face_offset) == sfnt_tag('t','t','c','f')) return false;
        if (u32(0) != sfnt_tag('t','t','c','f')) return result.face_offset == 0;
        return u32(8) > 0 && u32(12) == result.face_offset;
    });
}
