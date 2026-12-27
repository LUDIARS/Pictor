#pragma once

#include "pictor/material/procedural_weathering.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace pictor {

// ============================================================
// Procedural Natural Aging Pack (Zero-Texture GPU, Near-LOD0 Gated)
// ============================================================
// All 6 UBOs match set = 1, binding = 6 (std140 = 80 bytes = 5 x vec4/uvec4)
// in their respective shaders/procedural_*.glsl files.

inline constexpr uint32_t kNaturalAgingFlagEnabled = 1u << 0;

template <typename ParamsT>
inline float natural_aging_lod_weight(uint32_t lod_level,
                                      float    camera_distance,
                                      const ParamsT& params) {
    if (!params.is_enabled() || lod_level > params.max_lod) return 0.0f;
    const float fs = std::max(params.lod_fade_start, 0.0f);
    const float fe = std::max(params.lod_fade_end, fs + 0.001f);
    if (camera_distance >= fe) return 0.0f;
    const float w = 1.0f - weathering_smoothstep(fs, fe, camera_distance);
    return (w <= 0.001f) ? 0.0f : w;
}

// ------------------------------------------------------------
// 1. Concrete Aging (shaders/procedural_concrete_aging.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralConcreteAgingParams {
    float efflorescence_color[3] = {0.82f, 0.81f, 0.77f};
    float efflorescence          = 0.0f; // [0..1]

    float spall_color[3] = {0.30f, 0.29f, 0.27f};
    float spalling       = 0.0f; // [0..1]

    float world_scale     = 1.10f;
    float crack_intensity = 0.0f; // [0..1]
    float grime_intensity = 0.0f; // [0..1]
    float streak_stretch  = 0.32f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float up_bias        = 0.55f;
    float bump_strength  = 0.35f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u
            && (efflorescence > 0.0f || spalling > 0.0f || crack_intensity > 0.0f || grime_intensity > 0.0f);
    }

    static ProceduralConcreteAgingParams shibuya_overpass_concrete() {
        ProceduralConcreteAgingParams p;
        p.efflorescence   = 0.65f;
        p.spalling        = 0.50f;
        p.crack_intensity = 0.72f;
        p.grime_intensity = 0.58f;
        p.flags           = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralConcreteAgingParams) == 80);
static_assert(alignof(ProceduralConcreteAgingParams) == 16);

// ------------------------------------------------------------
// 2. Paint Chalking & Peeling (shaders/procedural_paint_peel.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralPaintPeelParams {
    float undercoat_color[3] = {0.26f, 0.25f, 0.24f};
    float undercoat_metallic = 0.75f; // 0=mortar/wood, 0.8=bare steel

    float chalk_color[3] = {0.72f, 0.74f, 0.76f};
    float chalking       = 0.0f; // [0..1]

    float world_scale    = 1.05f;
    float peel_intensity = 0.0f; // [0..1]
    float craquelure     = 0.0f; // [0..1]
    float flake_scale    = 2.60f;

    float lod_fade_start   = 18.0f;
    float lod_fade_end     = 30.0f;
    float edge_curl_shadow = 0.85f;
    float bump_strength    = 0.35f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u
            && (chalking > 0.0f || peel_intensity > 0.0f || craquelure > 0.0f);
    }

    static ProceduralPaintPeelParams shibuya_shutter_peel() {
        ProceduralPaintPeelParams p;
        p.undercoat_color[0] = 0.28f; p.undercoat_color[1] = 0.26f; p.undercoat_color[2] = 0.24f;
        p.undercoat_metallic = 0.78f;
        p.chalking           = 0.48f;
        p.peel_intensity     = 0.62f;
        p.craquelure         = 0.65f;
        p.flags              = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralPaintPeelParams) == 80);
static_assert(alignof(ProceduralPaintPeelParams) == 16);

// ------------------------------------------------------------
// 3. Moss & Mildew (shaders/procedural_moss_mildew.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralMossMildewParams {
    float moss_color_core[3] = {0.065f, 0.145f, 0.038f};
    float moss_intensity     = 0.0f; // [0..1]

    float moss_color_tip[3]  = {0.19f, 0.28f, 0.065f};
    float mildew_intensity   = 0.0f; // [0..1]

    float world_scale    = 1.20f;
    float up_normal_bias = 0.55f;
    float damp_height    = 1.45f; // (m)
    float clump_contrast = 1.25f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float fuzz_sheen     = 0.65f;
    float bump_strength  = 0.35f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u
            && (moss_intensity > 0.0f || mildew_intensity > 0.0f);
    }

    static ProceduralMossMildewParams damp_alley_wall() {
        ProceduralMossMildewParams p;
        p.moss_intensity   = 0.78f;
        p.mildew_intensity = 0.62f;
        p.flags            = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralMossMildewParams) == 80);
