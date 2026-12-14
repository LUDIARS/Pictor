#pragma once

#include "../src/data/model_import/model_import_contract.h"
#include "pictor/data/model_importer.h"

#include <algorithm>

namespace pictor::model_import {
inline const auto gltf_contract = augur::post_only(
    [](const ModelImportResult& result, const auto&...) {
        return result.success && !result.parts.empty() &&
               std::all_of(result.parts.begin(), result.parts.end(), [&](const auto& part) {
                   return !part.indices.empty() &&
                          std::all_of(part.indices.begin(), part.indices.end(), [&](auto index) {
                              if (index >= part.vertices.size()) return false;
                              const auto& p = part.vertices[index].position;
                              const auto& b = result.bounds;
                              return p.x >= b.min.x && p.x <= b.max.x &&
                                     p.y >= b.min.y && p.y <= b.max.y &&
                                     p.z >= b.min.z && p.z <= b.max.z;
                          });
               });
    });
}
