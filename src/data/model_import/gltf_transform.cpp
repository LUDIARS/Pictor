#include "gltf_transform.h"

namespace pictor::model_import {
namespace {

template<size_t N>
void read_vector(const JsonObject& node, std::string_view key, std::array<double, N>& out) {
    if (!node.has(key)) return;
    const auto& values = array(node, key);
    if (values.size() != N) invalid("invalid glTF node transform dimension");
    for (size_t i = 0; i < N; ++i) out[i] = finite_float(number(values[i]));
}

} // namespace

Transform Transform::identity() {
    Transform out;
    for (size_t i = 0; i < 4; ++i) out.columns[i][i] = 1;
    return out;
}

Transform Transform::operator*(const Transform& right) const {
    Transform out;
    for (size_t c = 0; c < 4; ++c) {
        for (size_t r = 0; r < 4; ++r) {
            for (size_t k = 0; k < 4; ++k) out.columns[c][r] += columns[k][r] * right.columns[c][k];
            finite_float(out.columns[c][r]);
        }
    }
    return out;
}

float3 Transform::position(const float3& p) const {
    std::array<float, 3> out{};
    for (size_t r = 0; r < 3; ++r)
        out[r] = finite_float(columns[0][r] * p.x + columns[1][r] * p.y +
                              columns[2][r] * p.z + columns[3][r]);
    return {out[0], out[1], out[2]};
}

NormalTransform::NormalTransform(const Transform& transform) {
    const auto& m = transform.columns;
    for (size_t c = 0; c < 3; ++c) {
        const size_t a = (c + 1) % 3;
        const size_t b = (c + 2) % 3;
        columns[c][0] = m[a][1] * m[b][2] - m[a][2] * m[b][1];
        columns[c][1] = m[a][2] * m[b][0] - m[a][0] * m[b][2];
        columns[c][2] = m[a][0] * m[b][1] - m[a][1] * m[b][0];
    }
    const double determinant = m[0][0] * columns[0][0] + m[0][1] * columns[0][1] +
                               m[0][2] * columns[0][2];
    mirrored = determinant < 0;
}

float3 NormalTransform::apply(const float3& normal) const {
    std::array<double, 3> out{};
    for (size_t r = 0; r < 3; ++r)
        out[r] = columns[0][r] * normal.x + columns[1][r] * normal.y + columns[2][r] * normal.z;
    const double length = std::hypot(out[0], out[1], out[2]);
    if (length == 0) return {};
    // Normalization cancels the absolute determinant in the inverse transpose.
    const double divisor = mirrored ? -length : length;
    return {static_cast<float>(out[0] / divisor), static_cast<float>(out[1] / divisor),
            static_cast<float>(out[2] / divisor)};
}

Transform node_transform(const JsonObject& node) {
    if (node.has("matrix")) {
        if (node.has("translation") || node.has("rotation") || node.has("scale"))
            invalid("glTF node contains both matrix and TRS");
        std::array<double, 16> values{};
        read_vector(node, "matrix", values);
        if (values[3] != 0 || values[7] != 0 || values[11] != 0 || values[15] != 1)
            invalid("invalid glTF affine node matrix");
        Transform out;
        for (size_t i = 0; i < values.size(); ++i) out.columns[i / 4][i % 4] = values[i];
        return out;
    }

    std::array<double, 3> translation{};
    std::array<double, 3> scale{1, 1, 1};
    std::array<double, 4> rotation{0, 0, 0, 1};
    read_vector(node, "translation", translation);
    read_vector(node, "scale", scale);
    read_vector(node, "rotation", rotation);
    const double length = std::hypot(std::hypot(rotation[0], rotation[1]),
                                     std::hypot(rotation[2], rotation[3]));
    if (length == 0) invalid("zero glTF node rotation quaternion");
    const double x = rotation[0] / length, y = rotation[1] / length;
    const double z = rotation[2] / length, w = rotation[3] / length;
    return {{
        {(1 - 2 * (y*y + z*z)) * scale[0], (2 * (x*y + z*w)) * scale[0], (2 * (x*z - y*w)) * scale[0], 0},
        {(2 * (x*y - z*w)) * scale[1], (1 - 2 * (x*x + z*z)) * scale[1], (2 * (y*z + x*w)) * scale[1], 0},
        {(2 * (x*z + y*w)) * scale[2], (2 * (y*z - x*w)) * scale[2], (1 - 2 * (x*x + y*y)) * scale[2], 0},
        {translation[0], translation[1], translation[2], 1}
    }};
}

} // namespace pictor::model_import
