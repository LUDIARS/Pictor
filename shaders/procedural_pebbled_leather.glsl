// Pictor — Procedural Pebbled Leather & Creases + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 定番のシボ加工レザー (Voronoi 多角形シボ粒＋FBM 折り皺バンプマップ・
// 凸部擦れテカリ・毛穴溝の暗部 AO) を純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_pebbled_leather.frag / pbr_gi_pebbled_leather.frag)

#ifndef PICTOR_PROCEDURAL_PEBBLED_LEATHER_GLSL
#define PICTOR_PROCEDURAL_PEBBLED_LEATHER_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform PebbledLeatherParams {
    vec4  poreColorCreaseInt;     // rgb = dark recessed pore/grain tint, a = creaseIntensity [0..1]
    vec4  wearColorInt;           // rgb = worn/buffed leather crest tint, a = wearSheen [0..1]
    vec4  grainParams;            // x = pebbleDensity, y = creaseScale, z = baseRoughness, w = grainDepth [0..1]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = pad, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void evalLeatherHeight(vec2 uv, float density, float creaseScale, float creaseInt, int octaves,
                       out float outH, out float outPore, out float outCrease) {
    // Organic macro creases (soft stretched FBM folds)
    float warp = procCloudFbm2D(uv * creaseScale + vec2(4.1, 7.8), min(octaves, 3));
    vec2  pCrease = vec2(uv.x * creaseScale * 1.4, uv.y * creaseScale * 0.55) + vec2(warp * 0.9);
    vec2  cMacro  = procCellular2D(pCrease);
    float creaseLine = (1.0 - smoothstep(0.02, 0.16, cMacro.y)) * creaseInt;

    // Fine polygonal pebbled leather grain cells
    vec2  pPeb = uv * density + vec2((warp - 0.5) * 1.2);
    vec2  cPeb = procCellular2D(pPeb);
    float pore = 1.0 - smoothstep(0.02, 0.16, cPeb.y);
    float dome = smoothstep(0.03, 0.24, cPeb.y) * (1.0 - 0.35 * cPeb.x);

    outPore   = pore;
    outCrease = creaseLine;
    outH      = dome * 0.72 - creaseLine * 0.55;
}

void applyProceduralPebbledLeather(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    vec3  T,
    vec3  B,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  N
) {
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float gDepth = clamp(grainParams.w > 0.0 ? grainParams.w : 0.85, 0.0, 1.0);
    if (gDepth <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float density     = max(grainParams.x > 0.0 ? grainParams.x : 38.0, 6.0);
    float creaseScale = max(grainParams.y > 0.0 ? grainParams.y : 4.5, 1.0);
    float creaseInt   = clamp(poreColorCreaseInt.a, 0.0, 1.0);

    float eps = 0.0024;
    float hC, pore, crease, tmp1, tmp2;
    evalLeatherHeight(fragUV, density, creaseScale, creaseInt, octaves, hC, pore, crease);
    float hU, hV;
    evalLeatherHeight(fragUV + vec2(eps, 0.0), density, creaseScale, creaseInt, max(octaves - 1, 1), hU, tmp1, tmp2);
    evalLeatherHeight(fragUV + vec2(0.0, eps), density, creaseScale, creaseInt, max(octaves - 1, 1), hV, tmp1, tmp2);

    float wearCloud = smoothstep(0.38, 0.78, procCloudFbm2D(fragUV * 3.2 + vec2(9.1, 2.4), 3));
    float wearMask  = clamp(wearCloud * (1.0 - pore) * clamp(wearColorInt.a, 0.0, 1.0), 0.0, 1.0);

    vec3 col = mix(albedo, wearColorInt.rgb, wearMask * 0.55);
    col = mix(col, poreColorCreaseInt.rgb, clamp(pore * 0.62 + crease * 0.55, 0.0, 1.0));

    float baseR = clamp(grainParams.z > 0.0 ? grainParams.z : 0.48, 0.12, 0.90);
    float targetR = clamp(baseR + pore * 0.28 + crease * 0.20 - wearMask * 0.22, 0.14, 0.95);

    float mask = gDepth * lodWeight;
    albedo    = mix(albedo, col, mask);
    roughness = mix(roughness, targetR, mask);
    metallic  = mix(metallic, 0.0, mask);
    ao        = mix(ao, ao * (1.0 - 0.45 * pore - 0.40 * crease), mask);

    float dHdU = ((hU - hC) / eps) * 0.032;
    float dHdV = ((hV - hC) / eps) * 0.032;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * mask);
}

#endif // PICTOR_PROCEDURAL_PEBBLED_LEATHER_GLSL
