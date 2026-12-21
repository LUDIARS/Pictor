// Portable binary file open for the fbx_viewer demo. The MSVC CRT deprecates
// std::fopen in favour of fopen_s, so it takes the checked API there, as
// src/tap/frame_tap_sink.cpp does.
#pragma once

#include <cstdio>

namespace pictor_fbx_viewer {

/// Opens `path` with a stdio `mode` ("rb", "wb", ...); nullptr on failure.
inline std::FILE* open_file(const char* path, const char* mode) {
#ifdef _MSC_VER
    std::FILE* file = nullptr;
    if (fopen_s(&file, path, mode) != 0) return nullptr;
    return file;
#else
    return std::fopen(path, mode);
#endif
}

} // namespace pictor_fbx_viewer
