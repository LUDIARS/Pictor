// Pictor — PBR Fragment Shader (共有本体)
// Cook-Torrance BRDF with metallic-roughness workflow.
// Supports: albedo, normal, metallic-roughness, AO, emissive maps.
// Supports: CSM shadow mapping with PCF/PCSS soft shadows.
//
// エントリは薄いラッパから include される:
//   pbr.frag               — 従来どおり (GI 無し、 既存ホスト非破壊)
//   pbr_gi.frag            — PICTOR_GI define 付き。 probe grid の間接光 (gi.glsl、
//                            set 2 binding 2/3) を ambient 項へ加算する opt-in 経路
//                            (spec/feature/gi-bake-realtime-design.md §2.5)。
//   pbr_weathering.frag    — PICTOR_WEATHERING define 付き。 GPU 雲状ノイズの近景 LOD 限定
//                            汚れ・サビ (procedural_weathering.glsl、 set 1 binding 6)。
//   pbr_gi_weathering.frag — PICTOR_GI + PICTOR_WEATHERING 併用経路。
// #version / #extension はラッパ側が宣言する。

#include "common.glsl"
#include "shadow.glsl"
#ifdef PICTOR_GI
#include "gi.glsl"
#endif
#ifdef PICTOR_WEATHERING
#include "procedural_weathering.glsl"
#endif
#ifdef PICTOR_WOOD_AGING
#include "procedural_wood_aging.glsl"
#endif
#ifdef PICTOR_CONCRETE_AGING
#include "procedural_concrete_aging.glsl"
#endif
#ifdef PICTOR_PAINT_PEEL
#include "procedural_paint_peel.glsl"
#endif
#ifdef PICTOR_MOSS_MILDEW
#include "procedural_moss_mildew.glsl"
#endif
#ifdef PICTOR_WETNESS
#include "procedural_wetness.glsl"
#endif
#ifdef PICTOR_ASPHALT_WEAR
#include "procedural_asphalt_wear.glsl"
#endif
#ifdef PICTOR_GLASS_WEATHERING
#include "procedural_glass_weathering.glsl"
#endif
#ifdef PICTOR_KAIJU_SKIN
#include "procedural_kaiju_skin.glsl"
#endif
#ifdef PICTOR_LED_GLASS
#include "procedural_led_glass.glsl"
#endif
#ifdef PICTOR_BRUSHED_METAL
#include "procedural_brushed_metal.glsl"
#endif
#ifdef PICTOR_DIAMOND_PLATE
#include "procedural_diamond_plate.glsl"
#endif
#ifdef PICTOR_CARBON_FIBER
#include "procedural_carbon_fiber.glsl"
#endif
#ifdef PICTOR_HAMMERED_METAL
#include "procedural_hammered_metal.glsl"
#endif
#ifdef PICTOR_PEBBLED_LEATHER
#include "procedural_pebbled_leather.glsl"
#endif
#ifdef PICTOR_TILE_MASONRY
#include "procedural_tile_masonry.glsl"
#endif
#ifdef PICTOR_KAIJU_LAYERED
#include "procedural_kaiju_skin.glsl"
#include "procedural_kaiju_scars.glsl"
#include "procedural_kaiju_pulse.glsl"
#endif
#ifdef PICTOR_STITCHED_LEATHER
#include "procedural_stitched_leather.glsl"
#endif
#ifdef PICTOR_WOVEN_FABRIC
#include "procedural_woven_fabric.glsl"
#endif
#ifdef PICTOR_KNIT_FABRIC
#include "procedural_knit_fabric.glsl"
#endif
#ifdef PICTOR_TWISTED_ROPE
#include "procedural_twisted_rope.glsl"
#endif
#ifdef PICTOR_FUR_COAT
#include "procedural_fur_coat.glsl"
#endif

// ============================================================
// Fragment Input
// ============================================================

layout(location = 0) in vec3 fragWorldPos;
layout(location = 1) in vec2 fragTexCoord;
layout(location = 2) in vec3 fragNormal;
layout(location = 3) in vec3 fragTangent;
layout(location = 4) in vec3 fragBitangent;

// ============================================================
// Material Textures (set = 1)
// ============================================================

layout(set = 1, binding = 0) uniform sampler2D albedoMap;
layout(set = 1, binding = 1) uniform sampler2D normalMap;
layout(set = 1, binding = 2) uniform sampler2D metallicRoughnessMap; // G = roughness, B = metallic
layout(set = 1, binding = 3) uniform sampler2D aoMap;
layout(set = 1, binding = 4) uniform sampler2D emissiveMap;

// ============================================================
// Material Parameters (set = 1, binding = 5)
// ============================================================

