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

// ------------------------------------------------------------
// 9. Layered Kaiju — Bio-Luminescent Pulse Layer (set=1, binding=7, 80 B)
//    shaders/procedural_kaiju_pulse.glsl (pbr_kaiju_layered.frag)
// ------------------------------------------------------------
struct alignas(16) ProceduralKaijuPulseParams {
    float core_glow_color[3] = {1.0f, 0.42f, 0.06f};
    float pulse_intensity    = 0.0f; // [0..6] HDR emissive multiplier

    float edge_glow_color[3] = {0.88f, 0.12f, 0.02f};
    float wound_glow_boost   = 1.85f; // extra brightness leaking out of fresh scars

    float pulse_speed        = 1.45f;
    float wave_frequency     = 2.60f;
    float heartbeat_sharpness = 2.80f;
    float time_override      = -1.0f; // <0 uses SceneParams.time

    float lod_fade_start     = 18.0f;
    float lod_fade_end       = 30.0f;
    float subdermal_vein_int = 0.65f;
    float subsurface_bleed   = 0.55f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u && pulse_intensity > 0.0f;
    }

    static ProceduralKaijuPulseParams magma_heartbeat(float intensity = 2.6f) {
        ProceduralKaijuPulseParams p;
        p.pulse_intensity = std::max(intensity, 0.0f);
        p.flags           = kNaturalAgingFlagEnabled;
        return p;
    }

    static ProceduralKaijuPulseParams atomic_charge_wave(float intensity = 3.0f) {
        ProceduralKaijuPulseParams p;
        p.core_glow_color[0] = 0.25f; p.core_glow_color[1] = 0.85f; p.core_glow_color[2] = 1.00f;
        p.edge_glow_color[0] = 0.05f; p.edge_glow_color[1] = 0.35f; p.edge_glow_color[2] = 0.95f;
        p.pulse_intensity    = std::max(intensity, 0.0f);
        p.wound_glow_boost   = 2.20f;
        p.wave_frequency     = 3.20f;
        p.flags              = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralKaijuPulseParams) == 80);
static_assert(alignof(ProceduralKaijuPulseParams) == 16);

// ------------------------------------------------------------
// 10. Layered Kaiju — Battle Scars Layer + BumpMap (set=1, binding=8, 80 B)
//     shaders/procedural_kaiju_scars.glsl (pbr_kaiju_layered.frag)
// ------------------------------------------------------------
struct alignas(16) ProceduralKaijuScarsParams {
    float healed_color[3] = {0.42f, 0.37f, 0.34f};
    float scar_intensity  = 0.0f; // [0..1]

    float wound_color[3]  = {0.22f, 0.035f, 0.025f};
    float wound_freshness = 0.65f; // [0=old calloused .. 1=fresh raw wound]

    float scar_density   = 5.0f;   // [1..6] hero curved slashes + claw rakes
    float slash_width    = 0.019f; // [0.005..0.06]
    float chip_patch_int = 0.55f;  // [0..1] fine combat micro-fissures
    float seed           = 2.3f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float welt_ridge     = 0.88f;  // [0..1] raised scar lip
    float bump_strength  = 1.15f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kNaturalAgingFlagEnabled) != 0u && scar_intensity > 0.0f;
    }

    static ProceduralKaijuScarsParams battle_veteran_scars(float freshness = 0.72f) {
        ProceduralKaijuScarsParams p;
        p.scar_intensity  = 0.95f;
        p.wound_freshness = std::clamp(freshness, 0.0f, 1.0f);
        p.flags           = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralKaijuScarsParams) == 80);
static_assert(alignof(ProceduralKaijuScarsParams) == 16);

