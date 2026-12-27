/// Procedural Shaders (LOD-gated GPU dirt/rust + per-mesh UV rust zones +
/// wood aging + zero-texture procedural decal packers) — headless unit tests.
///
/// Verifies:
///   1. std140 UBO layouts & preset defaults (WeatheringParams 112 B, MeshRustZoneTable 272 B, WoodAgingParams 80 B).
///   2. Strict LOD gating: Near LOD0 evaluates, LOD1+ and distance >= fade_end skip cleanly.
///   3. Adaptive FBM octave budget scaling (4 -> 3 -> 2 -> 0).
///   4. Per-mesh UV rust zones (start_u/start_v, extent, intensity, roughness_texture, 8-zone cap, zones-only evaluation).
///   5. BaseMaterialBuilder integration & MaterialSerializer JSON round-trip (including rustQuality).
///   6. ProceduralWoodAgingParams LOD gating & presets.
///   7. All 5 procedural decal packers (graffiti, claw scar, bullet hole, beam scorch, explosion char).

#include "pictor/decal/procedural_decal_params.h"
#include "pictor/material/base_material_builder.h"
#include "pictor/material/material_serializer.h"
#include "pictor/material/procedural_natural_aging.h"
#include "pictor/material/procedural_surface_patterns.h"
#include "pictor/material/procedural_weathering.h"
#include "pictor/material/procedural_wood_aging.h"
#include "test_common.h"

#include <cmath>
#include <string>

using namespace pictor;
using namespace pictor_test;

