// @spec SPEC-PC-VECTOR-TEXT (spec/feature/subsystem/text.md)
#include "sfnt_directory.h"
#include "model_import_contract.h" /* augur-inject:import:fce195f0 */
#include "../../contracts/sfnt_directory.contract.hpp" /* augur-inject:contract-predicate:c56d87dc */

namespace pictor::detail {
namespace {
constexpr uint64_t offset_table_size = 12;   // sfntVersion, numTables, search fields
constexpr uint64_t table_record_size = 16;   // tag, checksum, offset, length
constexpr uint64_t ttc_header_size   = 12;   // 'ttcf', version, numFonts

uint16_t read_u16(std::span<const uint8_t> bytes, uint64_t at) {
    return static_cast<uint16_t>((bytes[at] << 8) | bytes[at + 1]);
}
uint32_t read_u32(std::span<const uint8_t> bytes, uint64_t at) {
    return (uint32_t(bytes[at]) << 24) | (uint32_t(bytes[at + 1]) << 16) |
           (uint32_t(bytes[at + 2]) << 8) | uint32_t(bytes[at + 3]);
}
bool fits(std::span<const uint8_t> bytes, uint64_t offset, uint64_t length) {
    const uint64_t size = bytes.size();
    return offset <= size && length <= size - offset;
}
SfntDirectory fail(SfntDirectoryError error) {
    SfntDirectory result;
    result.error = error;
    return result;
}
}

SfntDirectory read_sfnt_directory(std::span<const uint8_t> file) { return ::augur::invoke_observed(::augur::ContractSpec{"C-3", "9a1036c4", "src/text/sfnt_directory.cpp:28"}, pictor::detail::sfnt_directory_contract, [&]() -> SfntDirectory { /* augur-inject:contract-wrap:9a1036c4 */
    if (!fits(file, 0, offset_table_size)) return fail(SfntDirectoryError::Truncated);

    uint64_t face = 0;
    if (read_u32(file, 0) == sfnt_tag('t','t','c','f')) {
        // Only the first face is used; it is the one FontLoader exposes.
        const uint64_t num_fonts = read_u32(file, 8);
        if (num_fonts == 0) return fail(SfntDirectoryError::EmptyCollection);
        if (!fits(file, ttc_header_size, num_fonts * 4)) return fail(SfntDirectoryError::Truncated);
        face = read_u32(file, ttc_header_size);
        if (!fits(file, face, offset_table_size)) return fail(SfntDirectoryError::FaceOutOfRange);
        if (read_u32(file, face) == sfnt_tag('t','t','c','f'))
            return fail(SfntDirectoryError::NestedCollection);
    }

    const uint64_t count = read_u16(file, face + 4);
    if (!fits(file, face + offset_table_size, count * table_record_size))
        return fail(SfntDirectoryError::Truncated);

    SfntDirectory result;
    result.face_offset  = static_cast<uint32_t>(face);
    result.sfnt_version = read_u32(file, face);
    result.tables.reserve(static_cast<size_t>(count));
    for (uint64_t i = 0; i < count; ++i) {
        const uint64_t at = face + offset_table_size + i * table_record_size;
        result.tables.push_back({read_u32(file, at), read_u32(file, at + 8), read_u32(file, at + 12)});
    }
    result.error = SfntDirectoryError::None;
    return result;
}, file); /* augur-inject:contract-end:9a1036c4 */ }

} // namespace pictor::detail
