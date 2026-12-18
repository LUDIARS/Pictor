// WorldPartition radius queries and WorldPartitionStream cell streaming.

#include "pictor/culling/world_partition_stream.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
using Indices = std::vector<uint32_t>;

void check(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

pictor::AABB box(float x0, float y0, float z0, float x1, float y1, float z1) {
    return {{x0, y0, z0}, {x1, y1, z1}};
}

/// Six identical planes: the frustum keeps exactly the AABBs reaching x >= 0.
pictor::Frustum positive_x_frustum() {
    pictor::Frustum frustum{};
    for (auto& plane : frustum.planes) {
        plane.normal = {1.0f, 0.0f, 0.0f};
        plane.distance = 0.0f;
    }
    return frustum;
}

class TempDir {
public:
    TempDir() : root_(fs::current_path() / ("world-partition-stream-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        fs::create_directories(root_ / "cells");
        fs::create_directories(root_ / "shared");
    }
    ~TempDir() {
        std::error_code error;
        fs::remove_all(root_, error);
    }
    void write(const fs::path& name, std::string_view text) const {
        std::ofstream file(root_ / name, std::ios::binary);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        check(static_cast<bool>(file), "write fixture");
    }
    const fs::path& root() const { return root_; }

private:
    fs::path root_;
};

// --- GLB fixture (single triangle, embedded buffer) ---

void u32(Bytes& bytes, uint32_t value) {
    for (unsigned i = 0; i < 32; i += 8) bytes.push_back(static_cast<uint8_t>(value >> i));
}

std::string triangle_glb() {
    Bytes buffer;
    for (const auto& p : std::array<std::array<float, 3>, 3>{{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}})
        for (float v : p) u32(buffer, std::bit_cast<uint32_t>(v));
    buffer.insert(buffer.end(), {0, 0, 1, 0, 2, 0, 0, 0});
    std::string json = R"({"asset":{"version":"2.0"},"buffers":[{"byteLength":44}],)"
        R"("bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],)"
        R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},)"
        R"({"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],)"
        R"("images":[{"uri":"../shared/atlas.png","mimeType":"image/png"}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],"nodes":[{"mesh":0}]})";
    while (json.size() % 4) json.push_back(' ');
    Bytes bytes;
    u32(bytes, 0x46546c67);
    u32(bytes, 2);
    u32(bytes, static_cast<uint32_t>(28 + json.size() + buffer.size()));
    u32(bytes, static_cast<uint32_t>(json.size()));
    u32(bytes, 0x4e4f534a);
    bytes.insert(bytes.end(), json.begin(), json.end());
    u32(bytes, static_cast<uint32_t>(buffer.size()));
    u32(bytes, 0x004e4942);
    bytes.insert(bytes.end(), buffer.begin(), buffer.end());
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

// --- Manifest fixture: a row of 32m cells along +x and -x ---

std::string cell_json(int ix, bool resident = false, std::string file = {}) {
    if (file.empty()) file = "c_" + std::to_string(ix) + ".glb";
    const float x0 = 32.0f * static_cast<float>(ix);
    return "{\"id\":\"c" + std::to_string(ix) + "\",\"coord\":[" + std::to_string(ix) + ",0,0],"
           "\"file\":\"" + file + "\",\"bounds\":{\"min\":[" + std::to_string(x0) + ",0,0],"
           "\"max\":[" + std::to_string(x0 + 32.0f) + ",10,32]},\"triangle_count\":1"
           + std::string(resident ? ",\"always_resident\":true" : "") + "}";
}

std::string manifest_json(const std::vector<std::string>& cells, std::string_view extra = {}) {
    std::string text = "{\"version\":1,\"cell_size\":32,\"origin\":[-1024,0,0]" + std::string(extra) +
                       ",\"cells\":[";
    for (size_t i = 0; i < cells.size(); ++i) text += (i ? "," : "") + cells[i];
    return text + "]}";
}

// --- WorldPartition radius queries ---

