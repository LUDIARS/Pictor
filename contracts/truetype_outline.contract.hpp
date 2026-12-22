#pragma once

#include "../src/data/model_import/model_import_contract.h"
#include "pictor/text/text_types.h"

#include <algorithm>
#include <cstdint>

namespace pictor::detail {
// C-4: a decoded outline carries the font's em size and closed contours that
// each start with MOVE_TO; failures throw instead of returning a fake glyph.
inline const auto truetype_outline_contract = augur::post_only(
    [](const GlyphOutline& outline, const FontTableEntry& font, const uint16_t&, const uint32_t& codepoint) {
        if (outline.codepoint != codepoint || outline.em_size != float(font.metrics.units_per_em))
            return false;
        if (outline.path.empty()) return true;
        if (outline.path.front().command != SvgPathCommand::MOVE_TO) return false;
        if (outline.path.back().command != SvgPathCommand::CLOSE) return false;
        for (size_t i = 1; i < outline.path.size(); ++i)
            if (outline.path[i].command == SvgPathCommand::MOVE_TO &&
                outline.path[i - 1].command != SvgPathCommand::CLOSE)
                return false;
        return true;
    });
}
