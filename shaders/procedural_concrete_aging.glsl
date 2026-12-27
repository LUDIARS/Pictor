// Pictor — Procedural Concrete Aging Shader (Zero Textures, LOD-Gated)
// コンクリートの経年劣化 (Voronoi構造クラック・白華エフロレッセンス雨だれ・
// 骨材露出スポーリング剥離・上向き黒ずみ) を GPU ALU のみで近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_concrete_aging.frag / pbr_gi_concrete_aging.frag)

#ifndef PICTOR_PROCEDURAL_CONCRETE_AGING_GLSL
#define PICTOR_PROCEDURAL_CONCRETE_AGING_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform ConcreteAgingParams {
    vec4  efflorescenceColorInt;  // rgb = chalky white salt-streak color, a = efflorescence [0..1]
    vec4  spallColorInt;          // rgb = exposed coarse aggregate color, a = spalling [0..1]
    vec4  crackGrimeParams;       // x = worldScale, y = crackIntensity [0..1], z = grimeIntensity [0..1], w = streakStretch
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = upBias [0..1], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralConcreteAging(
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

    float effInt   = clamp(efflorescenceColorInt.a, 0.0, 1.0);
    float spallInt = clamp(spallColorInt.a, 0.0, 1.0);
    float crackInt = clamp(crackGrimeParams.y, 0.0, 1.0);
    float grimeInt = clamp(crackGrimeParams.z, 0.0, 1.0);
    if (effInt <= 0.0001 && spallInt <= 0.0001 && crackInt <= 0.0001 && grimeInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float wScale  = max(crackGrimeParams.x, 0.1);
    float stretch = max(crackGrimeParams.w, 0.15);

    vec3 p = worldPos * wScale;
    float baseCloud = procCloudFbm3D(p, octaves);
    float fineSand  = procValueNoise3D(p * 12.0);
    float heightForBump = (fineSand - 0.5) * 0.25;

    // 1. Upper-surface & crevice rainwater grime darkening
    if (grimeInt > 0.0001) {
        vec3 pGrime = vec3(p.x * 1.1, p.y * stretch, p.z * 1.1) + vec3(baseCloud * 0.55);
        float grimeCloud = procCloudFbm3D(pGrime + vec3(7.1, 2.3, 14.8), octaves);
        float upW = mix(1.0, 0.55 + 0.70 * clamp(N.y * 0.5 + 0.5, 0.0, 1.0), clamp(lodParams.z, 0.0, 1.0));
        float grimeMask = clamp(smoothstep(0.34, 0.76, grimeCloud * upW) * grimeInt * lodWeight, 0.0, 1.0);
        albedo    = mix(albedo, albedo * vec3(0.38, 0.37, 0.35), grimeMask);
        roughness = mix(roughness, 0.94, grimeMask);
        ao        = mix(ao, ao * (1.0 - 0.35 * grimeMask), grimeMask);
    }

    // 2. Efflorescence (white chalky calcium salt streaks leaching down concrete walls)
    if (effInt > 0.0001) {
        vec3 pEff = vec3(p.x * 2.4, p.y * (stretch * 0.65), p.z * 2.4) + vec3(baseCloud * 0.45);
        float streak = procCloudFbm3D(pEff + vec3(19.2, 5.4, 3.1), octaves);
        float wallMask = 1.0 - abs(N.y) * 0.65;
        float effMask = smoothstep(0.54, 0.80, streak) * smoothstep(0.32, 0.72, baseCloud) * wallMask;
        effMask = clamp(effMask * effInt * lodWeight, 0.0, 1.0);
        vec3 chalk = efflorescenceColorInt.rgb * (0.85 + 0.25 * fineSand);
        albedo    = mix(albedo, chalk, effMask * 0.78);
        roughness = mix(roughness, 0.97, effMask);
        metallic  = mix(metallic, 0.0, effMask);
    }

    // 3. Spalling (chipped concrete surface revealing rough aggregate underneath)
    if (spallInt > 0.0001) {
        float spallCloud = procCloudFbm3D(p * 1.45 + vec3(31.4, 11.2, 6.7), octaves);
        float agg = procValueNoise3D(p * 18.0) * 0.65 + procValueNoise3D(p * 34.0) * 0.35;
        float spallMask = smoothstep(0.58, 0.68, spallCloud + (agg - 0.5) * 0.14);
        spallMask = clamp(spallMask * spallInt * lodWeight, 0.0, 1.0);
        vec3 aggCol = spallColorInt.rgb * (0.68 + 0.62 * agg);
        albedo    = mix(albedo, aggCol, spallMask);
        roughness = mix(roughness, 0.96, spallMask);
        metallic  = mix(metallic, 0.0, spallMask);
        ao        = mix(ao, ao * (1.0 - 0.38 * spallMask), spallMask);
        heightForBump -= spallMask * (0.75 + 0.55 * agg);
    }

    // 4. Structural Voronoi hairline & branching cracks
    if (crackInt > 0.0001) {
        vec2 pC = vec2(worldPos.x + worldPos.z * 0.73, worldPos.y) * (wScale * 1.85) + vec2(baseCloud * 0.65);
        vec2 c1 = procCellular2D(pC);
        vec2 c2 = procCellular2D(pC * 2.3 + vec2(5.1, 8.7));
        float mainLine = 1.0 - smoothstep(0.008, 0.042, c1.y);
        float subLine  = (1.0 - smoothstep(0.006, 0.032, c2.y)) * 0.65;
        float gate     = smoothstep(0.38, 0.68, baseCloud);
        float crackMask = clamp(max(mainLine, subLine) * gate * crackInt * lodWeight, 0.0, 1.0);

        albedo    = mix(albedo, albedo * 0.14, crackMask);
        roughness = mix(roughness, 0.98, crackMask);
        ao        = mix(ao, ao * (1.0 - 0.78 * crackMask), crackMask);
        heightForBump -= crackMask * 1.45;
    }

    N = procPerturbNormal(worldPos, N, heightForBump, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_CONCRETE_AGING_GLSL