void test_radius_queries() {
    pictor::WorldPartition partition;
    partition.configure({{0, 0, 0}, 1000.0f, 10.0f});
    const pictor::AABB bounds[] = {box(0, 0, 0, 10, 10, 10), box(50, 0, 0, 60, 10, 10),
                                   box(-30, 0, 0, -20, 10, 10)};
    partition.rebuild(bounds, 3);
    const pictor::PartitionCell* out[8] = {};

    check(partition.query_radius({5, 5, 5}, 0.0f, out, 8) == 1 && out[0]->object_indices[0] == 0,
          "radius 0 inside a cell");
    check(partition.query_radius({15, 5, 5}, 5.0f, out, 8) == 1, "boundary distance is inclusive");
    check(partition.query_radius({15, 5, 5}, 4.9f, out, 8) == 0, "outside radius");
    check(partition.query_radius({20, 5, 5}, 40.0f, out, 8) == 3, "all cells in a large radius");
    check(partition.query_radius({20, 5, 5}, 40.0f, out, 2) == 2, "max_cells caps output");
    check(partition.query_radius({20, 5, 5}, -1.0f, out, 8) == 0, "negative radius");
    check(partition.query_radius({20, 5, 5}, std::numeric_limits<float>::quiet_NaN(), out, 8) == 0, "NaN radius");
    check(partition.query_radius({20, 5, 5}, std::numeric_limits<float>::infinity(), out, 8) == 0, "inf radius");
    check(partition.query_radius({std::numeric_limits<float>::quiet_NaN(), 0, 0}, 10.0f, out, 8) == 0,
          "NaN center");
    check(partition.query_radius({0, 0, 0}, 10.0f, nullptr, 8) == 0, "null output");

    const auto frustum = positive_x_frustum();
    const auto count = partition.query_frustum_radius(frustum, {20, 5, 5}, 40.0f, out, 8);
    check(count == 2, "frustum + radius drops the -x cell");
    for (uint32_t i = 0; i < count; ++i) check(out[i]->bounds.max.x >= 0, "frustum filter");
    check(partition.query_frustum_radius(frustum, {20, 5, 5}, -2.0f, out, 8) == 0, "frustum negative radius");
    check(pictor::point_aabb_distance_sq({13, 14, 5}, bounds[0]) == 25.0f, "point-AABB distance");
}

// --- WorldPartitionStream ---

std::string load_error(const TempDir& dir, const std::string& json) {
    dir.write("manifest.json", json);
    pictor::WorldPartitionStream stream;
    std::string error;
    check(!stream.load_manifest(dir.root() / "manifest.json", &error), "manifest should be rejected: " + json);
    check(!error.empty(), "rejection reason reported");
    return error;
}

void expect_rejected(const TempDir& dir, const std::string& json, std::string_view reason) {
    const auto error = load_error(dir, json);
    check(error.find(reason) != std::string::npos, "expected '" + std::string(reason) + "', got: " + error);
}

void expect_accepted(const TempDir& dir, const std::string& json) {
    dir.write("manifest.json", json);
    pictor::WorldPartitionStream stream;
    std::string error;
    check(stream.load_manifest(dir.root() / "manifest.json", &error), "manifest should load: " + error);
}

/// One cell whose bounds are the single point (x, 0, 0).
std::string point_manifest(std::string_view cell_size, std::string_view x, std::string_view extra = {}) {
    return "{\"version\":1,\"cell_size\":" + std::string(cell_size) + std::string(extra) +
           ",\"cells\":[{\"id\":\"c\",\"file\":\"c.glb\",\"bounds\":{\"min\":[" + std::string(x) +
           ",0,0],\"max\":[" + std::string(x) + ",0,0]}}]}";
}

