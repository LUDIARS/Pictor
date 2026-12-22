#pragma once
// @spec SPEC-PC-VECTOR-TEXT (spec/feature/subsystem/text.md)
// Shared sfnt table-directory reader. FontLoader (metrics/cmap) and the
// vector outline decoder must look at the same face of a TrueType
// Collection, so both resolve tables through this one function.
#include <cstdint>
#include <span>
#include <vector>

namespace pictor::detail {

struct SfntTableRecord {
    uint32_t tag    = 0;
    uint32_t offset = 0;  // from the start of the file (also inside a .ttc)
    uint32_t length = 0;
};

enum class SfntDirectoryError : uint8_t {
    None,
    Truncated,          // file shorter than the header / offset table / records
    EmptyCollection,    // ttcf with numFonts == 0
    FaceOutOfRange,     // ttcf face offset points outside the file
    NestedCollection,   // ttcf face offset points at another ttcf header
};

struct SfntDirectory {
    uint32_t           face_offset = 0;  // offset table of the chosen face
    uint32_t           sfnt_version = 0; // 0x00010000 / 'true' / 'OTTO'
    std::vector<SfntTableRecord> tables;
    SfntDirectoryError error = SfntDirectoryError::Truncated;
    bool ok() const { return error == SfntDirectoryError::None; }
};

constexpr uint32_t sfnt_tag(char a, char b, char c, char d) {
    return (uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) |
           (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d));
}

/// Reads the table directory of a plain sfnt, or of the first face of a
/// TrueType Collection ('ttcf'). Ranges are checked in 64-bit arithmetic.
/// On error, `tables` is empty and `error` names the reason.
/// Table record ranges are not checked here; callers validate the tables they use.
SfntDirectory read_sfnt_directory(std::span<const uint8_t> file);

} // namespace pictor::detail
