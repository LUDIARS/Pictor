// Pictor — Procedural Kaiju Armored Skin & Scales Shader + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 風の怪獣表皮 (重なり Voronoi 装甲鱗・マイクロ皺バンプマップ・
// 鱗溝の深部 AO・体表の角質/粘膜コントラスト・オプションの体内マグマ/プラズマ発光) を
// テクスチャ 0 枚・純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_kaiju_skin.frag / pbr_gi_kaiju_skin.frag)

#ifndef PICTOR_PROCEDURAL_KAIJU_SKIN_GLSL
#define PICTOR_PROCEDURAL_KAIJU_SKIN_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform KaijuSkinParams {
    vec4  scaleColorContrast;     // rgb = armored scale ridge albedo,    a = scaleDepth [0..1]
    vec4  creviceColorGlowInt;    // rgb = magma/plasma bio-glow color,   a = bioGlowIntensity [0..4]
    vec4  patternParams;          // x = scaleDensity, y = wrinkleInt [0..1], z = armorAnisotropy [0.5..2.5], w = glowPulseSpeed
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = wetSlimeSheen [0..1], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Procedural Kaiju skin height field (overlapping beveled Voronoi plates + fine leather wrinkles)
void evalKaijuHeight(vec2 uv, float density, float aniso, float wrinkleInt, int octaves,
                     out float outH, out float outCrevice, out float outRidge, out float outCellRand) {
    vec2 p = vec2(uv.x * density, uv.y * density * aniso);
    // Organic flow warp so scales wrap naturally along muscle contour
    float warp1 = procCloudFbm2D(p * 0.28 + vec2(3.1, 7.4), min(octaves, 3));
    float warp2 = procCloudFbm2D(p * 0.28 + vec2(11.7, 2.3), min(octaves, 3));
    vec2 pw = p + vec2(warp1 - 0.5, warp2 - 0.5) * 0.85;

    // Primary overlapping hexagonal/Voronoi armored scales
    vec2 n = floor(pw);
    vec2 f = fract(pw);
    float md1 = 8.0, md2 = 8.0;
    vec2 bestVec = vec2(0.0);
    vec2 bestId  = vec2(0.0);
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 o = procHash22(n + g) * 0.72 + 0.14;
            vec2 r = g + o - f;
            // Directional bias gives overlapping shingle-like reptile scale slope
            float d = dot(r, r);
            if (d < md1) {
                md2 = md1;
                md1 = d;
                bestVec = r;
                bestId  = n + g;
            } else if (d < md2) {
                md2 = d;
            }
        }
    }
    float f1 = sqrt(md1);
    float edge = sqrt(md2) - f1;
    outCellRand = procHash21(bestId);

    // Beveled dome + directional shingle tilt along +V
    float dome   = smoothstep(0.0, 0.22, edge);
    float tilt   = clamp(0.5 - bestVec.y * 0.65, 0.0, 1.0);
    float plateH = dome * (0.62 + 0.38 * tilt) * (0.82 + 0.30 * outCellRand);

    // Secondary micro-scales & crinkled dermal folds
    vec2  subC = procCellular2D(pw * 3.1 + vec2(4.2, 9.8));
    float microPlate = smoothstep(0.02, 0.20, subC.y) * 0.16;
    float wrinkle = (procCloudFbm2D(pw * 4.2 + vec2(warp2 * 2.5), min(octaves, 3)) - 0.5) * 0.24 * wrinkleInt;

    outCrevice = 1.0 - smoothstep(0.015, 0.14, edge);
    outRidge   = clamp(dome * tilt, 0.0, 1.0);
    outH       = plateH + microPlate + wrinkle;
}

// Modular Layer 1 entry point: applies armored scales + wrinkle BumpMap and exports dermal creviceMask
// so downstream scar & pulsing bio-light layers can physically interact with the scale fissures.
void applyProceduralKaijuHideLayer(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    float sceneTime,
    vec3  T,
    vec3  B,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  emissive,
    inout vec3  N,
    out   float outCreviceMask
) {
    outCreviceMask = 0.0;
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float scaleDepth = clamp(scaleColorContrast.a, 0.0, 1.0);
    if (scaleDepth <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float density    = max(patternParams.x > 0.0 ? patternParams.x : 14.0, 2.0);
    float wrinkleInt = clamp(patternParams.y, 0.0, 1.0);
    float aniso      = clamp(patternParams.z > 0.0 ? patternParams.z : 1.35, 0.4, 3.0);

    // Central-difference procedural BumpMap in tangent UV space (razor-sharp, zero textures)
    float eps = 0.0035;
    float hC, crev, ridge, cRand;
    evalKaijuHeight(fragUV, density, aniso, wrinkleInt, octaves, hC, crev, ridge, cRand);
    float hU, hV, tmp1, tmp2, tmp3;
    evalKaijuHeight(fragUV + vec2(eps, 0.0), density, aniso, wrinkleInt, max(octaves - 1, 1), hU, tmp1, tmp2, tmp3);
    evalKaijuHeight(fragUV + vec2(0.0, eps), density, aniso, wrinkleInt, max(octaves - 1, 1), hV, tmp1, tmp2, tmp3);

    float dHdU = (hU - hC) / eps * 0.045;
    float dHdV = (hV - hC) / eps * 0.045;

    // Color & roughness layering: dark keratin crevices -> leathery scale body -> dusty pale ridge tips
    vec3 ridgeCol   = scaleColorContrast.rgb * (0.78 + 0.42 * cRand);
    vec3 creviceCol = albedo * 0.16;
    vec3 skinCol    = mix(albedo * (0.85 + 0.30 * cRand), ridgeCol, ridge * 0.72);
    skinCol         = mix(skinCol, creviceCol, crev * 0.88);

    float mask = scaleDepth * lodWeight;
    outCreviceMask = crev * mask;
    albedo = mix(albedo, skinCol, mask);

    // Wet slime/keratin sheen makes scale crests slightly glossy while crevices stay matte
    float wetSheen = clamp(lodParams.z, 0.0, 1.0);
    float targetRough = mix(0.86, mix(0.62, 0.24, wetSheen), ridge);
    roughness = mix(roughness, clamp(targetRough, 0.08, 1.0), mask);
    metallic  = mix(metallic, 0.02, mask);
    ao        = mix(ao, ao * (1.0 - 0.78 * crev), mask);

    // Standalone optional crevice glow (set bioGlowIntensity = 0 when delegating glow to procedural_kaiju_pulse.glsl)
    float glowInt = max(creviceColorGlowInt.a, 0.0);
    if (glowInt > 0.001) {
        float pulseSpeed = max(patternParams.w, 0.0);
        float veinCloud  = procCloudFbm2D(fragUV * (density * 0.25) + vec2(0.0, -sceneTime * pulseSpeed * 0.15), 2);
        float pulse      = 0.72 + 0.28 * sin(sceneTime * pulseSpeed * 2.5 + veinCloud * 6.2831);
        float glowMask   = pow(crev, 1.6) * smoothstep(0.28, 0.74, veinCloud) * pulse * mask;
        emissive += creviceColorGlowInt.rgb * (glowMask * glowInt);
    }

    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * mask);
}

void applyProceduralKaijuSkin(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    float sceneTime,
    vec3  T,
    vec3  B,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  emissive,
    inout vec3  N
) {
    float unusedCrevice = 0.0;
    applyProceduralKaijuHideLayer(worldPos, fragUV, camPos, sceneTime, T, B,
                                  albedo, metallic, roughness, ao, emissive, N, unusedCrevice);
}

#endif // PICTOR_PROCEDURAL_KAIJU_SKIN_GLSL