// Manifest values WorldPartition turns into int32 cell indices and a uint32
// grid size (world_partition_manifest.cpp: kMinCellSize 1e-3, kMaxCoordinate
// 1e12, kMaxCellIndex 2^20 - 2, kMaxGridDivisions 2^21).
void test_manifest_grid_limits(const TempDir& dir) {
    expect_accepted(dir, point_manifest("0.001", "0"));
    expect_rejected(dir, point_manifest("0.000999", "0"), "cell_size out of range");
    expect_rejected(dir, point_manifest("1e-300", "0"), "cell_size out of range");
    expect_accepted(dir, point_manifest("1e12", "0"));
    expect_rejected(dir, point_manifest("1.000001e12", "0"), "cell_size out of range");

    expect_accepted(dir, point_manifest("1e6", "1e12"));
    expect_accepted(dir, point_manifest("1e6", "-1e12"));
    expect_rejected(dir, point_manifest("1e6", "1.000001e12"), "coordinate out of range");
    expect_rejected(dir, point_manifest("1e6", "0", R"(,"origin":[0,-1.000001e12,0])"),
                    "coordinate out of range");

    expect_accepted(dir, point_manifest("1", "1048574"));
    expect_accepted(dir, point_manifest("1", "-1048574"));
    expect_rejected(dir, point_manifest("1", "1048575"), "outside the partition grid");
    expect_rejected(dir, point_manifest("1", "-1048575"), "outside the partition grid");
    // Values that used to overflow the float-to-int32 conversion.
    expect_rejected(dir, point_manifest("0.001", "1e12"), "outside the partition grid");
    expect_rejected(dir, point_manifest("1", "0", R"(,"origin":[-1e12,0,0])"), "outside the partition grid");

    const std::string bounds_at = R"(,"bounds":{"min":[0,0,0],"max":[)";
    expect_accepted(dir, point_manifest("1", "0", bounds_at + "2097152,0,0]}"));
    expect_rejected(dir, point_manifest("1", "0", bounds_at + "2097153,0,0]}"), "bounds exceed the partition grid");
}

void test_manifest_validation(const TempDir& dir) {
    expect_rejected(dir, "{", "invalid JSON");
    expect_rejected(dir, "[]", "must be an object");
    expect_rejected(dir, R"({"version":2,"cell_size":32,"cells":[)" + cell_json(0) + "]}", "unsupported version");
    expect_rejected(dir, R"({"version":1,"cell_size":0,"cells":[)" + cell_json(0) + "]}", "cell_size");
    expect_rejected(dir, R"({"version":1,"cell_size":-4,"cells":[)" + cell_json(0) + "]}", "cell_size");
    expect_rejected(dir, R"({"version":1,"cell_size":32,"cells":[]})", "non-empty");
    expect_rejected(dir, R"({"version":1,"cell_size":32})", "missing field: cells");
    for (const auto* file : {"../c.glb", "sub/c.glb", "c.gltf", "..", "C:c.glb", ".glb"})
        expect_rejected(dir, manifest_json({cell_json(0, false, file)}), "unsafe cell file");
    expect_rejected(dir, manifest_json({R"({"id":"c","file":"c.glb","bounds":{"min":[1,0,0],"max":[0,1,1]}})"}),
                    "min > max");
    expect_rejected(dir, manifest_json({R"({"id":"c","file":"c.glb","bounds":{"min":[0,0],"max":[1,1,1]}})"}),
                    "[x,y,z]");
    expect_rejected(dir, manifest_json({R"({"id":"c","file":"c.glb","bounds":{"min":[0,0,0],"max":[1e39,1,1]}})"}),
                    "finite");
    expect_rejected(dir, manifest_json({R"({"id":"","file":"c.glb","bounds":{"min":[0,0,0],"max":[1,1,1]}})"}),
                    "cell id");
    expect_rejected(dir, manifest_json({R"({"id":"c","file":"c.glb","bounds":{"min":[0,0,0],"max":[1,1,1]},"triangle_count":-1})"}),
                    "triangle_count");
    expect_rejected(dir, manifest_json({R"({"id":"c","file":"c.glb","bounds":{"min":[0,0,0],"max":[1,1,1]},"always_resident":1})"}),
                    "always_resident");
    expect_rejected(dir, manifest_json({cell_json(0)}, R"(,"bounds":{"min":[5,0,0],"max":[0,1,1]})"), "min > max");

    std::string many = "{\"version\":1,\"cell_size\":32,\"cells\":[";
    for (uint32_t i = 0; i < pictor::WorldPartitionStream::kMaxCells; ++i)
        many += std::string(i ? "," : "") + R"({"id":"c","file":"c.glb","bounds":{"min":[0,0,0],"max":[1,1,1]}})";
    expect_accepted(dir, many + "]}");
    many += R"(,{"id":"c","file":"c.glb","bounds":{"min":[0,0,0],"max":[1,1,1]}})";
    expect_rejected(dir, many + "]}", "too many cells");

    // Rejection keeps the previously loaded manifest.
    dir.write("manifest.json", manifest_json({cell_json(0), cell_json(1)}));
    pictor::WorldPartitionStream stream;
    std::string error;
    check(stream.load_manifest(dir.root() / "manifest.json", &error), error);
    dir.write("bad.json", "{");
    check(!stream.load_manifest(dir.root() / "bad.json", &error), "bad manifest rejected");
    check(stream.manifest().cells.size() == 2 && stream.pack_root() == dir.root(), "previous state kept");
    check(!stream.load_manifest(dir.root() / "missing.json", &error), "missing manifest rejected");
}