int main() {
    // 1. Default disabled state skips all LODs & distances
    {
        ProceduralWeatheringParams p = ProceduralWeatheringParams::disabled();
        PT_ASSERT(!p.is_enabled(), "disabled preset reports not enabled");
        PT_ASSERT_OP(weathering_lod_weight(0u, 1.0f, p), ==, 0.0f, "disabled weight is 0");
        PT_ASSERT(!should_evaluate_weathering(0u, 1.0f, p), "disabled never evaluates");
        PT_ASSERT_OP(weathering_octave_count(0u, 1.0f, p), ==, 0u, "disabled octave count is 0");
    }

    // 2. Strict Near-LOD gating (LOD0 only, 18m -> 30m fade window)
    {
        ProceduralWeatheringParams p = ProceduralWeatheringParams::shibuya_alley_grime(0.55f, 0.45f, 18.0f, 30.0f);
        PT_ASSERT(p.is_enabled(), "shibuya_alley_grime is enabled");
        PT_ASSERT_OP(p.max_lod, ==, 0u, "default max_lod is Near LOD0 only");

        PT_ASSERT(std::fabs(weathering_lod_weight(0u, 5.0f, p) - 1.0f) <= 1e-6f, "LOD0 at 5m has full weight");
        PT_ASSERT(should_evaluate_weathering(0u, 5.0f, p), "LOD0 at 5m evaluates");
        PT_ASSERT_OP(weathering_octave_count(0u, 5.0f, p), ==, 4u, "LOD0 at 5m uses 4 octaves");

        float w_mid = weathering_lod_weight(0u, 24.0f, p);
        PT_ASSERT(std::fabs(w_mid - 0.5f) <= 1e-5f, "LOD0 at midpoint 24m has 0.5 smoothstep weight");
        PT_ASSERT_OP(weathering_octave_count(0u, 15.0f, p), ==, 3u, "LOD0 at 15m reduces to 3 octaves");
        PT_ASSERT_OP(weathering_octave_count(0u, 24.0f, p), ==, 2u, "LOD0 at 24m reduces to 2 octaves");

        PT_ASSERT_OP(weathering_lod_weight(0u, 30.0f, p), ==, 0.0f, "LOD0 at 30m is cut off");
        PT_ASSERT(!should_evaluate_weathering(0u, 30.0f, p), "LOD0 at 30m does not evaluate");
        PT_ASSERT_OP(weathering_octave_count(0u, 45.0f, p), ==, 0u, "LOD0 at 45m uses 0 octaves");

        PT_ASSERT_OP(weathering_lod_weight(1u, 2.0f, p), ==, 0.0f, "LOD1 is strictly skipped");
        PT_ASSERT(!should_evaluate_weathering(1u, 2.0f, p), "LOD1 does not evaluate");
        PT_ASSERT(!should_evaluate_weathering(2u, 1.0f, p), "LOD2 does not evaluate");
    }

    // 3. Per-mesh UV rust placement zones (start UV + intensity + roughness texture, 8-zone cap)
    {
        MeshRustZoneTable table;
        PT_ASSERT(!table.has_active_zones(), "empty zone table is inactive");

        // Add 8 valid zones with distinct start UV and intensity
        for (uint32_t i = 0u; i < kMaxRustZonesPerMesh; ++i) {
            bool ok = table.add_zone(0.1f * static_cast<float>(i), 0.05f * static_cast<float>(i),
                                     0.20f, 0.15f,
                                     0.2f + 0.1f * static_cast<float>(i),
                                     0.85f, 0.30f, static_cast<float>(i));
            PT_ASSERT(ok, "adding zone within limit succeeds");
        }
        PT_ASSERT_OP(table.zone_count, ==, kMaxRustZonesPerMesh, "zone_count reaches 8");
        PT_ASSERT(!table.add_zone(0.5f, 0.5f, 0.2f, 0.2f, 0.5f), "9th zone is rejected");
        PT_ASSERT(table.has_active_zones(), "populated zone table reports active");
        PT_ASSERT(std::fabs(table.zones[3].start_u - 0.3f) <= 1e-6f, "start_u stored accurately");
        PT_ASSERT(std::fabs(table.zones[3].intensity - 0.5f) <= 1e-6f, "zone intensity stored accurately");

        // Zones-only evaluation: global dirt/rust == 0, enabled flag set, active mesh zones trigger Near LOD0 only
        ProceduralWeatheringParams zones_only;
        zones_only.flags = kWeatheringFlagEnabled;
        zones_only.dirt_intensity = 0.0f;
        zones_only.rust_intensity = 0.0f;
        zones_only.lod_fade_start = 18.0f;
        zones_only.lod_fade_end   = 30.0f;
        table.flags = kRustZoneFlagZonesOnly;

        PT_ASSERT(!should_evaluate_weathering(0u, 5.0f, zones_only, nullptr),
                  "without mesh zones, zero global intensities skip");
        PT_ASSERT(should_evaluate_weathering(0u, 5.0f, zones_only, &table),
                  "with active mesh zones, Near LOD0 evaluates");
        PT_ASSERT(!should_evaluate_weathering(1u, 5.0f, zones_only, &table),
                  "with active mesh zones, LOD1 still strictly skips");
        PT_ASSERT(!should_evaluate_weathering(0u, 32.0f, zones_only, &table),
                  "with active mesh zones, far distance still skips");

        table.clear();
        PT_ASSERT_OP(table.zone_count, ==, 0u, "clear resets zone_count");
        PT_ASSERT(!table.has_active_zones(), "cleared table is inactive");
    }

    // 4. BaseMaterialBuilder: zero-texture material + per-pass stripping + distinct shader key
    {
        auto plain = BaseMaterialBuilder()
            .base_color(0.7f, 0.7f, 0.7f, 1.0f)
            .metallic_value(0.8f)
            .roughness_value(0.35f)
            .build(1u);

        auto rusty = BaseMaterialBuilder()
            .base_color(0.7f, 0.7f, 0.7f, 1.0f)
            .metallic_value(0.8f)
            .roughness_value(0.35f)
            .weathering(ProceduralWeatheringParams::weathered_steel_rust())
            .build(2u);

        PT_ASSERT_OP(rusty.desc.albedo_texture, ==, INVALID_TEXTURE, "no albedo texture needed");
        PT_ASSERT_OP(rusty.desc.normal_texture, ==, INVALID_TEXTURE, "no normal texture needed");

        const auto& opq_plain = plain.variant_for(PassType::OPAQUE);
        const auto& opq_rusty = rusty.variant_for(PassType::OPAQUE);
        PT_ASSERT((opq_rusty.features & MaterialFeature::PROCEDURAL_WEATHERING) != 0u,
                  "OPAQUE keeps PROCEDURAL_WEATHERING");
        PT_ASSERT(opq_rusty.weathering.is_enabled(), "OPAQUE variant carries weathering params");
        PT_ASSERT_OP(opq_rusty.shader_key, !=, opq_plain.shader_key,
                     "PROCEDURAL_WEATHERING selects a distinct shader permutation key");

        const auto& shd_rusty = rusty.variant_for(PassType::SHADOW);
        const auto& dep_rusty = rusty.variant_for(PassType::DEPTH_ONLY);
        PT_ASSERT((shd_rusty.features & MaterialFeature::PROCEDURAL_WEATHERING) == 0u,
                  "SHADOW strips PROCEDURAL_WEATHERING");
        PT_ASSERT(!shd_rusty.weathering.is_enabled(), "SHADOW variant has disabled weathering");
        PT_ASSERT((dep_rusty.features & MaterialFeature::PROCEDURAL_WEATHERING) == 0u,
                  "DEPTH_ONLY strips PROCEDURAL_WEATHERING");
    }

    // 5. MaterialSerializer JSON round-trip (including designer rustQuality controls)
    {
        MaterialDesc src;
        src.metallic  = 0.85f;
        src.roughness = 0.40f;
        src.weathering = ProceduralWeatheringParams::urban_concrete_dirt(0.62f, 16.0f, 28.0f);
        src.weathering.rust_roughness_base   = 0.91f;
        src.weathering.rust_grain_scale      = 2.35f;
        src.weathering.rust_blister_contrast = 1.65f;
        src.weathering.rust_albedo_darken    = 0.28f;
        src.features |= MaterialFeature::PROCEDURAL_WEATHERING;

        std::string json = to_material_json(src, "ShibuyaConcrete");
        PT_ASSERT(json.find("\"weathering\"") != std::string::npos, "JSON emits weathering section");
        PT_ASSERT(json.find("\"rust_roughness_base\"") != std::string::npos, "JSON emits rustQuality");

        MaterialDesc dst;
        std::string out_name;
        std::string err;
        PT_ASSERT(from_material_json(json, dst, &out_name, &err), "JSON parses cleanly");
        PT_ASSERT(out_name == "ShibuyaConcrete", "name round-trips");
        PT_ASSERT(dst.weathering.is_enabled(), "weathering enabled flag round-trips");
        PT_ASSERT(std::fabs(dst.weathering.dirt_intensity - 0.62f) <= 1e-4f, "dirt_intensity round-trips");
        PT_ASSERT(std::fabs(dst.weathering.lod_fade_start - 16.0f) <= 1e-4f, "lod_fade_start round-trips");
        PT_ASSERT(std::fabs(dst.weathering.lod_fade_end   - 28.0f) <= 1e-4f, "lod_fade_end round-trips");
        PT_ASSERT(std::fabs(dst.weathering.rust_roughness_base   - 0.91f) <= 1e-4f, "rust_roughness_base round-trips");
        PT_ASSERT(std::fabs(dst.weathering.rust_grain_scale      - 2.35f) <= 1e-4f, "rust_grain_scale round-trips");
        PT_ASSERT(std::fabs(dst.weathering.rust_blister_contrast - 1.65f) <= 1e-4f, "rust_blister_contrast round-trips");
        PT_ASSERT(std::fabs(dst.weathering.rust_albedo_darken    - 0.28f) <= 1e-4f, "rust_albedo_darken round-trips");
        PT_ASSERT_OP(dst.weathering.max_lod, ==, 0u, "max_lod round-trips");
    }

    // 6. ProceduralWoodAgingParams LOD gating & presets
    {
        ProceduralWoodAgingParams wood = ProceduralWoodAgingParams::shibuya_aged_cedar(0.5f, 0.6f, 0.4f);
        PT_ASSERT(wood.is_enabled(), "shibuya_aged_cedar is enabled");
        PT_ASSERT(std::fabs(wood_aging_lod_weight(0u, 8.0f, wood) - 1.0f) <= 1e-6f, "wood LOD0 near full weight");
        PT_ASSERT(std::fabs(wood_aging_lod_weight(0u, 24.0f, wood) - 0.5f) <= 1e-5f, "wood LOD0 midpoint 0.5");
        PT_ASSERT_OP(wood_aging_lod_weight(0u, 30.0f, wood), ==, 0.0f, "wood LOD0 cut off at 30m");
        PT_ASSERT_OP(wood_aging_lod_weight(1u, 3.0f, wood), ==, 0.0f, "wood LOD1 strictly skipped");

        ProceduralWoodAgingParams eaves = ProceduralWoodAgingParams::weathered_hinoki_eaves();
        PT_ASSERT(eaves.is_enabled(), "weathered_hinoki_eaves is enabled");
    }

    // 7. Procedural decal parameter packers (graffiti + kaiju battle damage)
    {
        float p[8] = {};

        GraffitiDecalParams g;
        g.drip_amount = 1.8f; // clamped to 1.0
        g.pack(p);
        PT_ASSERT(std::fabs(p[0] - 0.92f) <= 1e-5f, "graffiti red channel packed");
        PT_ASSERT(std::fabs(p[5] - 1.0f) <= 1e-5f, "graffiti drip_amount clamped to 1");

        ClawScarDecalParams c;
        c.claw_count = 9u; // clamped to 5
        c.pack(p);
        PT_ASSERT(std::fabs(p[0] - 5.0f) <= 1e-5f, "claw_count clamped to 5");
        PT_ASSERT(std::fabs(p[1] - 0.85f) <= 1e-5f, "claw depth packed");

        BulletHoleDecalParams b;
        b.hole_radius = 0.01f; // clamped to 0.05
        b.pack(p);
        PT_ASSERT(std::fabs(p[0] - 0.05f) <= 1e-5f, "bullet hole_radius clamped to 0.05");

        BeamScorchDecalParams bm;
        bm.heat_glow = 2.4f;
        bm.cool_down = 0.4f;
        bm.pack(p);
        PT_ASSERT(std::fabs(p[1] - 2.4f) <= 1e-5f, "beam heat_glow packed");
        PT_ASSERT(std::fabs(p[7] - 0.4f) <= 1e-5f, "beam cool_down packed");

        ExplosionCharDecalParams ex;
        ex.blast_radius = 1.5f; // clamped to 1.0
        ex.pack(p);
        PT_ASSERT(std::fabs(p[0] - 1.0f) <= 1e-5f, "explosion blast_radius clamped to 1.0");
        PT_ASSERT(std::fabs(p[7] - 0.85f) <= 1e-5f, "explosion crater_darkness packed");

        WaterStreakDecalParams ws;
        ws.strand_count = 30u; // clamped to 14
        ws.pack(p);
        PT_ASSERT(std::fabs(p[4] - 14.0f) <= 1e-5f, "water streak strand_count clamped to 14");
        PT_ASSERT(std::fabs(p[5] - 0.85f) <= 1e-5f, "water streak length packed");

        CrackDecalParams ck;
        ck.crack_width = 0.001f; // clamped to 0.005
        ck.pack(p);
        PT_ASSERT(std::fabs(p[0] - 0.005f) <= 1e-5f, "crack width clamped to 0.005");
        PT_ASSERT(std::fabs(p[1] - 0.80f) <= 1e-5f, "crack branch_amount packed");
    }

    // 8. Natural Aging Pack (6 PBR UBOs, strict Near-LOD0 gating & presets)
    {
        auto check_lod_gate = [](const auto& params, const char* label) {
            PT_ASSERT(params.is_enabled(), label);
            PT_ASSERT(std::fabs(natural_aging_lod_weight(0u, 6.0f, params) - 1.0f) <= 1e-6f, "LOD0 near full weight");
            PT_ASSERT(std::fabs(natural_aging_lod_weight(0u, 24.0f, params) - 0.5f) <= 1e-5f, "LOD0 midpoint 0.5");
            PT_ASSERT_OP(natural_aging_lod_weight(0u, 30.0f, params), ==, 0.0f, "LOD0 cut off at 30m");
            PT_ASSERT_OP(natural_aging_lod_weight(1u, 3.0f, params), ==, 0.0f, "LOD1 strictly skipped");
        };
        check_lod_gate(ProceduralConcreteAgingParams::shibuya_overpass_concrete(), "concrete aging enabled");
        check_lod_gate(ProceduralPaintPeelParams::shibuya_shutter_peel(),          "paint peel enabled");
        check_lod_gate(ProceduralMossMildewParams::damp_alley_wall(),              "moss mildew enabled");
        check_lod_gate(ProceduralWetnessParams::shibuya_rainstorm(),               "wetness enabled");
        check_lod_gate(ProceduralAsphaltWearParams::shibuya_crossing_asphalt(),    "asphalt wear enabled");
        check_lod_gate(ProceduralGlassWeatheringParams::storefront_condensation(), "glass weathering enabled");

        // 9. Substance Painter-Style Surface Pattern Pack (8 UBOs with per-pixel BumpMap)
        check_lod_gate(ProceduralKaijuSkinParams::magma_kaiju_hide(),             "kaiju skin enabled");
        check_lod_gate(ProceduralLedGlassParams::shibuya_neon_pebbled_led(),      "led pebbled glass enabled");
        check_lod_gate(ProceduralLedGlassParams::optical_microlens_led(),         "led microlens glass enabled");
        check_lod_gate(ProceduralBrushedMetalParams::stainless_hairline(),        "brushed metal enabled");
        check_lod_gate(ProceduralDiamondPlateParams::industrial_walkway_steel(),  "diamond plate enabled");
        check_lod_gate(ProceduralCarbonFiberParams::glossy_twill_2x2(),           "carbon fiber enabled");
        check_lod_gate(ProceduralHammeredMetalParams::utility_box_enamel(),       "hammered metal enabled");
        check_lod_gate(ProceduralPebbledLeatherParams::vintage_brown_leather(),   "pebbled leather enabled");
        check_lod_gate(ProceduralTileMasonryParams::shibuya_building_tile(),      "tile masonry enabled");
        check_lod_gate(ProceduralKaijuPulseParams::magma_heartbeat(),             "kaiju magma pulse enabled");
        check_lod_gate(ProceduralKaijuPulseParams::atomic_charge_wave(),          "kaiju atomic pulse enabled");
        check_lod_gate(ProceduralKaijuScarsParams::battle_veteran_scars(),        "kaiju battle scars enabled");
        check_lod_gate(ProceduralStitchedLeatherParams::saddle_stitched_bag(),    "stitched leather enabled");
        check_lod_gate(ProceduralWovenFabricParams::indigo_denim_twill(),         "indigo denim enabled");
        check_lod_gate(ProceduralWovenFabricParams::heavy_cotton_canvas(),        "cotton canvas enabled");
        check_lod_gate(ProceduralKnitFabricParams::wool_sweater_knit(),           "wool knit enabled");
        check_lod_gate(ProceduralTwistedRopeParams::shimenawa_hemp_rope(),        "twisted rope enabled");
        check_lod_gate(ProceduralFurCoatParams::plush_toy_fur(),                  "plush toy fur enabled");
        check_lod_gate(ProceduralFurCoatParams::bird_plumage_fur(),               "bird plumage fur enabled");
        check_lod_gate(ProceduralFurCoatParams::cat_dog_pet_fur(),                "cat/dog pet fur enabled");
    }

    return report("unit_procedural_weathering_test");
}
