#pragma once

#include "pictor/material/procedural_natural_aging.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace pictor {

// ============================================================
// Substance Painter-Style Procedural Surface Patterns + BumpMap
// (Zero-Texture GPU, Per-Pixel Tangent-Space Bump, Near-LOD0 Gated)
// ============================================================
// All 8 UBOs match set = 1, binding = 6 (std140 = 80 bytes = 5 x vec4/uvec4)
// in their respective shaders/procedural_*.glsl files.

// ------------------------------------------------------------
// 1. Kaiju Armored Skin & Scales (shaders/procedural_kaiju_skin.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralKaijuSkinParams {
    float scale_color[3] = {0.16f, 0.19f, 0.15f};
    float scale_depth    = 0.0f; // [0..1]

    float crevice_glow_color[3] = {1.0f, 0.24f, 0.04f};
    float bio_glow_intensity    = 0.0f; // [0..4] HDR emissive in scale fissures

    float scale_density    = 14.0f;
    float wrinkle_int      = 0.72f;
    float armor_anisotropy = 1.35f;
    float glow_pulse_speed = 0.85f;

    float lod_fade_start  = 18.0f;
    float lod_fade_end    = 30.0f;
    float wet_slime_sheen = 0.55f;
    float bump_strength   = 0.85f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u && scale_depth > 0.0f;
    }

    static ProceduralKaijuSkinParams magma_kaiju_hide(float glow = 1.90f) {
        ProceduralKaijuSkinParams p;
        p.scale_color[0] = 0.14f; p.scale_color[1] = 0.16f; p.scale_color[2] = 0.15f;
        p.scale_depth        = 0.95f;
        p.bio_glow_intensity = std::max(glow, 0.0f);
        p.flags              = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralKaijuSkinParams) == 80);
static_assert(alignof(ProceduralKaijuSkinParams) == 16);

// ------------------------------------------------------------
// 2. LED Pebbled / Micro-Lens Diffuser Glass (shaders/procedural_led_glass.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralLedGlassParams {
    float led_color[3]       = {0.95f, 0.28f, 0.58f};
    float emission_intensity = 2.20f; // [0..6]

    float pebble_scale = 20.0f;
    float led_grid     = 26.0f;
    float pebble_type  = 0.0f;  // 0 = organic Voronoi pebbled glass, 1 = regular micro-lens dome array
    float frost_blur   = 0.42f; // [0..1]

    float rgb_subpixel_split = 0.85f;
    float refract_warp       = 0.65f;
    float bezel_darkness     = 0.78f;
    float anim_speed         = 0.75f;

    float lod_fade_start  = 18.0f;
    float lod_fade_end    = 30.0f;
    float glass_roughness = 0.10f;
    float bump_strength   = 0.85f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u;
    }

    static ProceduralLedGlassParams shibuya_neon_pebbled_led() {
        ProceduralLedGlassParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }

    static ProceduralLedGlassParams optical_microlens_led() {
        ProceduralLedGlassParams p;
        p.led_color[0] = 0.25f; p.led_color[1] = 0.82f; p.led_color[2] = 1.0f;
        p.pebble_type  = 1.0f;
        p.frost_blur   = 0.28f;
        p.flags        = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralLedGlassParams) == 80);
static_assert(alignof(ProceduralLedGlassParams) == 16);

// ------------------------------------------------------------
// 3. Anisotropic Brushed Metal (shaders/procedural_brushed_metal.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralBrushedMetalParams {
    float grain_density     = 16.0f;
    float streak_anisotropy = 18.0f;
    float radial_mode       = 0.0f; // 0 = linear, 1 = radial spun
    float brush_angle       = 0.0f; // radians

    float scratch_int        = 0.55f;
    float smudge_int         = 0.45f;
    float base_roughness     = 0.25f;
    float roughness_contrast = 0.24f;

    float tint_color[3]  = {0.96f, 0.97f, 1.00f};
    float metallic_floor = 0.94f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float pad0           = 0.0f;
    float bump_strength  = 0.65f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u;
    }

    static ProceduralBrushedMetalParams stainless_hairline() {
        ProceduralBrushedMetalParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralBrushedMetalParams) == 80);
static_assert(alignof(ProceduralBrushedMetalParams) == 16);

