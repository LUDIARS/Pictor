// Pictor — Procedural Dirt & Rust Weathering Shader (GPU Cloud FBM, Zero Textures, LOD-Gated)
// テクスチャを生成・サンプリングせず、3D ワールド空間 + メッシュ単位 UV 配置ゾーンの
// 雲状 FBM ノイズを GPU ALU のみで評価して汚れ (dirt) とサビ (rust) を付与する。
//
// LOD 設計 (近景のみ描画):
//   1. オブジェクト LOD ゲート: lodControl.x (currentLod) > lodControl.y (maxLod, 既定 0) なら即 return。
//   2. 距離フェードゲート: カメラ距離 >= lodParams.y (lodFadeEnd, 既定 30m) なら即 return (ノイズ計算 0 回)。
//   3. 距離適応オクターブ: 近距離で最大 4 octave、フェード帯に向けて 3 → 2 octave へ段階縮退。
//
// メッシュ単位サビ配置 (set = 1, binding = 7, MeshRustZones UBO):
//   各ゾーンは開始UV (uvStart)・広がり幅 (uvExtent)・サビ度合い (intensity)・
//   サビのザラつき質感 (roughnessTexture)・境界にじみ (spreadSoftness)・シードを持ち、
//   Ergo デザイナツールからメッシュごとに複数箇所のサビを配置・調整できる。

#ifndef PICTOR_PROCEDURAL_WEATHERING_GLSL
#define PICTOR_PROCEDURAL_WEATHERING_GLSL

#include "procedural_noise.glsl"

// ============================================================
// Global / Material Weathering UBO (set = 1, binding = 6, std140 = 112 B)
// C++ 側の pictor::ProceduralWeatheringParams (alignas(16), 112 B) と 1:1 一致。
// ============================================================

