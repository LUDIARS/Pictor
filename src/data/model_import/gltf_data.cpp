#include "gltf_data.h"

#include <bit>

namespace pictor::model_import {

const JsonObject& object(const Json& value) {
    if (!value.is_object()) invalid("expected glTF JSON object");
    return value.as_object();
}

const Json& required(const JsonObject& obj, std::string_view key) {
    if (const auto* value = obj.find(key)) return *value;
    invalid("missing glTF field: " + std::string(key));
}

const JsonArray& array(const JsonObject& obj, std::string_view key) {
    static const JsonArray empty;
    const auto* value = obj.find(key);
    if (!value) return empty;
    if (!value->is_array()) invalid("expected glTF array: " + std::string(key));
    return value->as_array();
}

const JsonObject& at(const JsonArray& values, size_t index) {
    if (index >= values.size()) invalid("glTF JSON index out of range");
    return object(values[index]);
}

std::string_view string(const Json& value) {
    if (!value.is_string()) invalid("expected glTF string");
    return value.as_string();
}

std::string_view string(const JsonObject& obj, std::string_view key, std::string_view fallback) {
    const auto* value = obj.find(key);
    return value ? string(*value) : fallback;
}

double number(const Json& value) {
    if (!value.is_number() || !std::isfinite(value.as_number())) invalid("invalid glTF number");
    return value.as_number();
}

size_t integer(const Json& value) {
    const auto n = number(value);
    if (n < 0 || n > std::numeric_limits<uint32_t>::max() || std::floor(n) != n)
        invalid("glTF integer out of range");
    return static_cast<size_t>(n);
}

size_t integer(const JsonObject& obj, std::string_view key, size_t fallback) {
    const auto* value = obj.find(key);
    return value ? integer(*value) : fallback;
}

namespace {

uint32_t little_uint(std::span<const uint8_t> bytes) {
    uint32_t value = 0;
    for (size_t i = 0; i < bytes.size(); ++i)
        value |= static_cast<uint32_t>(bytes[i]) << (i * 8);
    return value;
}

constexpr uint32_t glb_magic = 0x46546c67;
constexpr uint32_t json_chunk = 0x4e4f534a;
constexpr uint32_t bin_chunk = 0x004e4942;
constexpr size_t glb_header_size = 12;
constexpr size_t chunk_header_size = 8;

struct Chunks {
    std::span<const uint8_t> json;
    std::span<const uint8_t> bin;
};

Chunks glb_chunks(std::span<const uint8_t> bytes) {
    if (bytes.size() < glb_header_size || little_uint(bytes.first(4)) != glb_magic)
        invalid("invalid GLB header");
    if (little_uint(bytes.subspan(4, 4)) != 2) invalid("unsupported GLB version");
    if (little_uint(bytes.subspan(8, 4)) != bytes.size()) invalid("GLB declared length mismatch");
    auto chunks = bytes.subspan(glb_header_size);
    Chunks result;
    size_t index = 0;
    while (!chunks.empty()) {
        if (chunks.size() < chunk_header_size) invalid("truncated GLB chunk header");
        const auto length = little_uint(chunks.first(4));
        const auto type = little_uint(chunks.subspan(4, 4));
        chunks = chunks.subspan(chunk_header_size);
        if (length % 4 != 0 || length > chunks.size()) invalid("GLB chunk length mismatch");
        if (index == 0 && type == json_chunk && length != 0) result.json = chunks.first(length);
        else if (index == 1 && type == bin_chunk && length != 0) result.bin = chunks.first(length);
        else if (index == 0 || type == json_chunk || type == bin_chunk) invalid("invalid GLB chunk order");
        chunks = chunks.subspan(length);
        ++index;
    }
    if (result.json.empty()) invalid("missing GLB JSON chunk");
    return result;
}

size_t base64_digit(char ch) {
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto value = alphabet.find(ch);
    if (value == alphabet.npos) invalid("invalid base64 in glTF data URI");
    return value;
}

size_t component_size(size_t type) {
    switch (type) {
    case 5120: case 5121: return 1;
    case 5122: case 5123: return 2;
    case 5125: case 5126: return 4;
    default: invalid("unsupported glTF accessor componentType");
    }
}

std::vector<uint8_t> read_buffer(Source& source, std::string_view uri) {
    if (!uri.starts_with("data:")) return source.fetch(relative_reference(uri, {}, true));
    auto data = decode_data_uri(source, uri);
    if (data.mime != "application/octet-stream" && data.mime != "application/gltf-buffer")
        invalid("invalid glTF buffer data URI media type");
    return std::move(data.bytes);
}

} // namespace

DataUri decode_data_uri(Source& source, std::string_view uri) {
    const auto comma = uri.find(',');
    if (!uri.starts_with("data:") || comma == uri.npos || comma > 128 ||
        !uri.substr(5, comma - 5).ends_with(";base64"))
        invalid("unsupported glTF data URI encoding");
    const auto encoded = uri.substr(comma + 1);
    if (encoded.empty() || encoded.size() % 4 != 0) invalid("invalid glTF data URI length");
    const size_t padding = encoded.ends_with("==") ? 2 : (encoded.ends_with('=') ? 1 : 0);
    const size_t decoded_size = encoded.size() / 4 * 3 - padding;
    source.charge_bytes(decoded_size);
    DataUri result;
    result.mime = uri.substr(5, comma - 5 - std::string_view(";base64").size());
    result.bytes.reserve(decoded_size);
    for (size_t i = 0; i < encoded.size(); i += 4) {
        const bool last = encoded.size() - i == 4;
        const auto a = base64_digit(encoded[i]);
        const auto b = base64_digit(encoded[i + 1]);
        const auto c = last && padding == 2 ? 0 : base64_digit(encoded[i + 2]);
        const auto d = last && padding != 0 ? 0 : base64_digit(encoded[i + 3]);
        result.bytes.push_back(static_cast<uint8_t>((a << 2) | (b >> 4)));
        if (!last || padding < 2) result.bytes.push_back(static_cast<uint8_t>((b << 4) | (c >> 2)));
        if (!last || padding == 0) result.bytes.push_back(static_cast<uint8_t>((c << 6) | d));
    }
    return result;
}

GltfData::GltfData(Source& source, std::span<const uint8_t> bytes, ModelFormat format) {
    const auto chunks = format == ModelFormat::GLB ? glb_chunks(bytes) : Chunks{bytes, {}};
    std::string error;
    if (!visus_json::parse(text_view(chunks.json), document_, &error)) invalid("glTF JSON: " + error);
    const auto& doc = object(document_);
    const auto& asset = object(required(doc, "asset"));
    if (string(asset, "version") != "2.0" || string(asset, "minVersion", "2.0") != "2.0")
        invalid("unsupported glTF asset version");
    const auto& extensions = array(doc, "extensionsRequired");
    if (!extensions.empty()) invalid("unsupported required glTF extension: " + std::string(string(extensions.front())));
    const auto& buffers = array(doc, "buffers");
    // Every buffer is read (external file or data URI) whether or not it is used.
    if (buffers.size() > parse_limits::kMaxGltfBuffers) invalid("too many glTF buffers");
    owned_buffers_.reserve(buffers.size());
    buffers_.reserve(buffers.size());
    for (size_t i = 0; i < buffers.size(); ++i) {
        const auto& buffer = at(buffers, i);
        const auto length = integer(required(buffer, "byteLength"));
        if (length == 0 || length > max_asset_bytes) invalid("glTF buffer byteLength out of range");
        if (const auto* uri = buffer.find("uri")) {
            auto content = read_buffer(source, string(*uri));
            if (content.size() < length) invalid("glTF buffer is shorter than its byteLength");
            owned_buffers_.push_back(std::move(content));
            buffers_.push_back(std::span<const uint8_t>(owned_buffers_.back()).first(length));
        } else {
            if (i != 0 || length > chunks.bin.size() || chunks.bin.size() - length > 3)
                invalid("GLB BIN buffer length mismatch or missing glTF buffer URI");
            buffers_.push_back(chunks.bin.first(length));
        }
    }
    const auto& views = array(doc, "bufferViews");
    for (size_t i = 0; i < views.size(); ++i) view(i);
}

std::span<const uint8_t> GltfData::view(size_t index) const {
    const auto& item = at(array(root(), "bufferViews"), index);
    const auto buffer = integer(required(item, "buffer"));
    if (buffer >= buffers_.size()) invalid("glTF buffer index out of range");
    const auto offset = integer(item, "byteOffset", 0);
    const auto length = integer(required(item, "byteLength"));
    auto bytes = buffers_[buffer];
    if (length == 0 || offset > bytes.size() || length > bytes.size() - offset)
        invalid("glTF bufferView exceeds buffer bounds");
    return bytes.subspan(offset, length);
}

Accessor GltfData::accessor(size_t index, size_t components) const {
    const auto& item = at(array(root(), "accessors"), index);
    if (item.has("sparse")) invalid("sparse glTF accessor is unsupported");
    constexpr std::string_view vector_types[] = {"", "SCALAR", "VEC2", "VEC3", "VEC4"};
    if (components == 0 || components >= std::size(vector_types) ||
        string(item, "type") != vector_types[components])
        invalid("unexpected glTF accessor type");
    const auto count = integer(required(item, "count"));
    if (count == 0 || count > (components == 1 ? max_indices : max_vertices))
        invalid("glTF accessor count out of range");
    const auto type = integer(required(item, "componentType"));
    const auto size = component_size(type);
    const auto width = size * components;
    const auto view_index = integer(required(item, "bufferView"));
    const auto& definition = at(array(root(), "bufferViews"), view_index);
    const auto stride = integer(definition, "byteStride", width);
    const auto offset = integer(item, "byteOffset", 0);
    const auto view_offset = integer(definition, "byteOffset", 0);
    if (stride == 0 || stride < width || stride > 252 || stride % size || offset % size || view_offset % size ||
        (components > 1 && (offset % 4 || stride % 4)) ||
        (components == 1 && definition.has("byteStride")))
        invalid("invalid glTF accessor stride or alignment");
    auto bytes = view(view_index);
    if (offset > bytes.size() || width > bytes.size() - offset ||
        count - 1 > (bytes.size() - offset - width) / stride)
        invalid("glTF accessor exceeds bufferView bounds");
    bool normalized = false;
    if (const auto* flag = item.find("normalized")) {
        if (!flag->is_bool()) invalid("invalid glTF accessor normalized flag");
        normalized = flag->as_bool();
    }
    return {bytes.subspan(offset), stride, count, type, size, normalized};
}

uint32_t Accessor::unsigned_value(size_t element, size_t component) const {
    return little_uint(bytes.subspan(element * stride + component * component_size, component_size));
}

float Accessor::value(size_t element, size_t component) const {
    const auto bits = unsigned_value(element, component);
    if (component_type == 5126) return finite_float(std::bit_cast<float>(bits));
    if (component_type == 5121) return static_cast<float>(bits) / 255.0f;
    return static_cast<float>(bits) / 65535.0f;
}

} // namespace pictor::model_import
