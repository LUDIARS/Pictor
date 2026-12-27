// Pictor — Procedural Diamond Tread Plate + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 定番の縞鋼板チェッカープレート (交互 90° 回転菱形突起 SDF バンプマップ・
// 凸エッジの踏み減り金属光沢・凹部の泥/油汚れ) を純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_diamond_plate.frag / pbr_gi_diamond_plate.frag)

#ifndef PICTOR_PROCEDURAL_DIAMOND_PLATE_GLSL
#define PICTOR_PROCEDURAL_DIAMOND_PLATE_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform DiamondPlateParams {
    vec4  plateParams;            // x = tileDensity, y = lugLength [0.2..0.46], z = lugWidth [0.05..0.20], w = edgeWearInt [0..1]
    vec4  grimeColorInt;          // rgb = recessed dirt/oil albedo, a = recessGrime [0..1]
    vec4  wearColorMetal;         // rgb = polished bare steel tip,  a = metalMetallic [0.5..1.0]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = baseRoughness, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Alternating 90-degree diamond tread lug SDF height [0..1]
float evalDiamondLug(vec2 uv, float density, float lugLen, float lugWid) {
    vec2 g = uv * density;
    vec2 cell = floor(g);
    vec2 f = fract(g) - 0.5;
    float parity = mod(cell.x + cell.y, 2.0);
    // Rotate alternating tiles by 90 degrees (+45 deg vs -45 deg)
    vec2 q = (parity < 0.5)
           ? vec2( f.x + f.y, -f.x + f.y) * 0.70710678
           : vec2( f.x - f.y,  f.x + f.y) * 0.70710678;

    // Tapered almond/diamond ridge profile
    float ax = abs(q.x);
    float ay = abs(q.y);
    float halfW = lugWid * max(1.0 - (ax / max(lugLen, 0.05)) * (ax / max(lugLen, 0.05)), 0.0);
    float dX = ax - lugLen;
    float dY = ay - halfW;
    float sdf = max(dX, dY);
    float h = 1.0 - smoothstep(-0.045, 0.015, sdf);
    // Domed crown profile across the ridge width
    float crown = clamp(1.0 - (ay / max(halfW + 0.02, 0.02)) * 0.65, 0.0, 1.0);
    return h * (0.55 + 0.45 * crown);
}

void applyProceduralDiamondPlate(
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

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    float density  = max(plateParams.x > 0.0 ? plateParams.x : 14.0, 2.0);
    float lugLen   = clamp(plateParams.y > 0.0 ? plateParams.y : 0.36, 0.15, 0.46);
    float lugWid   = clamp(plateParams.z > 0.0 ? plateParams.z : 0.11, 0.04, 0.22);
    float wearInt  = clamp(plateParams.w, 0.0, 1.0);
    float grimeInt = clamp(grimeColorInt.a, 0.0, 1.0);

    float eps = 0.0025;
    float hC = evalDiamondLug(fragUV, density, lugLen, lugWid);
    float hU = evalDiamondLug(fragUV + vec2(eps, 0.0), density, lugLen, lugWid);
    float hV = evalDiamondLug(fragUV + vec2(0.0, eps), density, lugLen, lugWid);

    float cloud = procCloudFbm2D(fragUV * (density * 0.35) + vec2(2.7, 9.1), 3);
    float micro = procValueNoise2D(fragUV * (density * 3.5));

    // Recessed grime settles into the flat valleys between raised lugs
    float valley = 1.0 - smoothstep(0.05, 0.35, hC);
    float grimeMask = clamp(valley * smoothstep(0.28, 0.76, cloud) * grimeInt * lodWeight, 0.0, 1.0);
    // Scuffed bare-steel polish on raised diamond crests
    float crest = smoothstep(0.55, 0.92, hC);
    float wearMask = clamp(crest * (0.65 + 0.35 * micro) * wearInt * lodWeight, 0.0, 1.0);

    vec3 col = albedo * (0.90 + 0.18 * micro);
    col = mix(col, grimeColorInt.rgb, grimeMask);
    col = mix(col, wearColorMetal.rgb, wearMask);

    float baseR = clamp(lodParams.z > 0.0 ? lodParams.z : 0.42, 0.08, 0.90);
    float targetR = mix(baseR, 0.92, grimeMask);
    targetR = mix(targetR, 0.20, wearMask);

    albedo    = mix(albedo, col, lodWeight);
    roughness = mix(roughness, targetR, lodWeight);
    metallic  = mix(metallic, mix(clamp(wearColorMetal.a, 0.4, 1.0), 0.10, grimeMask), lodWeight);
    ao        = mix(ao, ao * (1.0 - 0.30 * grimeMask), lodWeight);

    float dHdU = ((hU - hC) / eps) * 0.045;
    float dHdV = ((hV - hC) / eps) * 0.045;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_DIAMOND_PLATE_GLSL
