#pragma once

#include "pictor/material/procedural_weathering.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace pictor {

// ============================================================
// Procedural Wood Aging Parameters (Zero-Texture GPU, LOD-Gated)
// ============================================================
// shaders/procedural_wood_aging.glsl の WoodAgingParams (set=1, binding=6, std140 = 80 B) と 1:1 一致。

inline constexpr uint32_t kWoodAgingFlagEnabled = 1u << 0;

struct alignas(16) ProceduralWoodAgingParams {
    // vec4 silverColorIntensity
    float silver_color[3] = {0.42f, 0.41f, 0.38f};
    float silvering       = 0.0f; // [0..1] sun-bleached graying

    // vec4 rotColorIntensity
    float rot_color[3] = {0.06f, 0.075f, 0.045f};
    float moisture_rot = 0.0f; // [0..1] damp base rot / moss

    // vec4 grainCrackParams
    float grain_scale     = 1.20f;
    float ring_stretch    = 2.60f;
    float crack_intensity = 0.0f; // [0..1] vertical drying checks/splits
    float peel_intensity  = 0.0f; // [0..1] peeling lacquer/paint flakes

    // vec4 lodParams
    float lod_fade_start = 18.0f;
    float lod_fade_end   = 30.0f;
    float rot_height     = 0.90f; // (m) ground moisture reach
    float bump_strength  = 0.30f;

    // uvec4 lodControl
    uint32_t current_lod = 0u;
    uint32_t max_lod     = 0u; // 0 = Near LOD only
    uint32_t max_octaves = 4u;
    uint32_t flags       = 0u;

    bool is_enabled() const {
        return (flags & kWoodAgingFlagEnabled) != 0u
            && (silvering > 0.0f || moisture_rot > 0.0f || crack_intensity > 0.0f || peel_intensity > 0.0f);
    }

    static ProceduralWoodAgingParams shibuya_aged_cedar(float silver = 0.48f, float crack = 0.55f, float rot = 0.35f) {
        ProceduralWoodAgingParams p;
        p.silvering       = std::clamp(silver, 0.0f, 1.0f);
        p.crack_intensity = std::clamp(crack,  0.0f, 1.0f);
        p.moisture_rot    = std::clamp(rot,    0.0f, 1.0f);
        p.peel_intensity  = 0.25f;
        p.flags           = kWoodAgingFlagEnabled;
        return p;
    }

    static ProceduralWoodAgingParams weathered_hinoki_eaves(float silver = 0.62f, float peel = 0.45f) {
        ProceduralWoodAgingParams p;
        p.silvering       = std::clamp(silver, 0.0f, 1.0f);
        p.peel_intensity  = std::clamp(peel,   0.0f, 1.0f);
        p.crack_intensity = 0.35f;
        p.moisture_rot    = 0.15f;
        p.flags           = kWoodAgingFlagEnabled;
        return p;
    }
};

static_assert(sizeof(ProceduralWoodAgingParams) == 80,
              "ProceduralWoodAgingParams must match std140 WoodAgingParams UBO (80 bytes)");
static_assert(alignof(ProceduralWoodAgingParams) == 16);

inline float wood_aging_lod_weight(uint32_t lod_level,
                                   float    camera_distance,
                                   const ProceduralWoodAgingParams& params) {
    if (!params.is_enabled() || lod_level > params.max_lod) return 0.0f;
    const float fs = std::max(params.lod_fade_start, 0.0f);
    const float fe = std::max(params.lod_fade_end, fs + 0.001f);
    if (camera_distance >= fe) return 0.0f;
    const float w = 1.0f - weathering_smoothstep(fs, fe, camera_distance);
    return (w <= 0.001f) ? 0.0f : w;
}

} // namespace pictor
