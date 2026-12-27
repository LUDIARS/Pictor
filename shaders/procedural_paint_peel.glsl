// Pictor — Procedural Paint Chalking & Peeling Shader (Zero Textures, LOD-Gated)
// 塗装の経年劣化 (紫外線チョーキング白化・亀甲ひび割れ・めくれ剥離エッジ影・
// 下地モルタル/鉄/木露出) を GPU ALU のみで近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_paint_peel.frag / pbr_gi_paint_peel.frag)

#ifndef PICTOR_PROCEDURAL_PAINT_PEEL_GLSL
#define PICTOR_PROCEDURAL_PAINT_PEEL_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform PaintPeelParams {
    vec4  undercoatColorMetal;    // rgb = exposed substrate albedo, a = substrate metallic [0..1]
    vec4  chalkColorInt;          // rgb = UV-faded chalky tint,     a = chalking [0..1]
    vec4  peelCrackParams;        // x = worldScale, y = peelIntensity [0..1], z = craquelure [0..1], w = flakeScale
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = edgeCurlShadow [0..1], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralPaintPeel(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  N
) {
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float chalkInt = clamp(chalkColorInt.a, 0.0, 1.0);
    float peelInt  = clamp(peelCrackParams.y, 0.0, 1.0);
    float craqInt  = clamp(peelCrackParams.z, 0.0, 1.0);
    if (chalkInt <= 0.0001 && peelInt <= 0.0001 && craqInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float wScale = max(peelCrackParams.x, 0.1);
    float fScale = max(peelCrackParams.w, 0.5);

    vec3 p = worldPos * wScale;
    float cloud = procCloudFbm3D(p, octaves);
    float micro = procValueNoise3D(p * 14.0);
    float heightForBump = 0.0;

    // 1. UV chalking / matte powdering on sun-exposed paint
    if (chalkInt > 0.0001) {
        float sunMask = clamp(N.y * 0.35 + 0.65, 0.3, 1.0);
        float chalkCloud = procCloudFbm3D(p * 0.75 + vec3(3.7, 11.2, 5.9), octaves);
        float chalkMask = clamp(smoothstep(0.28, 0.78, chalkCloud * sunMask) * chalkInt * lodWeight, 0.0, 1.0);
        vec3 faded = mix(albedo, chalkColorInt.rgb, 0.55) * (0.90 + 0.18 * micro);
        albedo    = mix(albedo, faded, chalkMask);
        roughness = mix(roughness, 0.90, chalkMask);
        metallic  = mix(metallic, metallic * 0.4, chalkMask);
    }

    // Shared Voronoi flake network for craquelure & peeling patches
    vec2 pFlake = vec2(worldPos.x + worldPos.z * 0.81, worldPos.y) * (wScale * fScale) + vec2(cloud * 0.75);
    vec2 cell = procCellular2D(pFlake);

    // 2. Craquelure (alligatoring / spiderweb fine paint cracks)
    if (craqInt > 0.0001) {
        float line = 1.0 - smoothstep(0.015, 0.065, cell.y);
        float craqMask = clamp(line * smoothstep(0.32, 0.70, cloud) * craqInt * lodWeight, 0.0, 1.0);
        albedo    = mix(albedo, undercoatColorMetal.rgb * 0.45, craqMask);
        roughness = mix(roughness, 0.92, craqMask);
        ao        = mix(ao, ao * (1.0 - 0.55 * craqMask), craqMask);
        heightForBump -= craqMask * 0.65;
    }

    // 3. Flaking / peeling paint exposing raw undercoat with curled rim shadow
    if (peelInt > 0.0001) {
        float peelField = cloud * 0.78 + (1.0 - cell.x) * 0.22 + (micro - 0.5) * 0.10;
        float thresh = mix(0.86, 0.36, peelInt);
        float exposed = smoothstep(thresh, thresh + 0.045, peelField) * lodWeight;
        // Thin curled paint lip right around the exposed boundary
        float curlRim = smoothstep(thresh - 0.075, thresh, peelField) * (1.0 - exposed) * lodWeight;

        vec3 subAlbedo = undercoatColorMetal.rgb * (0.78 + 0.38 * micro);
        albedo    = mix(albedo, subAlbedo, exposed);
        metallic  = mix(metallic, clamp(undercoatColorMetal.a, 0.0, 1.0), exposed);
        roughness = mix(roughness, mix(0.86, 0.48, clamp(undercoatColorMetal.a, 0.0, 1.0)), exposed);

        // Contact shadow & slight curl lift on peeling rim
        float curlShadow = clamp(lodParams.z, 0.0, 1.0);
        albedo = mix(albedo, albedo * (1.0 - 0.42 * curlShadow), curlRim);
        ao     = mix(ao, ao * (1.0 - 0.50 * curlShadow), curlRim);
        heightForBump += curlRim * 0.95 - exposed * 0.80;
    }

    N = procPerturbNormal(worldPos, N, heightForBump, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_PAINT_PEEL_GLSL
