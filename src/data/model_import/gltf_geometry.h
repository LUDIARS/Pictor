#pragma once

#include "gltf_transform.h"

namespace pictor::model_import {

class GltfGeometry {
public:
    GltfGeometry(const GltfData& data, ModelImportResult& result) : data_(data), result_(result) {}
    void mesh(size_t index, const Transform& world);

private:
    void primitive(const JsonObject& item, std::string_view name,
                   const Transform& world, const NormalTransform& normals);
    const GltfData& data_;
    ModelImportResult& result_;
    size_t vertex_count_ = 0;
    size_t index_count_ = 0;
    size_t name_bytes_ = 0;
};

} // namespace pictor::model_import