layout(set = 1, binding = 5) uniform MaterialParams {
    vec4  baseColorFactor;     // linear-space RGBA multiplier
    float metallicFactor;
    float roughnessFactor;
    float aoStrength;
    float emissiveStrength;
    vec4  emissiveFactor;      // RGB emissive multiplier
    uint  receiveShadow;       // 1 = sample shadow map, 0 = skip
    uint  matPad0, matPad1, matPad2;
};

// ============================================================
// Output
// ============================================================

layout(location = 0) out vec4 outColor;

// ============================================================
// GGX / Cook-Torrance BRDF
// ============================================================

// GGX Normal Distribution Function
float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a  = roughness * roughness;
    float a2 = a * a;
    float NdotH  = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;

    float denom = NdotH2 * (a2 - 1.0) + 1.0;
    return a2 / (PI * denom * denom + EPSILON);
}

// Smith's geometry function (Schlick-GGX)
float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / (NdotV * (1.0 - k) + k + EPSILON);
}

// Smith's method for combined geometry obstruction
float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    float NdotV = max(dot(N, V), 0.0);
    float NdotL = max(dot(N, L), 0.0);
    return geometrySchlickGGX(NdotV, roughness) *
           geometrySchlickGGX(NdotL, roughness);
}

// ============================================================
// Lighting Calculation
// ============================================================

vec3 evaluateBRDF(vec3 N, vec3 V, vec3 L, vec3 radiance,
                  vec3 albedo, float metallic, float roughness) {
    vec3 H = normalize(V + L);

    // Dielectric F0 = 0.04, metallic F0 = albedo
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    // Cook-Torrance specular
    float D = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3  F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.0);

    vec3 numerator  = D * G * F;
    float denominator = 4.0 * NdotV * NdotL + EPSILON;
    vec3 specular = numerator / denominator;

    // Energy conservation: diffuse is reduced by specular reflection
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);

    // Lambertian diffuse
    vec3 diffuse = kD * albedo * INV_PI;

    return (diffuse + specular) * radiance * NdotL;
}

