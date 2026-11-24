#pragma once

#include "gltf_data.h"

namespace pictor::model_import {

void read_gltf_materials(Source& source, const GltfData& data, ModelImportResult& result);

} // namespace pictor::model_import