// ------------------------------------------------------------
// 11. Stitched Leather Goods (shaders/procedural_stitched_leather.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralStitchedLeatherParams {
    float stitch_color[3]  = {0.86f, 0.78f, 0.62f};
    float stitch_intensity = 0.95f;

    float patina_color[3] = {0.36f, 0.21f, 0.11f};
    float patina_wear     = 0.70f;

    float grain_density    = 76.0f;
    float panel_grid_scale = 2.0f;
    float stitch_per_panel = 14.0f;
    float double_stitch    = 1.0f; // 0=single, 1=double saddle stitch

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float base_roughness = 0.42f;
    float bump_strength  = 0.95f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const { return (flags & kNaturalAgingFlagEnabled) != 0u; }

    static ProceduralStitchedLeatherParams saddle_stitched_bag() {
        ProceduralStitchedLeatherParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralStitchedLeatherParams) == 80);
static_assert(alignof(ProceduralStitchedLeatherParams) == 16);

// ------------------------------------------------------------
// 12. Woven Cloth / Denim / Canvas (shaders/procedural_woven_fabric.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralWovenFabricParams {
    float weft_color[3] = {0.56f, 0.60f, 0.66f};
    float fuzz_sheen    = 0.76f;

    float thread_density   = 128.0f;
    float weave_type       = 1.0f; // 0=plain canvas, 1=2x1 denim twill
    float yarn_twist       = 0.85f;
    float fold_wrinkle_int = 0.60f;

    float fade_wear_int   = 0.62f;
    float thread_gap_dark = 0.65f;
    float base_roughness  = 0.88f;
    float weave_angle     = 0.0f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float pad0           = 0.0f;
    float bump_strength  = 0.72f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const { return (flags & kNaturalAgingFlagEnabled) != 0u; }

    static ProceduralWovenFabricParams indigo_denim_twill() {
        ProceduralWovenFabricParams p;
        p.weave_type = 1.0f;
        p.flags      = kNaturalAgingFlagEnabled;
        return p;
    }

    static ProceduralWovenFabricParams heavy_cotton_canvas() {
        ProceduralWovenFabricParams p;
        p.weft_color[0] = 0.62f; p.weft_color[1] = 0.57f; p.weft_color[2] = 0.46f;
        p.thread_density = 96.0f;
        p.weave_type     = 0.0f;
        p.fade_wear_int  = 0.35f;
        p.flags          = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralWovenFabricParams) == 80);
static_assert(alignof(ProceduralWovenFabricParams) == 16);

// ------------------------------------------------------------
// 13. Knit / Wool Sweater Fabric (shaders/procedural_knit_fabric.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralKnitFabricParams {
    float yarn_alt_color[3] = {0.74f, 0.24f, 0.20f};
    float wool_fuzz_sheen   = 0.85f;

    float stitch_cols    = 24.0f;
    float stitch_rows    = 32.0f;
    float yarn_thickness = 0.35f;
    float rib_accent     = 0.45f;

    float ply_twist      = 0.85f;
    float heather_mix    = 0.55f;
    float base_roughness = 0.94f;
    float gap_darkness   = 0.78f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float pad0           = 0.0f;
    float bump_strength  = 0.90f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const { return (flags & kNaturalAgingFlagEnabled) != 0u; }

    static ProceduralKnitFabricParams wool_sweater_knit() {
        ProceduralKnitFabricParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralKnitFabricParams) == 80);
static_assert(alignof(ProceduralKnitFabricParams) == 16);

// ------------------------------------------------------------
// 14. Twisted Hemp / Shimenawa Rope (shaders/procedural_twisted_rope.glsl)
// ------------------------------------------------------------
struct alignas(16) ProceduralTwistedRopeParams {
    float valley_color[3] = {0.10f, 0.075f, 0.045f};
    float fiber_fuzz      = 0.85f;

    float strand_count  = 3.0f;
    float twist_rate    = 6.5f;
    float fiber_density = 15.0f;
    float rope_angle    = 0.0f;

    float fray_roughness  = 0.95f;
    float color_variation = 0.65f;
    float valley_depth    = 0.88f;
    float grime_int       = 0.35f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float pad0           = 0.0f;
    float bump_strength  = 1.05f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const { return (flags & kNaturalAgingFlagEnabled) != 0u; }

    static ProceduralTwistedRopeParams shimenawa_hemp_rope() {
        ProceduralTwistedRopeParams p;
        p.flags = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralTwistedRopeParams) == 80);