void test_manifest_fields(const TempDir& dir) {
    dir.write("manifest.json", manifest_json({cell_json(-1), cell_json(0, true), cell_json(2)}));
    pictor::WorldPartitionStream stream;
    std::string error;
    check(stream.load_manifest(dir.root() / "manifest.json", &error), error);
    const auto& m = stream.manifest();
    check(m.version == 1 && m.cell_size == 32 && m.origin.x == -1024 && m.cells.size() == 3, "manifest header");
    check(m.cells[0].id == "c-1" && m.cells[0].coord == std::array<int32_t, 3>{-1, 0, 0} &&
          m.cells[0].file == "c_-1.glb" && m.cells[0].bounds.min.x == -32 && m.cells[0].triangle_count == 1 &&
          !m.cells[0].always_resident && m.cells[1].always_resident, "cell fields");
    check(m.bounds.min.x == -32 && m.bounds.max.x == 96, "manifest bounds default to the cell union");
    uint32_t registered = 0;
    for (const auto& [key, cell] : stream.partition().cells()) registered += static_cast<uint32_t>(cell.object_indices.size());
    check(registered == 3 && stream.loaded_count() == 0, "every cell registered, none loaded");
}

pictor::WorldPartitionStream row_stream(const TempDir& dir, int count, int resident = -1000) {
    std::vector<std::string> cells;
    for (int i = 0; i < count; ++i) cells.push_back(cell_json(i, i == resident));
    dir.write("manifest.json", manifest_json(cells));
    pictor::WorldPartitionStream stream;
    std::string error;
    check(stream.load_manifest(dir.root() / "manifest.json", &error), error);
    return stream;
}

void apply(pictor::WorldPartitionStream& stream, const pictor::WorldPartitionUpdate& update) {
    for (auto index : update.cells_to_unload) stream.mark_cell_unloaded(index);
    for (auto index : update.cells_to_load) stream.mark_cell_loaded(index);
}

void test_nearest_first_loading(const TempDir& dir) {
    // Cells cover x = [0, 320). Focus at x = 100 lies in cell 3.
    auto stream = row_stream(dir, 10);
    stream.configure({65.0f, 100.0f, 0, 0});
    auto update = stream.update({100, 5, 16});
    // Distances: c3=0, c2=4, c4=28, c1=36, c5=60; c0=68 is outside 65.
    check(update.cells_to_load == Indices{3, 2, 4, 1, 5}, "nearest first, index breaks ties");
    check(update.cells_to_unload.empty() && update.visible_cells.empty(), "nothing loaded yet");

    stream.configure({65.0f, 100.0f, 0, 2});
    check(stream.update({100, 5, 16}).cells_to_load == Indices{3, 2}, "max_loads_per_update");
    stream.configure({65.0f, 100.0f, 3, 0});
    update = stream.update({100, 5, 16});
    check(update.cells_to_load == Indices{3, 2, 4}, "max_loaded_cells");
    apply(stream, update);
    check(stream.loaded_count() == 3 && stream.is_cell_loaded(4) && !stream.is_cell_loaded(1), "marked loaded");
    check(stream.update({100, 5, 16}).cells_to_load.empty(), "no room left under max_loaded_cells");

    stream.mark_cell_loaded(3);
    stream.mark_cell_loaded(999);
    stream.mark_cell_unloaded(999);
    check(stream.loaded_count() == 3 && !stream.is_cell_loaded(999), "idempotent and bounds-checked marks");
    check(stream.update({std::numeric_limits<float>::quiet_NaN(), 0, 0}).visible_cells.empty(),
          "non-finite focus plans nothing");
}