layout(set = 1, binding = 6) uniform WeatheringParams {
    vec4  dirtColorIntensity;      // rgb = linear dirt albedo,        a = dirt intensity [0..1]
    vec4  rustColorCoreIntensity;  // rgb = linear deep rust core,     a = rust intensity [0..1]
    vec4  rustColorEdgeMetal;      // rgb = linear bright ochre edge,  a = metallic affinity [0..1]
    vec4  scaleWarp;               // x = worldScale, y = dirtStreakY, z = cloudWarp, w = bumpStrength
    vec4  lodParams;               // x = lodFadeStart (m), y = lodFadeEnd (m), z = cavityUpBias, w = groundSplashHeight (m)
    vec4  rustQuality;             // x = rustRoughnessBase [0.5..1.0], y = rustGrainScale [0.5..4.0], z = rustBlisterContrast [0.5..2.0], w = rustAlbedoDarken [0..1]
    uvec4 lodControl;              // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// ============================================================
// Per-Mesh Rust Placement Zones UBO (set = 1, binding = 7, std140 = 272 B)
// C++ 側の pictor::MeshRustZoneTable (alignas(16), 272 B) と 1:1 一致。
// ============================================================

const uint PICTOR_MAX_RUST_ZONES = 8u;

struct RustZoneGPU {
    vec4 uvBounds;     // xy = startUV (開始UV), zw = extentUV (広がり幅)
    vec4 zoneParams;   // x = intensity [0..1], y = roughnessTexture [0..1], z = spreadSoftness [0..1], w = seedOffset
};

layout(set = 1, binding = 7) uniform MeshRustZones {
    uvec4       zoneHeader;                        // x = zoneCount [0..8], y = meshIdHash, z = flags (bit0=zonesOnly), w = pad
    RustZoneGPU zones[PICTOR_MAX_RUST_ZONES];
};

// Evaluate per-mesh UV-anchored rust zones starting at each zone's startUV.
void evaluateMeshRustZones(
    vec2  uv,
    vec3  worldPos,
    float baseScale,
    vec3  warpVec,
    int   octaves,
    out float outZoneMask,
    out float outZoneRoughness,
    out float outZoneField
) {
    outZoneMask      = 0.0;
    outZoneRoughness = 0.0;
    outZoneField     = 0.0;

    uint count = min(zoneHeader.x, PICTOR_MAX_RUST_ZONES);
    if (count == 0u) return;

    float accumWeight = 0.0;
    for (uint i = 0u; i < count; ++i) {
        vec2 startUV  = zones[i].uvBounds.xy;
        vec2 extentUV = max(zones[i].uvBounds.zw, vec2(0.01));
        float zInt    = clamp(zones[i].zoneParams.x, 0.0, 1.0);
        if (zInt <= 0.0001) continue;

        float zRough  = clamp(zones[i].zoneParams.y, 0.0, 1.0);
        float zSoft   = clamp(zones[i].zoneParams.z, 0.02, 1.0);
        float zSeed   = zones[i].zoneParams.w;

        // Relative coordinates anchored at startUV: [0, 1]^2 covers [startUV, startUV + extentUV]
        vec2 rel = (uv - startUV) / extentUV;
        // Quick bounding reject with margin for cloud-noise bleed
        if (rel.x < -0.5 || rel.x > 1.5 || rel.y < -0.5 || rel.y > 1.5) continue;

        // Box distance inside [0, 1]^2 (0 inside, >0 outside)
        vec2 dBox = max(max(-rel, rel - vec2(1.0)), vec2(0.0));
        float distOutside = length(dBox);

        // Multi-scale cloud FBM warps the zone boundary organically (zero textures)
        vec3 pZone = worldPos * (baseScale * 1.45) + warpVec * 0.75 + vec3(zSeed * 13.7, zSeed * 7.3, zSeed * 19.1);
        float cloud = procCloudFbm3D(pZone, octaves);
        float finePits = procValueNoise3D(pZone * 4.8);
        float edgeNoise = (cloud - 0.5) * (0.95 * zSoft) + (finePits - 0.5) * (0.28 * zSoft);

        float shapeMask = 1.0 - smoothstep(0.0, max(zSoft, 0.08), distOutside + edgeNoise);
        float localRust = shapeMask * smoothstep(0.24, 0.74, cloud * 0.8 + finePits * 0.2 + 0.24 * zInt) * zInt;

        if (localRust > outZoneMask) {
            outZoneMask  = localRust;
            outZoneField = mix(cloud, finePits, 0.30);
        }
        outZoneRoughness += zRough * localRust;
        accumWeight      += localRust;
    }

    if (accumWeight > 1e-4) {
        outZoneRoughness /= accumWeight;
    }
}

// ============================================================
// LOD-Gated Procedural Dirt & Rust Entry Point
// ============================================================

void applyProceduralWeathering(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  N
) {
    // 1. Strict enable & discrete LOD gate (Near LOD only by default: maxLod == 0)
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float dirtInt = dirtColorIntensity.a;
    float rustInt = rustColorCoreIntensity.a;
    uint  zCount  = min(zoneHeader.x, PICTOR_MAX_RUST_ZONES);
    if (dirtInt <= 0.0001 && rustInt <= 0.0001 && zCount == 0u) return;

    // 2. Distance cutoff gate: early-out with zero noise cost beyond lodFadeEnd
    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    // 3. Adaptive octave budget as distance approaches the fade boundary
    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = maxOct;
    if (distRatio > 0.65) {
        octaves = min(maxOct, 2);
    } else if (distRatio > 0.35) {
        octaves = min(maxOct, 3);
    }

    float baseScale = max(scaleWarp.x, 0.05);
    float streakY   = max(scaleWarp.y, 0.05);
    float warpAmp   = max(scaleWarp.z, 0.0);
    float bumpAmp   = max(scaleWarp.w, 0.0);

    // Base 3D domain-warped cloud noise
    vec3 pBase = worldPos * baseScale;
    float cloudBase = procCloudFbm3D(pBase, octaves);
    vec3 warpVec = vec3(
        cloudBase - 0.5,
        procValueNoise3D(pBase * 1.37 + vec3(5.2, 1.3, 9.7)) - 0.5,
        procValueNoise3D(pBase * 1.37 + vec3(13.4, 7.1, 2.9)) - 0.5
    ) * warpAmp;

    float heightForBump = 0.0;

    // ---- Dirt / Urban Grime ----
    if (dirtInt > 0.0001) {
        vec3 pDirt = vec3(worldPos.x * baseScale, worldPos.y * streakY, worldPos.z * baseScale) + warpVec;
        float dirtCloud = procCloudFbm3D(pDirt, octaves);

        float upFactor    = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
        float cavityBoost = mix(1.0, 0.65 + 0.55 * upFactor, clamp(lodParams.z, 0.0, 1.0));
        float splashBoost = 1.0;
        if (lodParams.w > 0.01) {
            float splash = exp(-max(worldPos.y, 0.0) / lodParams.w);
            splashBoost = 1.0 + 0.45 * splash;
        }

        float dirtMask = smoothstep(0.36, 0.78, dirtCloud * cavityBoost * splashBoost);
        dirtMask = clamp(dirtMask * dirtInt * lodWeight, 0.0, 1.0);

        vec3 grimeAlbedo = mix(albedo * 0.42, dirtColorIntensity.rgb, 0.65);
        albedo    = mix(albedo, grimeAlbedo, dirtMask);
        roughness = mix(roughness, clamp(0.88 + 0.08 * dirtCloud, 0.04, 1.0), dirtMask);
        metallic  = mix(metallic, metallic * 0.15, dirtMask);
        ao        = mix(ao, ao * (1.0 - 0.35 * dirtMask), dirtMask);
        heightForBump += dirtMask * (dirtCloud - 0.5) * 0.45;
    }

    // ---- Rust / Iron Oxidation (Global + Per-Mesh UV Zones) ----
    if (rustInt > 0.0001 || zCount > 0u) {
        float grainScale   = clamp(rustQuality.y > 0.0 ? rustQuality.y : 1.45, 0.4, 6.0);
        float blisterCont  = clamp(rustQuality.z > 0.0 ? rustQuality.z : 1.0,  0.4, 2.5);
        float roughBase    = clamp(rustQuality.x > 0.0 ? rustQuality.x : 0.84, 0.35, 0.98);
        float albedoDarken = clamp(rustQuality.w, 0.0, 0.85);

        vec3 pRust = worldPos * (baseScale * grainScale) + warpVec * 0.85 + vec3(23.7, 4.1, 19.3);
        float rustCloud = procCloudFbm3D(pRust, octaves);
        float rustMid   = procValueNoise3D(pRust * 4.2);
        float rustMicro = procValueNoise3D(pRust * 11.5);
        float rustGrain = rustMid * 0.62 + rustMicro * 0.38;
        float rustField = clamp((rustCloud * 0.72 + rustGrain * 0.28 - 0.5) * blisterCont + 0.5, 0.0, 1.0);

        float metalWeight = mix(1.0, smoothstep(0.15, 0.75, metallic), clamp(rustColorEdgeMetal.a, 0.0, 1.0));
        bool zonesOnly = (zoneHeader.z & 1u) != 0u;
        float globalRustMask = 0.0;
        if (!zonesOnly && rustInt > 0.0001) {
            globalRustMask = smoothstep(0.45, 0.76, rustField * (0.85 + 0.35 * metalWeight));
            globalRustMask = clamp(globalRustMask * metalWeight * rustInt, 0.0, 1.0);
        }

        // Per-mesh UV-anchored rust zones (designer-placed startUV + intensity + roughness texture)
        float zoneMask = 0.0;
        float zoneRough = 0.0;
        float zoneField = 0.0;
        if (zCount > 0u) {
            evaluateMeshRustZones(fragUV, worldPos, baseScale, warpVec, octaves,
                                  zoneMask, zoneRough, zoneField);
        }

        float rustMask = clamp(max(globalRustMask, zoneMask) * lodWeight, 0.0, 1.0);
        if (rustMask > 0.001) {
            float combinedField = mix(rustField, max(rustField, zoneField), 0.5);
            float coreMix = smoothstep(0.42, 0.78, combinedField);
            vec3 rustAlbedo = mix(rustColorEdgeMetal.rgb, rustColorCoreIntensity.rgb, coreMix);
            rustAlbedo *= (0.76 + 0.42 * rustGrain) * (1.0 - albedoDarken * 0.45);

            float targetRough = mix(roughBase, 0.98, zoneRough * 0.65) + 0.08 * (rustGrain - 0.5);
            albedo    = mix(albedo, rustAlbedo, rustMask);
            roughness = mix(roughness, clamp(targetRough, 0.04, 1.0), rustMask);
            metallic  = mix(metallic, 0.0, rustMask); // oxidized rust is dielectric
            ao        = mix(ao, ao * (1.0 - 0.32 * rustMask), rustMask);
            heightForBump += rustMask * ((rustGrain - 0.5) * 0.9 + (combinedField - 0.5) * 0.4) * (0.8 + 0.5 * zoneRough);
        }
    }

    // Analytic procedural micro-normal bump (fades smoothly with lodWeight)
    N = procPerturbNormal(worldPos, N, heightForBump, bumpAmp * lodWeight);
}

#endif // PICTOR_PROCEDURAL_WEATHERING_GLSL
