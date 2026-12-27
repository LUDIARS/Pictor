#pragma once

/// Pure C++ parameter packers for Pictor's zero-texture procedural decal shaders:
///   - shaders/decal/procedural_graffiti.frag       (落書き)
///   - shaders/decal/procedural_claw_scar.frag      (怪獣の爪痕・裂傷)
///   - shaders/decal/procedural_bullet_hole.frag    (弾痕)
///   - shaders/decal/procedural_beam_scorch.frag    (ビーム焼け)
///   - shaders/decal/procedural_explosion_char.frag (爆発の焦げ)
///
/// Each packer writes directly into `float out[8]` (= `DecalDescriptor::params`)
/// so hosts can use them without Vulkan headers or decal textures.

#include <algorithm>
#include <cstdint>

namespace pictor {

struct GraffitiDecalParams {
    float paint_color[3] = {0.92f, 0.16f, 0.24f};
    float seed           = 1.0f;
    float accent_hue     = 0.35f;
    float drip_amount    = 0.55f;
    float wear_amount    = 0.20f;
    float mist_amount    = 0.45f;

    void pack(float out[8]) const {
        out[0] = paint_color[0];
        out[1] = paint_color[1];
        out[2] = paint_color[2];
        out[3] = seed;
        out[4] = accent_hue;
        out[5] = std::clamp(drip_amount, 0.0f, 1.0f);
        out[6] = std::clamp(wear_amount, 0.0f, 1.0f);
        out[7] = std::clamp(mist_amount, 0.0f, 1.0f);
    }
};

struct ClawScarDecalParams {
    uint32_t claw_count  = 3u;     // [2..5]
    float    depth       = 0.85f;  // [0.1..1.0]
    float    curvature   = 0.35f;  // [-1..1]
    float    seed        = 1.0f;
    float    rim_color[3] = {0.32f, 0.30f, 0.27f};
    float    chip_spread = 0.55f;  // [0..1]

    void pack(float out[8]) const {
        out[0] = static_cast<float>(std::clamp(claw_count, 2u, 5u));
        out[1] = std::clamp(depth, 0.1f, 1.0f);
        out[2] = std::clamp(curvature, -1.0f, 1.0f);
        out[3] = seed;
        out[4] = rim_color[0];
        out[5] = rim_color[1];
        out[6] = rim_color[2];
        out[7] = std::clamp(chip_spread, 0.0f, 1.0f);
    }
};

struct BulletHoleDecalParams {
    float hole_radius   = 0.18f;  // [0.05..0.45]
    float crack_amount  = 0.80f;  // [0..1]
    float soot_amount   = 0.65f;  // [0..1]
    float seed          = 1.0f;
    float chip_color[3] = {0.36f, 0.34f, 0.31f};
    float metal_rim     = 0.25f;  // [0..1] 0=concrete, 1=curled steel

    void pack(float out[8]) const {
        out[0] = std::clamp(hole_radius, 0.05f, 0.45f);
        out[1] = std::clamp(crack_amount, 0.0f, 1.0f);
        out[2] = std::clamp(soot_amount,  0.0f, 1.0f);
        out[3] = seed;
        out[4] = chip_color[0];
        out[5] = chip_color[1];
        out[6] = chip_color[2];
        out[7] = std::clamp(metal_rim, 0.0f, 1.0f);
    }
};

struct BeamScorchDecalParams {
    float trail_width    = 0.22f; // [0.05..0.55]
    float heat_glow      = 1.60f; // [0..3] HDR emissive multiplier
    float char_spread    = 0.70f; // [0.05..1.0]
    float seed           = 1.0f;
    float ember_color[3] = {1.0f, 0.36f, 0.06f};
    float cool_down      = 0.25f; // [0=molten .. 1=fully cooled]

    void pack(float out[8]) const {
        out[0] = std::clamp(trail_width, 0.05f, 0.55f);
        out[1] = std::max(heat_glow, 0.0f);
        out[2] = std::clamp(char_spread, 0.05f, 1.0f);
        out[3] = seed;
        out[4] = ember_color[0];
        out[5] = ember_color[1];
        out[6] = ember_color[2];
        out[7] = std::clamp(cool_down, 0.0f, 1.0f);
    }
};

struct ExplosionCharDecalParams {
    float blast_radius    = 0.85f; // [0.2..1.0]
    float ray_sharpness   = 0.70f; // [0..1]
    float ember_intensity = 0.40f; // [0..2]
    float seed            = 1.0f;
    float ash_tint[3]     = {0.14f, 0.13f, 0.12f};
    float crater_darkness = 0.85f; // [0..1]

    void pack(float out[8]) const {
        out[0] = std::clamp(blast_radius, 0.2f, 1.0f);
        out[1] = std::clamp(ray_sharpness, 0.0f, 1.0f);
        out[2] = std::max(ember_intensity, 0.0f);
        out[3] = seed;
        out[4] = ash_tint[0];
        out[5] = ash_tint[1];
        out[6] = ash_tint[2];
        out[7] = std::clamp(crater_darkness, 0.0f, 1.0f);
    }
};

struct WaterStreakDecalParams {
    float    stain_color[3] = {0.055f, 0.050f, 0.042f};
    float    seed           = 1.0f;
    uint32_t strand_count   = 8u;    // [3..14]
    float    streak_length  = 0.85f; // [0.2..1.0]
    float    oily_sheen     = 0.30f; // [0..1]
    float    grime_density  = 0.82f; // [0.05..1.0]

    void pack(float out[8]) const {
        out[0] = stain_color[0];
        out[1] = stain_color[1];
        out[2] = stain_color[2];
        out[3] = seed;
        out[4] = static_cast<float>(std::clamp(strand_count, 3u, 14u));
        out[5] = std::clamp(streak_length, 0.2f, 1.0f);
        out[6] = std::clamp(oily_sheen, 0.0f, 1.0f);
        out[7] = std::clamp(grime_density, 0.05f, 1.0f);
    }
};

struct CrackDecalParams {
    float crack_width    = 0.018f; // [0.005..0.06]
    float branch_amount  = 0.80f;  // [0..1]
    float chip_spread    = 0.62f;  // [0..1]
    float seed           = 1.0f;
    float chip_color[3]  = {0.42f, 0.40f, 0.37f};
    float depth_darkness = 0.90f;  // [0..1]

    void pack(float out[8]) const {
        out[0] = std::clamp(crack_width, 0.005f, 0.06f);
        out[1] = std::clamp(branch_amount, 0.0f, 1.0f);
        out[2] = std::clamp(chip_spread, 0.0f, 1.0f);
        out[3] = seed;
        out[4] = chip_color[0];
        out[5] = chip_color[1];
        out[6] = chip_color[2];
        out[7] = std::clamp(depth_darkness, 0.0f, 1.0f);
    }
};

} // namespace pictor
