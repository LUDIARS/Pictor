#pragma once

#include "model_import_internal.h"
#include "../../visus/visus_json.h"

namespace pictor::model_import {

using Json = VisusValue;
using JsonArray = Json::Array;
using JsonObject = VisusMetadata;

const JsonObject& object(const Json& value);
const Json& required(const JsonObject& obj, std::string_view key);
const JsonArray& array(const JsonObject& obj, std::string_view key);
const JsonObject& at(const JsonArray& values, size_t index);
std::string_view string(const Json& value);
std::string_view string(const JsonObject& obj, std::string_view key, std::string_view fallback = {});
size_t integer(const Json& value);
size_t integer(const JsonObject& obj, std::string_view key, size_t fallback);
double number(const Json& value);

struct DataUri {
    std::string mime;
    std::vector<uint8_t> bytes;
};
DataUri decode_data_uri(Source& source, std::string_view uri);

struct Accessor {
    std::span<const uint8_t> bytes;
    size_t stride = 0;
    size_t count = 0;
    size_t component_type = 0;
    size_t component_size = 0;
    bool normalized = false;

    uint32_t unsigned_value(size_t element, size_t component) const;
    float value(size_t element, size_t component) const;
};

class GltfData {
public:
    GltfData(Source& source, std::span<const uint8_t> bytes, ModelFormat format);
    GltfData(const GltfData&) = delete;
    GltfData& operator=(const GltfData&) = delete;
    const JsonObject& root() const { return document_.as_object(); }
    std::span<const uint8_t> view(size_t index) const;
    Accessor accessor(size_t index, size_t components) const;

private:
    Json document_;
    std::vector<std::vector<uint8_t>> owned_buffers_;
    std::vector<std::span<const uint8_t>> buffers_;
};

} // namespace pictor::model_import