void main() {
    // Sample material textures
    vec4 albedoSample = texture(albedoMap, fragTexCoord);
    vec3 albedo       = srgbToLinear(albedoSample.rgb) * baseColorFactor.rgb;
    float alpha       = albedoSample.a * baseColorFactor.a;

    vec2 mr       = texture(metallicRoughnessMap, fragTexCoord).gb;
    float metallic  = mr.y * metallicFactor;
    float roughness = mr.x * roughnessFactor;
    roughness = clamp(roughness, 0.04, 1.0);

    float ao       = mix(1.0, texture(aoMap, fragTexCoord).r, aoStrength);
    vec3 emissive  = srgbToLinear(texture(emissiveMap, fragTexCoord).rgb)
                     * emissiveFactor.rgb * emissiveStrength;

    // Reconstruct TBN normal
    vec3 N = fragNormal;
    vec3 T = fragTangent;
    vec3 B = fragBitangent;
    vec3 mapN = texture(normalMap, fragTexCoord).rgb * 2.0 - 1.0;
    N = perturbNormal(normalize(N), normalize(T), normalize(B), mapN);

#ifdef PICTOR_WEATHERING
    // Near-LOD procedural dirt & rust + per-mesh UV rust zones (pure GPU cloud FBM, zero textures)
    applyProceduralWeathering(fragWorldPos, fragTexCoord, cameraPosition.xyz,
                              albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_WOOD_AGING
    // Near-LOD procedural wood aging (silvering, cracks, rot, peeling; zero textures)
    applyProceduralWoodAging(fragWorldPos, fragTexCoord, cameraPosition.xyz,
                             albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_CONCRETE_AGING
    applyProceduralConcreteAging(fragWorldPos, fragTexCoord, cameraPosition.xyz,
                                 albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_PAINT_PEEL
    applyProceduralPaintPeel(fragWorldPos, fragTexCoord, cameraPosition.xyz,
                             albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_MOSS_MILDEW
    applyProceduralMossMildew(fragWorldPos, fragTexCoord, cameraPosition.xyz,
                              albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_WETNESS
    applyProceduralWetness(fragWorldPos, fragTexCoord, cameraPosition.xyz, time,
                           albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_ASPHALT_WEAR
    applyProceduralAsphaltWear(fragWorldPos, fragTexCoord, cameraPosition.xyz,
                               albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_GLASS_WEATHERING
    applyProceduralGlassWeathering(fragWorldPos, fragTexCoord, cameraPosition.xyz,
                                   albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_KAIJU_SKIN
    applyProceduralKaijuSkin(fragWorldPos, fragTexCoord, cameraPosition.xyz, time, T, B,
                             albedo, metallic, roughness, ao, emissive, N);
#endif
#ifdef PICTOR_LED_GLASS
    applyProceduralLedGlass(fragWorldPos, fragTexCoord, cameraPosition.xyz, time, T, B,
                            albedo, metallic, roughness, ao, emissive, N);
#endif
#ifdef PICTOR_BRUSHED_METAL
    applyProceduralBrushedMetal(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                                albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_DIAMOND_PLATE
    applyProceduralDiamondPlate(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                                albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_CARBON_FIBER
    applyProceduralCarbonFiber(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                               albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_HAMMERED_METAL
    applyProceduralHammeredMetal(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                                 albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_PEBBLED_LEATHER
    applyProceduralPebbledLeather(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                                  albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_TILE_MASONRY
    applyProceduralTileMasonry(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                               albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_KAIJU_LAYERED
    {
        float kaijuCrevice = 0.0;
        float kaijuWound   = 0.0;
        // Layer 1: Armored hide scales + micro-wrinkle BumpMap
        applyProceduralKaijuHideLayer(fragWorldPos, fragTexCoord, cameraPosition.xyz, time, T, B,
                                      albedo, metallic, roughness, ao, emissive, N, kaijuCrevice);
        // Layer 2: Battle scars, chipped scales + carved slash BumpMap
        applyProceduralKaijuScarsLayer(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                                       albedo, metallic, roughness, ao, N, kaijuWound);
        // Layer 3: Pulsing bio-luminescence & traveling charge wave leaking through crevices + fresh wounds
        applyProceduralKaijuPulseLayer(fragWorldPos, fragTexCoord, cameraPosition.xyz, time,
                                       kaijuCrevice, kaijuWound, albedo, emissive);
    }
#endif
#ifdef PICTOR_STITCHED_LEATHER
    applyProceduralStitchedLeather(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                                   albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_WOVEN_FABRIC
    applyProceduralWovenFabric(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                               albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_KNIT_FABRIC
    applyProceduralKnitFabric(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                              albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_TWISTED_ROPE
    applyProceduralTwistedRope(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                               albedo, metallic, roughness, ao, N);
#endif
#ifdef PICTOR_FUR_COAT
    applyProceduralFurCoat(fragWorldPos, fragTexCoord, cameraPosition.xyz, T, B,
                           albedo, metallic, roughness, ao, N);
#endif

    vec3 V = normalize(cameraPosition.xyz - fragWorldPos);

    // ---- Compute view-space depth for cascade selection ----
    vec4 viewPos = view * vec4(fragWorldPos, 1.0);
    float viewDepth = -viewPos.z; // positive depth toward camera

    // ---- Compute shadow factor ----
    float shadow = 1.0;
    if (receiveShadow != 0u) {
        vec3 sunDir = normalize(sun.direction.xyz);
        shadow = sampleShadow(fragWorldPos, viewDepth, N, sunDir);
    }

    // ---- Accumulate lighting ----
    vec3 Lo = vec3(0.0);

    // Directional light (sun) — modulated by shadow
    {
        vec3 L = normalize(sun.direction.xyz);
        vec3 radiance = sun.color.rgb * sun.color.a;
        Lo += evaluateBRDF(N, V, L, radiance, albedo, metallic, roughness) * shadow;
    }

    // Point lights (no shadow mapping for point lights currently)
    for (uint i = 0; i < activePointLights; i++) {
        vec3 lightVec = pointLights[i].position.xyz - fragWorldPos;
        float dist    = length(lightVec);
        vec3 L        = lightVec / dist;

        float atten   = attenuatePoint(dist, pointLights[i].position.w);
        vec3 radiance = pointLights[i].color.rgb * pointLights[i].color.a * atten;

        Lo += evaluateBRDF(N, V, L, radiance, albedo, metallic, roughness);
    }

    // Ambient (simplified IBL substitute) — not affected by directional shadow
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 kS = fresnelSchlickRoughness(max(dot(N, V), 0.0), F0, roughness);
    vec3 kD = (1.0 - kS) * (1.0 - metallic);
#ifdef PICTOR_GI
    // probe grid の間接光 (空 + バウンス) を定数 ambient に加算し、
    // 環境反射 (reflection probe、 roughness → mip LOD) をスペキュラ項へ。
    // AO は間接光にのみ効かせる (直接光は shadow が受け持つ)。
    vec3 giIrradiance = sampleGIIrradiance(fragWorldPos, N);
    vec3 giSpecular   = sampleGIEnvSpecular(reflect(-V, N), roughness);
    vec3 ambient = (kD * albedo)
                     * (ambientColor.rgb * ambientColor.a + giIrradiance) * ao
                 + kS * (ambientColor.rgb * ambientColor.a * 0.03
                         + giSpecular) * ao;
#else
    vec3 ambient = (kD * albedo + kS * 0.03) * ambientColor.rgb * ambientColor.a * ao;
#endif

    vec3 color = ambient + Lo + emissive;

    // Tone mapping and gamma correction
    color = toneMapACES(color);
    color = linearToSrgb(color);

    outColor = vec4(color, alpha);
}
