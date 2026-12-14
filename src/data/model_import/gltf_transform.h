#pragma once

#include "gltf_data.h"

namespace pictor::model_import {

struct Transform {
    // glTF stores matrices column-first, including the translation in column 3.
    double columns[4][4]{};
    static Transform identity();
    Transform operator*(const Transform& right) const;
    float3 position(const float3& p) const;
};

struct NormalTransform {
    explicit NormalTransform(const Transform& transform);
    float3 apply(const float3& normal) const;
    double columns[3][3]{};
    bool mirrored = false;
};

Transform node_transform(const JsonObject& node);

} // namespace pictor::model_import
