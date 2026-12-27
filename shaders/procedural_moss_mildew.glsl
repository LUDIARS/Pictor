// Pictor — Procedural Moss & Mildew Bio-Weathering Shader (Zero Textures, LOD-Gated)
// 湿気・日陰による苔 (ベルベット状マット緑苔) と黒カビ/藻の繁殖を
// GPU ALU 雲状 FBM + 高さ/法線バイアスで近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_moss_mildew.frag / pbr_gi_moss_mildew.frag)

#ifndef PICTOR_PROCEDURAL_MOSS_MILDEW_GLSL
#define PICTOR_PROCEDURAL_MOSS_MILDEW_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform MossMildewParams {
    vec4  mossColorCoreInt;       // rgb = deep velvety moss green,   a = mossIntensity [0..1]
    vec4  mossColorTipMildew;     // rgb = warm yellow-green moss tip, a = mildewIntensity [0..1]
    vec4  growthParams;           // x = worldScale, y = upNormalBias [0..1], z = dampHeight (m), w = clumpContrast
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = fuzzSheen [0..1], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralMossMildew(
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

    float mossInt   = clamp(mossColorCoreInt.a, 0.0, 1.0);
    float mildewInt = clamp(mossColorTipMildew.a, 0.0, 1.0);
    if (mossInt <= 0.0001 && mildewInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float wScale  = max(growthParams.x, 0.1);
    float upBias  = clamp(growthParams.y, 0.0, 1.0);
    float dampH   = max(growthParams.z, 0.25);
    float clumpC  = clamp(growthParams.w > 0.0 ? growthParams.w : 1.15, 0.4, 2.5);

    vec3 p = worldPos * wScale;
    float baseCloud = procCloudFbm3D(p, octaves);
    float fineFuzz  = procValueNoise3D(p * 16.0) * 0.6 + procValueNoise3D(p * 32.0) * 0.4;
    float heightFactor = exp(-max(worldPos.y, 0.0) / dampH);
    float upFactor     = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    float envWeight    = mix(1.0, 0.35 + 0.85 * upFactor, upBias) * (0.55 + 0.75 * heightFactor);

    float heightForBump = 0.0;

    // 1. Dark black mildew / algae streaks in damp shadows & base splash zones
    if (mildewInt > 0.0001) {
        vec3 pMil = vec3(p.x * 1.25, p.y * 0.45, p.z * 1.25) + vec3(baseCloud * 0.6);
        float milCloud = procCloudFbm3D(pMil + vec3(11.3, 4.7, 21.9), octaves);
        float milMask = smoothstep(0.34, 0.76, milCloud * (0.65 + 0.70 * heightFactor));
        milMask = clamp(milMask * mildewInt * lodWeight, 0.0, 1.0);

        vec3 mildewCol = vec3(0.032, 0.038, 0.028) * (0.75 + 0.45 * fineFuzz);
        albedo    = mix(albedo, mildewCol, milMask * 0.85);
        roughness = mix(roughness, 0.90, milMask);
        metallic  = mix(metallic, 0.0, milMask);
        ao        = mix(ao, ao * (1.0 - 0.38 * milMask), milMask);
    }

    // 2. Velvety thick green moss clumps
    if (mossInt > 0.0001) {
        vec3 pMoss = p * 1.35 + vec3(baseCloud * 0.5, baseCloud * 0.35, -baseCloud * 0.45) + vec3(5.2, 17.8, 9.1);
        float mossCloud = procCloudFbm3D(pMoss, octaves);
        float mossField = clamp((mossCloud * 0.78 + fineFuzz * 0.22 - 0.5) * clumpC + 0.5, 0.0, 1.0);
        float mossMask  = smoothstep(0.46, 0.72, mossField * envWeight);
        mossMask = clamp(mossMask * mossInt * lodWeight, 0.0, 1.0);

        if (mossMask > 0.001) {
            vec3 V = normalize(camPos - worldPos);
            float rimFuzz = pow(1.0 - max(dot(N, V), 0.0), 2.5) * clamp(lodParams.z, 0.0, 1.0);
            float tipMix  = clamp(smoothstep(0.42, 0.85, fineFuzz) + rimFuzz * 0.45, 0.0, 1.0);
            vec3 mossCol  = mix(mossColorCoreInt.rgb, mossColorTipMildew.rgb, tipMix);
            mossCol      *= (0.78 + 0.40 * fineFuzz);

            albedo    = mix(albedo, mossCol, mossMask);
            roughness = mix(roughness, 0.96, mossMask);
            metallic  = mix(metallic, 0.0, mossMask);
            ao        = mix(ao, ao * (1.0 - 0.28 * mossMask), mossMask);
            heightForBump += mossMask * (0.55 + 0.85 * fineFuzz);
        }
    }

    N = procPerturbNormal(worldPos, N, heightForBump, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_MOSS_MILDEW_GLSL
