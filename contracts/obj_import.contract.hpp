#pragma once

#include "../src/data/model_import/model_import_contract.h"
#include "pictor/data/model_importer.h"

#include <algorithm>

namespace pictor::model_import {
inline const auto obj_contract = augur::post_only(
    [](const ModelImportResult& result, const auto&...) {
        return result.success && result.format == ModelFormat::OBJ && !result.parts.empty() &&
               std::all_of(result.parts.begin(), result.parts.end(), [&](const auto& part) {
                   return part.material_slot < result.materials.size() && !part.indices.empty() &&
                          std::all_of(part.indices.begin(), part.indices.end(),
                                      [&](auto index) { return index < part.vertices.size(); });
               });
    });
}
