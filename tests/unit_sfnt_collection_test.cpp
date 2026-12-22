/// SPEC-PC-VECTOR-TEXT: TrueType Collection (.ttc) faces for vector text.
///
/// Builds tiny fonts from bytes (no system fonts): one glyph 'A' as a
/// triangle. The same face is wrapped as a plain .ttf and as a .ttc, and
/// malformed collections (no fonts, face offset out of range, nested ttcf,
/// CFF face) must be rejected.

#include "pictor/text/font_loader.h"
#include "pictor/text/text_svg_renderer.h"
#include "../src/text/sfnt_directory.h"
#include "../src/text/truetype_outline.h"
#include "test_common.h"

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using namespace pictor;
using namespace pictor_test;
using Bytes = std::vector<uint8_t>;

namespace {

void u16(Bytes& b, uint32_t v) { b.push_back(uint8_t(v >> 8)); b.push_back(uint8_t(v)); }
void u32(Bytes& b, uint32_t v) { u16(b, v >> 16); u16(b, v & 0xFFFF); }
void tag(Bytes& b, const char* t) { b.insert(b.end(), t, t + 4); }
void pad4(Bytes& b) { while (b.size() % 4) b.push_back(0); }

struct Table { const char* tag; Bytes data; };

std::vector<Table> glyph_tables() {
    Bytes head(54, 0);
    head[18] = 1000 >> 8; head[19] = 1000 & 0xFF;      // unitsPerEm
    // indexToLocFormat (offset 50) = 0 (short)

    Bytes hhea(36, 0);
    hhea[4] = 800 >> 8; hhea[5] = 800 & 0xFF;          // ascender
    hhea[6] = 0xFF; hhea[7] = 0x38;                    // descender -200
    hhea[35] = 2;                                      // numberOfHMetrics

    Bytes hmtx; u16(hmtx, 500); u16(hmtx, 0); u16(hmtx, 600); u16(hmtx, 0);
    Bytes maxp; u32(maxp, 0x00005000); u16(maxp, 2);

    Bytes cmap;  // (3,1) format 4: 'A' -> glyph 1
    u16(cmap, 0); u16(cmap, 1); u16(cmap, 3); u16(cmap, 1); u32(cmap, 12);
    u16(cmap, 4); u16(cmap, 32); u16(cmap, 0);
    u16(cmap, 4); u16(cmap, 4); u16(cmap, 1); u16(cmap, 0);
    u16(cmap, 'A'); u16(cmap, 0xFFFF); u16(cmap, 0);
    u16(cmap, 'A'); u16(cmap, 0xFFFF);
    u16(cmap, uint16_t(1 - 'A')); u16(cmap, 1);
    u16(cmap, 0); u16(cmap, 0);

    Bytes glyf;  // glyph 1: triangle (0,0) (500,0) (250,700), all on-curve
    u16(glyf, 1); u16(glyf, 0); u16(glyf, 0); u16(glyf, 500); u16(glyf, 700);
    u16(glyf, 2); u16(glyf, 0);
    glyf.insert(glyf.end(), {1, 1, 1});
    u16(glyf, 0); u16(glyf, 500); u16(glyf, uint16_t(-250));
    u16(glyf, 0); u16(glyf, 0); u16(glyf, 700);
    if (glyf.size() % 2) glyf.push_back(0);

    Bytes loca; u16(loca, 0); u16(loca, 0); u16(loca, uint32_t(glyf.size() / 2));

    return {{"cmap", cmap}, {"glyf", glyf}, {"head", head}, {"hhea", hhea},
            {"hmtx", hmtx}, {"loca", loca}, {"maxp", maxp}};
}

/// Appends an sfnt face at the end of `file`; table offsets are file-absolute.
void append_face(Bytes& file, uint32_t version, const std::vector<Table>& tables) {
    u32(file, version); u16(file, uint32_t(tables.size()));
    u16(file, 0); u16(file, 0); u16(file, 0);
    std::vector<size_t> record_at;
    for (const auto& t : tables) {
        record_at.push_back(file.size());
        tag(file, t.tag); u32(file, 0); u32(file, 0); u32(file, 0);
    }
    for (size_t i = 0; i < tables.size(); ++i) {
        pad4(file);
        const uint32_t offset = uint32_t(file.size()), length = uint32_t(tables[i].data.size());
        file.insert(file.end(), tables[i].data.begin(), tables[i].data.end());
        for (int k = 0; k < 4; ++k) {
            file[record_at[i] + 8 + k]  = uint8_t(offset >> (24 - 8 * k));
            file[record_at[i] + 12 + k] = uint8_t(length >> (24 - 8 * k));
        }
    }
}

Bytes make_ttf() { Bytes f; append_face(f, 0x00010000, glyph_tables()); return f; }

Bytes ttc_header(uint32_t num_fonts, uint32_t first_offset) {
    Bytes f; tag(f, "ttcf"); u32(f, 0x00010000); u32(f, num_fonts); u32(f, first_offset);
    return f;
}

Bytes make_ttc(uint32_t version = 0x00010000) {
    Bytes f = ttc_header(1, 16);
    append_face(f, version, glyph_tables());
    return f;
}

std::string decode_error(const Bytes& file) {
    FontTableEntry entry;
    entry.raw_data = file;
    entry.metrics.units_per_em = 1000;
    try {
        detail::decode_truetype_outline(entry, 1, 'A');
    } catch (const std::invalid_argument& e) {
        return e.what();
    }
    return {};
}

void check_triangle(const Bytes& file, const char* label) {
    FontLoader loader;
    const auto font = loader.load_from_memory(file.data(), file.size(), label);
    PT_ASSERT(font != INVALID_FONT, label);
    if (font == INVALID_FONT) return;
    PT_ASSERT_OP(loader.codepoint_to_glyph_index(font, 'A'), ==, 1, "cmap from the chosen face");
    PT_ASSERT_OP(int(loader.get_entry(font)->metrics.units_per_em), ==, 1000, "head from the chosen face");
    GlyphMetrics metrics{};
    PT_ASSERT(loader.get_glyph_metrics(font, 'A', 1000.0f, metrics), "metrics of 'A'");
    PT_ASSERT_OP(int(metrics.advance_x), ==, 600, "advance width from the chosen face");

    TextSvgRenderer svg(loader);
    const auto outline = svg.extract_glyph_outline(font, 'A');
    PT_ASSERT_OP(outline.path.size(), ==, size_t(4), "MOVE + 2 LINE + CLOSE");
    if (outline.path.size() == 4) {
        PT_ASSERT(outline.path.front().command == SvgPathCommand::MOVE_TO, "starts with MOVE_TO");
        PT_ASSERT(outline.path.back().command == SvgPathCommand::CLOSE, "ends with CLOSE");
        PT_ASSERT_OP(int(outline.path[1].x), ==, 500, "second point x");
        PT_ASSERT_OP(int(outline.path[2].y), ==, 700, "apex y");
    }
}

void test_ttf_unchanged() { check_triangle(make_ttf(), "ttf"); }
void test_ttc_first_face() {
    const auto file = make_ttc();
    const auto dir = detail::read_sfnt_directory(file);
    PT_ASSERT(dir.ok(), "ttc directory resolves");
    PT_ASSERT_OP(dir.face_offset, ==, 16u, "first face offset");
    check_triangle(file, "ttc");
}

void test_ttc_rejections() {
    using E = detail::SfntDirectoryError;
    const auto empty = ttc_header(0, 16);
    PT_ASSERT(detail::read_sfnt_directory(empty).error == E::EmptyCollection, "zero fonts");
    PT_ASSERT(decode_error(empty) == "TrueType collection has no fonts", "zero fonts: vector text");

    auto outside = make_ttc();
    outside[14] = 0xFF;  // first face offset 0x0000FFF0: past the end of the file
    outside[15] = 0xF0;
    PT_ASSERT(detail::read_sfnt_directory(outside).error == E::FaceOutOfRange, "offset outside the file");
    PT_ASSERT(!decode_error(outside).empty(), "offset outside: vector text rejects");

    auto huge = ttc_header(0xFFFFFFFFu, 16);  // offset array would overflow 32 bits
    PT_ASSERT(detail::read_sfnt_directory(huge).error == E::Truncated, "numFonts overflow");

    auto nested = ttc_header(1, 16);
    const auto inner = ttc_header(1, 16);
    nested.insert(nested.end(), inner.begin(), inner.end());
    PT_ASSERT(detail::read_sfnt_directory(nested).error == E::NestedCollection, "nested ttcf");
    PT_ASSERT(decode_error(nested) == "Nested TrueType collection", "nested: vector text");
    auto self = ttc_header(1, 0);  // face offset points back at the header itself
    PT_ASSERT(detail::read_sfnt_directory(self).error == E::NestedCollection, "self-referencing ttcf");

    auto records = make_ttc();
    records[16 + 4] = 0xFF;  // numTables = 0xFF07: records run past the end
    PT_ASSERT(detail::read_sfnt_directory(records).error == E::Truncated, "table records overflow");

    FontLoader loader;
    PT_ASSERT(loader.load_from_memory(empty.data(), empty.size(), "e") == INVALID_FONT, "loader: zero fonts");
    PT_ASSERT(loader.load_from_memory(outside.data(), outside.size(), "o") == INVALID_FONT, "loader: outside");
    PT_ASSERT(loader.load_from_memory(nested.data(), nested.size(), "n") == INVALID_FONT, "loader: nested");
}

void test_cff_face_rejected() {
    const auto file = make_ttc(0x4F54544Fu);  // 'OTTO'
    PT_ASSERT(detail::read_sfnt_directory(file).ok(), "CFF face directory itself is readable");
    PT_ASSERT(decode_error(file) == "Vector text requires TrueType glyf/loca outlines", "CFF face rejected");
}

}  // namespace

int main() {
    test_ttf_unchanged();
    test_ttc_first_face();
    test_ttc_rejections();
    test_cff_face_rejected();
    return report("unit_sfnt_collection_test");
}
