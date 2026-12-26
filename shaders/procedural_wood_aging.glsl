// Pictor — Procedural Wood Aging & Deterioration Shader (Zero Textures, LOD-Gated)
// 木材の経年劣化 (日焼け銀化・乾燥ひび割れ・足元湿気腐食/苔・塗装/漆剥がれ・木目バンプ) を
// テクスチャを生成せず純 GPU ALU ノイズで近景 LOD0 のみ評価する。
//
// set = 1, binding = 6 (pbr_wood_aging.frag / pbr_gi_wood_aging.frag からのみ include)。

#ifndef PICTOR_PROCEDURAL_WOOD_AGING_GLSL
#define PICTOR_PROCEDURAL_WOOD_AGING_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform WoodAgingParams {
    vec4  silverColorIntensity;  // rgb = sun-bleached silver-grey wood, a = silvering [0..1]
    vec4  rotColorIntensity;     // rgb = dark wet rot/moss tint,        a = moistureRot [0..1]
    vec4  grainCrackParams;      // x = grainScale, y = ringStretch, z = crackIntensity [0..1], w = peelIntensity [0..1]
    vec4  lodParams;             // x = lodFadeStart (m), y = lodFadeEnd (m), z = rotHeight (m), w = bumpStrength
    uvec4 lodControl;            // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralWoodAging(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  N
) {
    // 1. Strict enable & Near-LOD gate
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float silverInt = clamp(silverColorIntensity.a, 0.0, 1.0);
    float rotInt    = clamp(rotColorIntensity.a, 0.0, 1.0);
    float crackInt  = clamp(grainCrackParams.z, 0.0, 1.0);
    float peelInt   = clamp(grainCrackParams.w, 0.0, 1.0);
    if (silverInt <= 0.0001 && rotInt <= 0.0001 && crackInt <= 0.0001 && peelInt <= 0.0001) return;

    // 2. Distance cutoff gate
    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float gScale  = max(grainCrackParams.x, 0.2);
    float stretch = max(grainCrackParams.y, 1.0);

    // Anisotropic 3D wood fiber coordinate (long fibers along Y/X)
    vec3 pGrain = vec3(worldPos.x * gScale * stretch, worldPos.y * gScale, worldPos.z * gScale * stretch);
    float cloudWarp = procCloudFbm3D(worldPos * (gScale * 0.65), octaves);
    float ringWave  = sin((pGrain.x + pGrain.z) * 3.1 + cloudWarp * 5.2) * 0.5 + 0.5;
    float fiberFine = procValueNoise3D(pGrain * vec3(1.0, 0.22, 1.0) * 3.5);
    float woodGrain = mix(ringWave, fiberFine, 0.45);

    float heightForBump = (woodGrain - 0.5) * 0.35;

    // 1) Sun-bleached silvering / graying (stronger on sun-exposed & upward/south faces)
    if (silverInt > 0.0001) {
        float sunBias = clamp(N.y * 0.4 + 0.6, 0.25, 1.0);
        float silverCloud = procCloudFbm3D(worldPos * (gScale * 0.45) + vec3(4.2, 9.1, 1.7), octaves);
        float silverMask = smoothstep(0.28, 0.78, silverCloud * sunBias + (woodGrain - 0.5) * 0.22);
        silverMask = clamp(silverMask * silverInt * lodWeight, 0.0, 1.0);

        vec3 bleached = mix(silverColorIntensity.rgb * (0.78 + 0.35 * woodGrain),
                            vec3(dot(albedo, vec3(0.299, 0.587, 0.114))) * 0.85, 0.35);
        albedo    = mix(albedo, bleached, silverMask);
        roughness = mix(roughness, clamp(0.86 + 0.10 * fiberFine, 0.04, 1.0), silverMask);
        metallic  = mix(metallic, 0.0, silverMask);
    }

    // 2) Peeling paint / worn lacquer exposing raw weathered timber underneath
    if (peelInt > 0.0001) {
        vec2 cell = procCellular2D(vec2(worldPos.x + worldPos.z, worldPos.y * 0.45) * (gScale * 1.8) + vec2(cloudWarp * 1.4));
        float flakeMask = smoothstep(0.45, 0.72, cloudWarp) * smoothstep(0.18, 0.04, cell.y);
        float peeled = clamp(flakeMask * peelInt * lodWeight, 0.0, 1.0);
        vec3 rawWood = mix(vec3(0.22, 0.14, 0.08), silverColorIntensity.rgb, 0.35) * (0.75 + 0.4 * woodGrain);
        albedo    = mix(albedo, rawWood, peeled);
        roughness = mix(roughness, 0.92, peeled);
        heightForBump -= peeled * 0.65;
    }

    // 3) Vertical drying splits / grain checks (deep dark narrow fissures)
    if (crackInt > 0.0001) {
        vec2 pCrack = vec2((worldPos.x + worldPos.z) * gScale * 3.8 + cloudWarp * 0.9, worldPos.y * gScale * 0.55);
        vec2 c = procCellular2D(pCrack);
        float crackLine = 1.0 - smoothstep(0.015, 0.085, c.y);
        float crackGate = smoothstep(0.42, 0.72, cloudWarp);
        float crackMask = clamp(crackLine * crackGate * crackInt * lodWeight, 0.0, 1.0);

        albedo    = mix(albedo, albedo * 0.18, crackMask);
        roughness = mix(roughness, 0.98, crackMask);
        ao        = mix(ao, ao * (1.0 - 0.72 * crackMask), crackMask);
        heightForBump -= crackMask * 1.4;
    }

    // 4) Ground moisture / rot / damp moss darkening near base
    if (rotInt > 0.0001) {
        float rotH = max(lodParams.z, 0.25);
        float heightMask = exp(-max(worldPos.y, 0.0) / rotH);
        float dampCloud = procCloudFbm3D(worldPos * (gScale * 0.9) + vec3(19.3, 2.7, 8.4), octaves);
        float rotMask = smoothstep(0.30, 0.72, dampCloud * (0.55 + 0.85 * heightMask));
        rotMask = clamp(rotMask * rotInt * lodWeight, 0.0, 1.0);

        albedo    = mix(albedo, rotColorIntensity.rgb * (0.7 + 0.45 * woodGrain), rotMask);
        // Damp rot becomes slightly slicker than dry weathered wood
        roughness = mix(roughness, 0.48 + 0.22 * dampCloud, rotMask);
        ao        = mix(ao, ao * (1.0 - 0.40 * rotMask), rotMask);
    }

    N = procPerturbNormal(worldPos, N, heightForBump, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_WOOD_AGING_GLSL
