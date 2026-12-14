#pragma once

#include "model_import_internal.h"
#include "pictor/core/float_parse.h"

#include <map>

namespace pictor::model_import {

inline std::string_view trim(std::string_view text) {
    constexpr std::string_view whitespace = " \t\r";
    const auto first = text.find_first_not_of(whitespace);
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

inline std::string_view take(std::string_view& text, std::string_view separators = " \t\r") {
    const auto end = text.find_first_of(separators);
    const auto word = text.substr(0, end);
    text.remove_prefix(end == text.npos ? text.size() : end + 1);
    return word;
}

inline std::string_view token(std::string_view& text) {
    text = trim(text);
    return take(text);
}

inline std::string_view line(std::string_view& text) {
    const auto raw = take(text, "\n");
    return trim(raw.substr(0, raw.find('#')));
}

inline float obj_number(std::string_view word) {
    if (word.starts_with('+')) word.remove_prefix(1);
    if (word.empty()) invalid("missing OBJ/MTL number");
    double value = 0;
    const auto end = word.data() + word.size();
    const auto parsed = float_parse::parse_double(word.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end) invalid("invalid OBJ/MTL number");
    return finite_float(value);
}

class ObjMaterials {
public:
    explicit ObjMaterials(ModelImportResult& result) : result_(result) {}
    size_t slot(std::string_view name);
    void read(Source& source, const std::string& reference);

private:
    size_t texture(std::string_view path, std::string_view owner);
    ModelImportResult& result_;
    std::map<std::string, size_t, std::less<>> slots_;
    std::map<std::string, size_t, std::less<>> textures_;
};

} // namespace pictor::model_import
