#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace pictor {

// ============================================================
// Procedural Dirt & Rust Weathering Parameters (Zero-Texture GPU)
// ============================================================
// テクスチャを生成せず、GPU 側で 3D ワールド空間の雲状 FBM ノイズと
// メッシュ単位 UV 配置ゾーンから汚れ (dirt) とサビ (rust) を評価するための UBO レイアウト。
//
// shaders/procedural_weathering.glsl:
//   - set = 1, binding = 6: WeatheringParams (std140 = 112 B = 7 x vec4)
//   - set = 1, binding = 7: MeshRustZones    (std140 = 272 B = uvec4 + 8 x 2 vec4)
//
// LOD 設計:
//   - max_lod (既定 0 = 近景 LOD0 のみ) を超える LOD は描画・評価しない。
//   - カメラ距離が lod_fade_end (既定 30.0 m) 以上なら CPU 側パイプライン選択
//     および GPU 側早期 return の両方でスキップし、中景・遠景コストを 0 に保つ。

inline constexpr uint32_t kWeatheringFlagEnabled     = 1u << 0;
inline constexpr uint32_t kRustZoneFlagZonesOnly     = 1u << 0;
inline constexpr uint32_t kMaxRustZonesPerMesh       = 8u;

struct alignas(16) ProceduralWeatheringParams {
    // vec4 dirtColorIntensity: rgb = linear dirt albedo, a = dirt intensity [0..1]
    float dirt_color[3]  = {0.075f, 0.070f, 0.062f};
    float dirt_intensity = 0.0f;

    // vec4 rustColorCoreIntensity: rgb = linear deep iron-oxide core, a = rust intensity [0..1]
    float rust_color_core[3] = {0.16f, 0.045f, 0.018f};
    float rust_intensity     = 0.0f;

    // vec4 rustColorEdgeMetal: rgb = linear bright ochre edge, a = metallic affinity [0..1]
    float rust_color_edge[3]     = {0.36f, 0.115f, 0.032f};
    float rust_metallic_affinity = 0.75f;

    // vec4 scaleWarp: world-space cloud frequency, vertical streak scale, domain warp, micro-normal bump
    float world_scale   = 0.85f;
    float dirt_streak_y = 0.28f;
    float cloud_warp    = 0.55f;
    float bump_strength = 0.25f;

    // vec4 lodParams: distance fade window (m), upward cavity bias, lower-wall splash height (m)
    float lod_fade_start       = 18.0f;
    float lod_fade_end         = 30.0f;
    float cavity_up_bias       = 0.50f;
    float ground_splash_height = 1.60f;

    // vec4 rustQuality: designer-tunable rust surface texture & contrast
    float rust_roughness_base   = 0.84f; // [0.35..0.98] base matte roughness of rust crust
    float rust_grain_scale      = 1.45f; // [0.40..6.00] pitting/grain frequency multiplier
    float rust_blister_contrast = 1.00f; // [0.40..2.50] blister edge sharpness
    float rust_albedo_darken    = 0.00f; // [0.00..0.85] deep-aged darkening shift