// ------------------------------------------------------------
// 4. Diamond Tread Plate (shaders/procedural_diamond_plate.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralDiamondPlateParams {
    float tile_density  = 12.0f;
    float lug_length    = 0.36f;
    float lug_width     = 0.11f;
    float edge_wear_int = 0.78f;

    float grime_color[3] = {0.06f, 0.055f, 0.05f};
    float recess_grime   = 0.65f;

    float wear_color[3]  = {0.78f, 0.80f, 0.84f};
    float metal_metallic = 0.88f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float base_roughness = 0.42f;
    float bump_strength  = 0.95f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u;
    }

    static ProceduralDiamondPlateParams industrial_walkway_steel() {
        ProceduralDiamondPlateParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralDiamondPlateParams) == 80);
static_assert(alignof(ProceduralDiamondPlateParams) == 16);

// ------------------------------------------------------------
// 5. Carbon Fiber 2x2 Twill Weave (shaders/procedural_carbon_fiber.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralCarbonFiberParams {
    float warp_color[3]  = {0.035f, 0.038f, 0.042f};
    float weave_contrast = 0.90f;

    float weft_color[3]    = {0.16f, 0.17f, 0.19f};
    float clear_coat_gloss = 0.85f;

    float weave_density     = 36.0f;
    float fiber_strand_freq = 6.0f;
    float tow_gap_darkness  = 0.80f;
    float weave_angle       = 0.0f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float metallic_sheen = 0.32f;
    float bump_strength  = 0.72f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u;
    }

    static ProceduralCarbonFiberParams glossy_twill_2x2() {
        ProceduralCarbonFiberParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralCarbonFiberParams) == 80);
static_assert(alignof(ProceduralCarbonFiberParams) == 16);

// ------------------------------------------------------------
// 6. Hammered Metal Paint (shaders/procedural_hammered_metal.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralHammeredMetalParams {
    float dimple_color[3] = {0.06f, 0.11f, 0.16f};
    float dimple_depth    = 0.92f;

    float flake_color[3]  = {0.72f, 0.82f, 0.92f};
    float flake_intensity = 0.75f;

    float dimple_scale    = 18.0f;
    float ridge_sharpness = 1.60f;
    float flake_scale     = 140.0f;
    float base_roughness  = 0.26f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float paint_metallic = 0.74f;
    float bump_strength  = 0.85f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u && dimple_depth > 0.0f;
    }

    static ProceduralHammeredMetalParams utility_box_enamel() {
        ProceduralHammeredMetalParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralHammeredMetalParams) == 80);
static_assert(alignof(ProceduralHammeredMetalParams) == 16);

// ------------------------------------------------------------
// 7. Pebbled Leather & Creases (shaders/procedural_pebbled_leather.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralPebbledLeatherParams {
    float pore_color[3]    = {0.06f, 0.032f, 0.018f};
    float crease_intensity = 0.72f;

    float wear_color[3] = {0.34f, 0.20f, 0.11f};
    float wear_sheen    = 0.65f;

    float pebble_density = 36.0f;
    float crease_scale   = 4.5f;
    float base_roughness = 0.46f;
    float grain_depth    = 0.92f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float pad0           = 0.0f;
    float bump_strength  = 0.85f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u && grain_depth > 0.0f;
    }

    static ProceduralPebbledLeatherParams vintage_brown_leather() {
        ProceduralPebbledLeatherParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralPebbledLeatherParams) == 80);
static_assert(alignof(ProceduralPebbledLeatherParams) == 16);

// ------------------------------------------------------------
// 8. Ceramic Tile & Brick Masonry (shaders/procedural_tile_masonry.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralTileMasonryParams {
    float grout_color[3] = {0.24f, 0.23f, 0.21f};
    float grout_width    = 0.07f;

    float tiles_x         = 5.0f;
    float tiles_y         = 11.0f;
    float row_stagger     = 0.50f; // 0.5 = running bond brick/tile
    float color_variation = 0.78f;

    float tile_roughness = 0.20f;
    float tile_tilt_rand = 0.75f;
    float edge_chip_int  = 0.48f;
    float grout_dirt_int = 0.70f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float bevel_width    = 0.08f;
    float bump_strength  = 0.85f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u;
    }

    static ProceduralTileMasonryParams shibuya_building_tile() {
        ProceduralTileMasonryParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralTileMasonryParams) == 80);
static_assert(alignof(ProceduralTileMasonryParams) == 16);

} // namespace pictor