void test_hysteresis_unload(const TempDir& dir) {
    auto stream = row_stream(dir, 10);
    stream.configure({40.0f, 80.0f, 0, 0});
    apply(stream, stream.update({16, 5, 16}));          // c0 (0) and c1 (16) load
    check(stream.loaded_count() == 2 && stream.is_cell_loaded(0) && stream.is_cell_loaded(1), "initial load");

    // Focus moves to x = 110: c0 is 78 away (inside unload 80), c1 is 46.
    auto update = stream.update({110, 5, 16});
    check(update.cells_to_unload.empty() && update.visible_cells == Indices{0, 1}, "kept inside unload radius");
    check(update.cells_to_load == Indices{3, 2, 4}, "new cells within load radius");
    apply(stream, update);

    // Focus x = 200: c0 is 168, c1 136, c2 104 (> 80) -> unload; c3 is 72 -> kept.
    update = stream.update({200, 5, 16});
    check(update.cells_to_unload == Indices{0, 1, 2}, "unload beyond unload radius");
    check(update.visible_cells == Indices{3, 4}, "kept cells remain visible");

    stream.configure({50.0f, 10.0f, 0, 0});
    check(stream.config().unload_radius == 50.0f, "unload radius raised to load radius");
    stream.configure({std::numeric_limits<float>::quiet_NaN(), -1.0f, 0, 0});
    check(stream.config().load_radius == 0.0f && stream.config().unload_radius == 0.0f, "invalid radii sanitized");
}

void test_always_resident(const TempDir& dir) {
    auto stream = row_stream(dir, 10, 9);                // c9 at x = [288, 320)
    stream.configure({40.0f, 60.0f, 4, 0});
    auto update = stream.update({16, 5, 16});
    check(update.cells_to_load == Indices{9, 0, 1}, "always_resident first regardless of distance");
    stream.configure({40.0f, 60.0f, 0, 2});
    check(stream.update({16, 5, 16}).cells_to_load == Indices{9, 0}, "always_resident counts toward the budget");
    stream.configure({40.0f, 60.0f, 4, 0});
    apply(stream, update);
    update = stream.update({16, 5, 16});
    check(update.cells_to_unload.empty() && update.visible_cells == Indices{0, 1, 9}, "resident cell visible");
    update = stream.update({-500, 5, 16});
    check(update.cells_to_unload == Indices{0, 1} && update.visible_cells == Indices{9}, "resident cell never unloads");
}

void test_frustum_visibility(const TempDir& dir) {
    std::vector<std::string> cells;
    for (int i = -3; i < 3; ++i) cells.push_back(cell_json(i));     // x = [-96, 96)
    dir.write("manifest.json", manifest_json(cells));
    pictor::WorldPartitionStream stream;
    std::string error;
    check(stream.load_manifest(dir.root() / "manifest.json", &error), error);
    stream.configure({100.0f, 120.0f, 0, 0});
    apply(stream, stream.update({0, 5, 16}));
    check(stream.loaded_count() == 6, "all cells loaded");
    check(stream.update({0, 5, 16}).visible_cells.size() == 6, "no frustum: every kept cell visible");
    const auto frustum = positive_x_frustum();
    const auto update = stream.update({0, 5, 16}, &frustum);
    // Cells 2..5 cover x >= -32; cell 2 ([-32, 0)) touches x = 0.
    check(update.visible_cells == Indices{2, 3, 4, 5}, "frustum narrows visible cells");
}

void test_load_cell(const TempDir& dir) {
    dir.write("cells/c_0.glb", triangle_glb());
    dir.write("shared/atlas.png", "PNG");
    dir.write("manifest.json", manifest_json({cell_json(0), cell_json(1)}));
    pictor::WorldPartitionStream stream;
    std::string error;
    check(stream.load_manifest(dir.root() / "manifest.json", &error), error);
    const auto cell = stream.load_cell(0);
    check(cell.success, cell.error_message);
    check(cell.parts.size() == 1 && cell.parts[0].indices.size() == 3 &&
          cell.textures.at(0).reference == "../shared/atlas.png" && cell.textures[0].encoded_bytes.size() == 3,
          "load_cell imports the GLB and its shared image");
    check(!stream.load_cell(1).success, "missing cell file fails");
    check(!stream.load_cell(2).success, "out-of-range cell fails");
}

} // namespace

int main() {
    try {
        test_radius_queries();
        const TempDir dir;
        test_manifest_validation(dir);
        test_manifest_grid_limits(dir);
        test_manifest_fields(dir);
        test_nearest_first_loading(dir);
        test_hysteresis_unload(dir);
        test_always_resident(dir);
        test_frustum_visibility(dir);
        test_load_cell(dir);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