    // uvec4 lodControl: current object LOD, max allowed LOD (0=Near only), max FBM octaves (1..4), flags
    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kWeatheringFlagEnabled) != 0u
            && (dirt_intensity > 0.0f || rust_intensity > 0.0f);
    }

    static ProceduralWeatheringParams disabled() {
        return ProceduralWeatheringParams{};
    }

    static ProceduralWeatheringParams urban_concrete_dirt(
        float dirt = 0.55f, float fade_start = 18.0f, float fade_end = 30.0f) {
        ProceduralWeatheringParams p;
        p.dirt_intensity         = std::clamp(dirt, 0.0f, 1.0f);
        p.rust_intensity         = 0.08f;
        p.rust_metallic_affinity = 0.90f;
        p.world_scale            = 0.75f;
        p.dirt_streak_y          = 0.22f;
        p.cloud_warp             = 0.60f;
        p.bump_strength          = 0.20f;
        p.lod_fade_start         = fade_start;
        p.lod_fade_end           = fade_end;
        p.cavity_up_bias         = 0.55f;
        p.ground_splash_height   = 1.80f;
        p.max_lod                = 0u;
        p.max_octaves            = 4u;
        p.flags                  = kWeatheringFlagEnabled;
        return p;
    }

    static ProceduralWeatheringParams weathered_steel_rust(
        float rust = 0.72f, float dirt = 0.35f,
        float fade_start = 18.0f, float fade_end = 30.0f) {
        ProceduralWeatheringParams p;
        p.dirt_intensity         = std::clamp(dirt, 0.0f, 1.0f);
        p.rust_intensity         = std::clamp(rust, 0.0f, 1.0f);
        p.rust_metallic_affinity = 0.70f;
        p.world_scale            = 1.15f;
        p.dirt_streak_y          = 0.35f;
        p.cloud_warp             = 0.65f;
        p.bump_strength          = 0.38f;
        p.lod_fade_start         = fade_start;
        p.lod_fade_end           = fade_end;
        p.cavity_up_bias         = 0.40f;
        p.ground_splash_height   = 1.20f;
        p.rust_roughness_base    = 0.88f;
        p.rust_grain_scale       = 1.65f;
        p.rust_blister_contrast  = 1.25f;
        p.max_lod                = 0u;
        p.max_octaves            = 4u;
        p.flags                  = kWeatheringFlagEnabled;
        return p;
    }

    static ProceduralWeatheringParams shibuya_alley_grime(
        float dirt = 0.50f, float rust = 0.45f,
        float fade_start = 18.0f, float fade_end = 30.0f) {
        ProceduralWeatheringParams p;
        p.dirt_intensity         = std::clamp(dirt, 0.0f, 1.0f);
        p.rust_intensity         = std::clamp(rust, 0.0f, 1.0f);
        p.rust_metallic_affinity = 0.80f;
        p.world_scale            = 0.90f;
        p.dirt_streak_y          = 0.25f;
        p.cloud_warp             = 0.58f;
        p.bump_strength          = 0.30f;
        p.lod_fade_start         = fade_start;
        p.lod_fade_end           = fade_end;
        p.cavity_up_bias         = 0.50f;
        p.ground_splash_height   = 1.60f;
        p.max_lod                = 0u;
        p.max_octaves            = 4u;
        p.flags                  = kWeatheringFlagEnabled;
        return p;
    }
};

static_assert(sizeof(ProceduralWeatheringParams) == 112,
              "ProceduralWeatheringParams must match std140 WeatheringParams UBO (112 bytes)");
static_assert(alignof(ProceduralWeatheringParams) == 16,
              "ProceduralWeatheringParams must be 16-byte aligned");
static_assert(offsetof(ProceduralWeatheringParams, rust_color_core)     == 16);
static_assert(offsetof(ProceduralWeatheringParams, rust_color_edge)     == 32);
static_assert(offsetof(ProceduralWeatheringParams, world_scale)         == 48);
static_assert(offsetof(ProceduralWeatheringParams, lod_fade_start)      == 64);
static_assert(offsetof(ProceduralWeatheringParams, rust_roughness_base) == 80);
static_assert(offsetof(ProceduralWeatheringParams, current_lod)         == 96);

// ============================================================
// Per-Mesh Rust Placement Zones (set = 1, binding = 7, std140 = 272 B)
// ============================================================
// メッシュ単位で「サビを置く場所」ごとに 開始UV・範囲・サビ度合い・質感 を保持する。

struct alignas(16) MeshRustZone {
    // vec4 uvBounds: xy = start_uv (開始UV), zw = extent_uv (UV広がり幅)
    float start_u  = 0.0f;
    float start_v  = 0.0f;
    float extent_u = 0.25f;
    float extent_v = 0.25f;

    // vec4 zoneParams: intensity (度合い), roughness_texture (ザラつき質感), spread_softness, seed_offset
    float intensity         = 0.0f;
    float roughness_texture = 0.75f;
    float spread_softness   = 0.35f;
    float seed_offset       = 0.0f;
};

static_assert(sizeof(MeshRustZone) == 32, "MeshRustZone must be 32 bytes (2 x vec4)");
static_assert(alignof(MeshRustZone) == 16, "MeshRustZone must be 16-byte aligned");

struct alignas(16) MeshRustZoneTable {
    // uvec4 zoneHeader
    uint32_t zone_count   = 0u;
    uint32_t mesh_id_hash = 0u;
    uint32_t flags        = 0u; // bit 0 = kRustZoneFlagZonesOnly
    uint32_t pad0         = 0u;