static_assert(alignof(ProceduralMossMildewParams) == 16);

// ------------------------------------------------------------
// 4. Rain Wetness & Puddles (shaders/procedural_wetness.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralWetnessParams {
    float wetness         = 0.0f; // [0..1]
    float puddle_amount   = 0.0f; // [0..1]
    float porosity_darken = 0.75f;
    float world_scale     = 1.15f;

    float ripple_intensity   = 0.75f; // [0..1]
    float ripple_speed       = 1.60f;
    float wall_streak_int    = 0.0f;  // [0..1]
    float rain_time_override = -1.0f; // <0 uses SceneParams.time

    float puddle_tint[3]       = {0.06f, 0.075f, 0.095f};
    float puddle_min_roughness = 0.04f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float up_threshold   = 0.60f;
    float bump_strength  = 0.35f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u
            && (wetness > 0.0f || puddle_amount > 0.0f || wall_streak_int > 0.0f);
    }

    static ProceduralWetnessParams shibuya_rainstorm() {
        ProceduralWetnessParams p;
        p.wetness          = 0.85f;
        p.puddle_amount    = 0.68f;
        p.ripple_intensity = 0.85f;
        p.wall_streak_int  = 0.65f;
        p.flags            = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralWetnessParams) == 80);
static_assert(alignof(ProceduralWetnessParams) == 16);

// ------------------------------------------------------------
// 5. Asphalt Road Wear (shaders/procedural_asphalt_wear.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralAsphaltWearParams {
    float world_scale     = 1.15f;
    float crack_intensity = 0.0f; // [0..1]
    float tar_patch_int   = 0.0f; // [0..1]
    float rut_wear        = 0.0f; // [0..1]

    float oil_slick_int   = 0.0f; // [0..1]
    float aggregate_grain = 0.0f; // [0..1]
    float rut_axis_angle  = 0.0f; // radians
    float rut_spacing     = 1.55f; // (m)

    float tar_color[3]  = {0.025f, 0.025f, 0.028f};
    float tar_roughness = 0.20f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float pad0           = 0.0f;
    float bump_strength  = 0.38f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u
            && (crack_intensity > 0.0f || tar_patch_int > 0.0f || rut_wear > 0.0f
                || oil_slick_int > 0.0f || aggregate_grain > 0.0f);
    }

    static ProceduralAsphaltWearParams shibuya_crossing_asphalt() {
        ProceduralAsphaltWearParams p;
        p.crack_intensity = 0.72f;
        p.tar_patch_int   = 0.65f;
        p.rut_wear        = 0.60f;
        p.oil_slick_int   = 0.55f;
        p.aggregate_grain = 0.80f;
        p.flags           = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralAsphaltWearParams) == 80);
static_assert(alignof(ProceduralAsphaltWearParams) == 16);

// ------------------------------------------------------------
// 6. Glass & Acrylic Weathering (shaders/procedural_glass_weathering.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralGlassWeatheringParams {
    float haze_color[3]  = {0.78f, 0.80f, 0.82f};
    float haze_intensity = 0.0f; // [0..1]

    float world_scale       = 1.25f;
    float droplet_intensity = 0.0f; // [0..1]
    float water_spot_int    = 0.0f; // [0..1]
    float scratch_intensity = 0.0f; // [0..1]

    float edge_frame_bias     = 0.75f;
    float droplet_scale       = 7.50f;
    float condensation_streak = 0.65f;
    float pad0                = 0.0f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float pad1           = 0.0f;
    float bump_strength  = 0.32f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u
            && (haze_intensity > 0.0f || droplet_intensity > 0.0f
                || water_spot_int > 0.0f || scratch_intensity > 0.0f);
    }

    static ProceduralGlassWeatheringParams storefront_condensation() {
        ProceduralGlassWeatheringParams p;
        p.haze_intensity    = 0.58f;
        p.droplet_intensity = 0.82f;
        p.water_spot_int    = 0.65f;
        p.scratch_intensity = 0.45f;
        p.flags             = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralGlassWeatheringParams) == 80);
static_assert(alignof(ProceduralGlassWeatheringParams) == 16);

} // namespace pictor
