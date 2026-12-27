// Pictor — Procedural Woven Cloth / Denim / Canvas Fabric + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 風の布製品 (1x1 平織りキャンバス / 2x1 デニムツイル織りの縦横糸バンプマップ・
// 繊維の撚りディテール・折りジワ・布特有のベルベット逆光ファズ grazing sheen) を
// テクスチャ 0 枚・純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_woven_fabric.frag / pbr_gi_woven_fabric.frag)

#ifndef PICTOR_PROCEDURAL_WOVEN_FABRIC_GLSL
#define PICTOR_PROCEDURAL_WOVEN_FABRIC_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform WovenFabricParams {
    vec4  weftColorFuzz;          // rgb = cross-thread (weft) albedo, a = fuzzSheen [0..1]
    vec4  weaveParams;            // x = threadDensity, y = weaveType (0=plain canvas, 1=denim twill), z = yarnTwist [0..1], w = foldWrinkleInt [0..1]
    vec4  wearParams;             // x = fadeWearInt [0..1], y = threadGapDark [0..1], z = baseRoughness, w = weaveAngle (rad)
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = pad, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Analytic plain weave (1x1 canvas) & twill weave (2x1 denim) yarn height + slope
void evalWovenFabric(vec2 uv, float density, float weaveType, float twistAmt, float angle,
                     out float outH, out float outIsWeft, out float outGap, out vec2 outSlope) {
    float ca = cos(angle), sa = sin(angle);
    vec2 rot = vec2(ca * uv.x - sa * uv.y, sa * uv.x + ca * uv.y);
    // Subtle organic cloth tension irregularity
    vec2 jitter = (procHash22(floor(rot * (density * 0.25))) - 0.5) * 0.008;
    vec2 p = (rot + jitter) * density;
    vec2 cell = floor(p);
    vec2 f    = fract(p);

    // 0 = 1x1 plain checkerboard weave (canvas/linen); 1 = 2x1 diagonal twill (denim/gabardine)
    float plainOver = mod(cell.x + cell.y, 2.0);
    float twillOver = (mod(cell.x + cell.y, 3.0) < 1.0) ? 1.0 : 0.0;
    float isWeft = (weaveType > 0.5) ? twillOver : plainOver;
    outIsWeft = isWeft;

    float tAlong  = (isWeft > 0.5) ? f.x : f.y;
    float tAcross = (isWeft > 0.5) ? f.y : f.x;

    // Rounded cylindrical yarn cross-section + gentle arch over perpendicular thread
    float acrossArch  = sin(tAcross * 3.14159265);
    float dAcross     = cos(tAcross * 3.14159265) * 3.14159265;
    float alongArch   = 0.65 + 0.35 * sin(tAlong * 3.14159265);
    float dAlong      = 0.35 * cos(tAlong * 3.14159265) * 3.14159265;

    // Helical yarn twist plies along each spun thread
    float plyPhase = (tAlong * 3.0 + tAcross * 2.0) * 6.2831853;
    float twist    = 1.0 + 0.14 * twistAmt * sin(plyPhase);

    outH   = acrossArch * alongArch * twist;
    outGap = 1.0 - smoothstep(0.04, 0.22, acrossArch);

    vec2 lSlope = (isWeft > 0.5)
                ? vec2(acrossArch * dAlong, dAcross * alongArch)
                : vec2(dAcross * alongArch, acrossArch * dAlong);
    outSlope = vec2(ca * lSlope.x + sa * lSlope.y,
                   -sa * lSlope.x + ca * lSlope.y) * 0.30;
}

void applyProceduralWovenFabric(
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

    float density   = max(weaveParams.x > 0.0 ? weaveParams.x : 112.0, 10.0);
    float weaveType = clamp(weaveParams.y, 0.0, 1.0);
    float twistAmt  = clamp(weaveParams.z, 0.0, 1.0);
    float foldInt   = clamp(weaveParams.w, 0.0, 1.0);
    float fadeWear  = clamp(wearParams.x, 0.0, 1.0);
    float gapDark   = clamp(wearParams.y, 0.0, 1.0);

    float h, isWeft, gap;
    vec2 slope;
    evalWovenFabric(fragUV, density, weaveType, twistAmt, wearParams.w, h, isWeft, gap, slope);

    // Macro cloth draping folds / soft wrinkles
    vec2 foldSlope = vec2(0.0);
    float foldCloud = procCloudFbm2D(fragUV * vec2(3.5, 5.5) + vec2(4.1, 1.7), 3);
    if (foldInt > 0.001) {
        float fU = procCloudFbm2D((fragUV + vec2(0.005, 0.0)) * vec2(3.5, 5.5) + vec2(4.1, 1.7), 3);
        float fV = procCloudFbm2D((fragUV + vec2(0.0, 0.005)) * vec2(3.5, 5.5) + vec2(4.1, 1.7), 3);
        foldSlope = vec2(fU - foldCloud, fV - foldCloud) * (16.0 * foldInt);
    }

    // Two-tone warp (albedo) vs weft (weftColorFuzz.rgb) classic denim / woven look
    float yarnSlub = procValueNoise2D(vec2(fragUV.x * density * 0.14, fragUV.y * density * 0.85));
    float weftMix  = (weaveType > 0.5) ? 0.68 : 0.55;
    vec3 col = mix(albedo, weftColorFuzz.rgb, isWeft * weftMix);
    col *= (0.86 + 0.24 * h) * (0.92 + 0.16 * yarnSlub);
    // Sun/wash fade on high fold ridges (denim stone-wash / worn canvas)
    col = mix(col, col * 1.32 + vec3(0.05), smoothstep(0.40, 0.78, foldCloud) * fadeWear * 0.62);
    col *= (1.0 - 0.34 * gapDark * gap);

    // Cloth velvet grazing sheen (Fresnel micro-fiber backscatter)
    vec3 V = normalize(camPos - worldPos);
    float fuzz = pow(1.0 - max(dot(N, V), 0.0), 2.8) * clamp(weftColorFuzz.a, 0.0, 1.0);
    col += mix(col, vec3(0.75, 0.78, 0.82), 0.45) * fuzz * 0.46;

    float baseR = clamp(wearParams.z > 0.0 ? wearParams.z : 0.88, 0.40, 0.99);
    albedo    = mix(albedo, col, lodWeight);
    roughness = mix(roughness, clamp(baseR + gap * 0.06, 0.45, 0.99), lodWeight);
    metallic  = mix(metallic, 0.0, lodWeight);
    ao        = mix(ao, ao * (1.0 - 0.32 * gapDark * gap), lodWeight);

    vec2 totSlope = slope + foldSlope;
    N = procBumpTBN(N, normalize(T), normalize(B), totSlope.x, totSlope.y, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_WOVEN_FABRIC_GLSL