    std::array<MeshRustZone, kMaxRustZonesPerMesh> zones = {};

    /// メッシュへサビ配置ゾーンを 1 件追加する (上限 8 件)。
    bool add_zone(float start_u, float start_v,
                  float extent_u, float extent_v,
                  float intensity,
                  float roughness_texture = 0.75f,
                  float spread_softness   = 0.35f,
                  float seed_offset       = 0.0f) {
        if (zone_count >= kMaxRustZonesPerMesh) return false;
        MeshRustZone& z     = zones[zone_count++];
        z.start_u           = start_u;
        z.start_v           = start_v;
        z.extent_u          = std::max(extent_u, 0.01f);
        z.extent_v          = std::max(extent_v, 0.01f);
        z.intensity         = std::clamp(intensity, 0.0f, 1.0f);
        z.roughness_texture = std::clamp(roughness_texture, 0.0f, 1.0f);
        z.spread_softness   = std::clamp(spread_softness, 0.02f, 1.0f);
        z.seed_offset       = seed_offset;
        return true;
    }

    void clear() {
        zone_count = 0u;
        zones      = {};
    }

    bool has_active_zones() const {
        for (uint32_t i = 0u; i < std::min(zone_count, kMaxRustZonesPerMesh); ++i) {
            if (zones[i].intensity > 0.0f) return true;
        }
        return false;
    }
};

static_assert(sizeof(MeshRustZoneTable) == 272,
              "MeshRustZoneTable must match std140 MeshRustZones UBO (272 bytes)");
static_assert(alignof(MeshRustZoneTable) == 16,
              "MeshRustZoneTable must be 16-byte aligned");
static_assert(offsetof(MeshRustZoneTable, zones) == 16);

// ============================================================
// CPU-Side LOD Gating Helpers (Mirror of procedural_weathering.glsl)
// ============================================================

inline float weathering_smoothstep(float edge0, float edge1, float x) {
    const float denom = edge1 - edge0;
    if (denom <= 0.0f) return (x >= edge1) ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / denom, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float weathering_lod_weight(uint32_t lod_level,
                                   float    camera_distance,
                                   const ProceduralWeatheringParams& params,
                                   const MeshRustZoneTable*          mesh_zones = nullptr) {
    const bool enabled = ((params.flags & kWeatheringFlagEnabled) != 0u)
        && (params.dirt_intensity > 0.0f || params.rust_intensity > 0.0f
            || (mesh_zones != nullptr && mesh_zones->has_active_zones()));
    if (!enabled) return 0.0f;
    if (lod_level > params.max_lod) return 0.0f;
    const float fade_start = std::max(params.lod_fade_start, 0.0f);
    const float fade_end   = std::max(params.lod_fade_end, fade_start + 0.001f);
    if (camera_distance >= fade_end) return 0.0f;
    const float w = 1.0f - weathering_smoothstep(fade_start, fade_end, camera_distance);
    return (w <= 0.001f) ? 0.0f : w;
}

inline bool should_evaluate_weathering(uint32_t lod_level,
                                       float    camera_distance,
                                       const ProceduralWeatheringParams& params,
                                       const MeshRustZoneTable*          mesh_zones = nullptr) {
    return weathering_lod_weight(lod_level, camera_distance, params, mesh_zones) > 0.0f;
}

inline uint32_t weathering_octave_count(uint32_t lod_level,
                                        float    camera_distance,
                                        const ProceduralWeatheringParams& params,
                                        const MeshRustZoneTable*          mesh_zones = nullptr) {
    if (!should_evaluate_weathering(lod_level, camera_distance, params, mesh_zones)) return 0u;
    const uint32_t max_oct  = std::clamp(params.max_octaves, 1u, 4u);
    const float fade_start  = std::max(params.lod_fade_start, 0.0f);
    const float fade_end    = std::max(params.lod_fade_end, fade_start + 0.001f);
    const float dist_ratio  = camera_distance / fade_end;
    if (dist_ratio > 0.65f) return std::min(max_oct, 2u);
    if (dist_ratio > 0.35f) return std::min(max_oct, 3u);
    return max_oct;
}

} // namespace pictor
