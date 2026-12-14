#include "obj_text.h"

#include <set>
#include "model_import_contract.h" /* augur-inject:import:784c00f8 */
#include "../../../contracts/obj_import.contract.hpp" /* augur-inject:contract-predicate:af0c2bb2 */

namespace pictor::model_import {
namespace {

constexpr auto missing_attribute = std::numeric_limits<uint32_t>::max();

uint32_t obj_index(std::string_view token, size_t count) {
    if (token.starts_with('+')) token.remove_prefix(1);
    if (token.empty()) invalid("missing OBJ face index");
    int64_t offset = 0;
    const auto end = token.data() + token.size();
    const auto parsed = std::from_chars(token.data(), end, offset);
    const auto available = static_cast<int64_t>(count);
    if (parsed.ec != std::errc{} || parsed.ptr != end || offset == 0 ||
        offset > available || offset < -available) invalid("OBJ face index out of range");
    return static_cast<uint32_t>(offset > 0 ? offset - 1 : available + offset);
}

class ObjGeometry {
public:
    explicit ObjGeometry(ModelImportResult& result) : result_(result) {}
    void read(std::string_view key, std::string_view args);
    void flush();
    void set_material(size_t slot);
private:
    uint32_t vertex(std::string_view word);
    void face(std::string_view args);
    ModelImportResult& result_;
    ImportedModelPart part_;
    std::vector<float3> positions_;
    std::vector<float3> normals_;
    std::vector<std::array<float, 2>> texcoords_;
    std::map<std::array<uint32_t, 3>, uint32_t> vertices_;
    std::string object_;
    std::string group_;
    size_t vertex_count_ = 0;
    size_t index_count_ = 0;
    size_t name_bytes_ = 0;
};

void ObjGeometry::flush() {
    if (part_.indices.empty()) return;
    part_.name = object_;
    if (!group_.empty()) part_.name += (part_.name.empty() ? "" : "/") + group_;
    if (part_.name.empty()) part_.name = "mesh";
    part_.name += "/" + std::to_string(result_.parts.size());
    const auto slot = part_.material_slot;
    finish_part(result_, std::move(part_), name_bytes_);
    part_ = {};
    part_.material_slot = slot;
    vertices_.clear();
}

void ObjGeometry::set_material(size_t slot) {
    if (slot == part_.material_slot) return;
    flush();
    part_.material_slot = slot;
}

uint32_t ObjGeometry::vertex(std::string_view word) {
    const auto position = take(word, "/");
    const auto texcoord = take(word, "/");
    if (word.find('/') != word.npos) invalid("invalid OBJ face vertex");
    const std::array key{
        obj_index(position, positions_.size()),
        texcoord.empty() ? missing_attribute : obj_index(texcoord, texcoords_.size()),
        word.empty() ? missing_attribute : obj_index(word, normals_.size())
    };
    if (const auto found = vertices_.find(key); found != vertices_.end()) return found->second;
    charge(vertex_count_, 1, max_vertices, "too many OBJ vertices");
    const auto index = static_cast<uint32_t>(part_.vertices.size());
    ImportedModelVertex value;
    value.position = positions_[key[0]];
    if (key[1] != missing_attribute) value.texcoord = texcoords_[key[1]];
    if (key[2] != missing_attribute) value.normal = normals_[key[2]];
    vertices_.emplace(key, index);
    part_.vertices.push_back(value);
    return index;
}

void ObjGeometry::face(std::string_view args) {
    const auto first = vertex(token(args));
    auto previous = vertex(token(args));
    auto next = token(args);
    if (next.empty()) invalid("OBJ face requires three or more vertices");
    do {
        charge(index_count_, 3, max_indices, "too many OBJ indices");
        const auto current = vertex(next);
        part_.indices.insert(part_.indices.end(), {first, previous, current});
        previous = current;
        next = token(args);
    } while (!next.empty());
}

void ObjGeometry::read(std::string_view key, std::string_view args) {
    if (key == "v" || key == "vn") {
        auto& values = key == "v" ? positions_ : normals_;
        if (values.size() >= max_vertices) invalid("too many OBJ position/normal attributes");
        values.push_back({obj_number(token(args)), obj_number(token(args)), obj_number(token(args))});
    } else if (key == "vt") {
        if (texcoords_.size() >= max_vertices) invalid("too many OBJ texture coordinates");
        const float u = obj_number(token(args));
        const auto v = token(args);
        texcoords_.push_back({u, v.empty() ? 0.0f : obj_number(v)});
    } else if (key == "f") {
        face(args);
    } else if (key == "o" || key == "g") {
        flush();
        const auto name = trim(args);
        if (name.size() > 4096) invalid("OBJ object/group name too long");
        (key == "o" ? object_ : group_) = name;
    }
}

} // namespace

ModelImportResult load_obj(Source& source, std::span<const uint8_t> bytes, ModelFormat format) { return ::augur::invoke_observed(::augur::ContractSpec{"C-1", "99ef2310", "src/data/model_import/obj_import.cpp:119"}, pictor::model_import::obj_contract, [&]() -> ModelImportResult { /* augur-inject:contract-wrap:99ef2310 */
    ModelImportResult result;
    result.format = format;
    ObjMaterials materials(result);
    ObjGeometry geometry(result);
    materials.slot("default");
    std::set<std::string> libraries;
    auto text = text_view(bytes);
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    while (!text.empty()) {
        auto args = line(text);
        const auto key = token(args);
        if (key == "mtllib") {
            if (trim(args).empty()) invalid("missing OBJ material library");
            for (auto name = token(args); !name.empty(); name = token(args)) {
                if (libraries.size() >= max_parts) invalid("too many OBJ material libraries");
                const auto reference = relative_reference(name);
                if (libraries.insert(reference).second) materials.read(source, reference);
            }
        } else if (key == "usemtl") {
            if (trim(args).empty()) invalid("missing OBJ material name");
            geometry.set_material(materials.slot(trim(args)));
        } else {
            geometry.read(key, args);
        }
    }
    geometry.flush();
    if (result.parts.empty()) invalid("OBJ has no triangles");
    result.success = true;
    return result;
}, source, bytes, format); /* augur-inject:contract-end:99ef2310 */ }

} // namespace pictor::model_import