static_assert(alignof(ProceduralTwistedRopeParams) == 16);

// ------------------------------------------------------------
// 15. 3-Type Procedural Fur Coat (shaders/procedural_fur_coat.glsl)
//     Style 0 = Plush Toy, Style 1 = Bird Plumage, Style 2 = Cat/Dog Fur
// ------------------------------------------------------------
struct alignas(16) ProceduralFurCoatParams {
    float tip_color[3]    = {0.92f, 0.78f, 0.62f};
    float sheen_intensity = 0.72f;

    float pattern_color[3]  = {0.12f, 0.08f, 0.05f};
    float marking_intensity = 0.0f;

    float fur_style       = 0.0f; // 0=Plush Toy, 1=Bird Plumage, 2=Cat/Dog Coat
    float strand_density  = 72.0f;
    float clump_scale     = 3.4f;
    float groom_flow_warp = 0.75f;

    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float rim_fuzz       = 0.85f;
    float bump_strength  = 0.90f;

    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u;
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const { return (flags & kNaturalAgingFlagEnabled) != 0u; }

    /// 1) ぬいぐるみのファー (もこもこパイル＋強いベルベット逆光)
    static ProceduralFurCoatParams plush_toy_fur() {
        ProceduralFurCoatParams p;
        p.tip_color[0]      = 0.96f; p.tip_color[1] = 0.84f; p.tip_color[2] = 0.72f;
        p.sheen_intensity   = 0.65f;
        p.pattern_color[0]  = 0.98f; p.pattern_color[1] = 0.90f; p.pattern_color[2] = 0.82f;
        p.marking_intensity = 0.28f;
        p.fur_style         = 0.0f;
        p.strand_density    = 80.0f;
        p.clump_scale       = 4.2f;
        p.groom_flow_warp   = 0.45f;
        p.rim_fuzz          = 0.95f;
        p.bump_strength     = 0.85f;
        p.flags             = kNaturalAgingFlagEnabled;
        return p;
    }

    /// 2) 鳥の羽毛・ファー (重なり羽弁＋羽軸＋斜め羽枝バンプ＋構造色光沢)
    static ProceduralFurCoatParams bird_plumage_fur() {
        ProceduralFurCoatParams p;
        p.tip_color[0]      = 0.22f; p.tip_color[1] = 0.68f; p.tip_color[2] = 0.78f;
        p.sheen_intensity   = 0.88f;
        p.pattern_color[0]  = 0.08f; p.pattern_color[1] = 0.16f; p.pattern_color[2] = 0.28f;
        p.marking_intensity = 0.55f;
        p.fur_style         = 1.0f;
        p.strand_density    = 58.0f;
        p.clump_scale       = 2.8f;
        p.groom_flow_warp   = 0.30f;
        p.rim_fuzz          = 0.65f;
        p.bump_strength     = 0.95f;
        p.flags             = kNaturalAgingFlagEnabled;
        return p;
    }

    /// 3) 猫・犬のファー (流れる細毛並み＋艶ハイライト＋トラ縞/毛色マーキング)
    static ProceduralFurCoatParams cat_dog_pet_fur(float markings = 0.72f) {
        ProceduralFurCoatParams p;
        p.tip_color[0]      = 0.86f; p.tip_color[1] = 0.66f; p.tip_color[2] = 0.42f;
        p.sheen_intensity   = 0.78f;
        p.pattern_color[0]  = 0.14f; p.pattern_color[1] = 0.09f; p.pattern_color[2] = 0.05f;
        p.marking_intensity = std::clamp(markings, 0.0f, 1.0f);
        p.fur_style         = 2.0f;
        p.strand_density    = 86.0f;
        p.clump_scale       = 3.4f;
        p.groom_flow_warp   = 0.85f;
        p.rim_fuzz          = 0.78f;
        p.bump_strength     = 0.92f;
        p.flags             = kNaturalAgingFlagEnabled;
        return p;
    }
};
static_assert(sizeof(ProceduralFurCoatParams) == 80);
static_assert(alignof(ProceduralFurCoatParams) == 16);

} // namespace pictor
