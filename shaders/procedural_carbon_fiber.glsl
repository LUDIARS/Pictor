// Pictor — Procedural Carbon Fiber 2x2 Twill Weave + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 定番のカーボンファイバー 2x2 ツイル織り (縦糸/横糸の高さ場バンプマップ・
// 織り方向別スペキュラ変調・クリアコート光沢) を純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_carbon_fiber.frag / pbr_gi_carbon_fiber.frag)

#ifndef PICTOR_PROCEDURAL_CARBON_FIBER_GLSL
#define PICTOR_PROCEDURAL_CARBON_FIBER_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform CarbonFiberParams {
    vec4  warpColorAniso;         // rgb = warp tow dark charcoal albedo, a = weaveContrast [0..1]
    vec4  weftColorClear;         // rgb = weft tow bright sheen albedo,  a = clearCoatGloss [0..1]
    vec4  weaveParams;            // x = weaveDensity, y = fiberStrandFreq, z = towGapDarkness [0..1], w = weaveAngle (rad)
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = metallicSheen [0..0.6], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// 2x2 twill weave evaluation: returns tow height, directional flag (0=warp, 1=weft), and analytic slope
void evalCarbonTwill(vec2 uv, float density, float strandFreq, float angle,
                     out float outH, out float outIsWeft, out float outGap, out vec2 outSlope) {
    float ca = cos(angle), sa = sin(angle);
    vec2 rot = vec2(ca * uv.x - sa * uv.y, sa * uv.x + ca * uv.y);
    vec2 p = rot * density;
    vec2 cell = floor(p);
    vec2 f    = fract(p);

    // 2x2 diagonal twill step: (cell.x + cell.y) mod 4 < 2 -> horizontal weft over vertical warp
    float phase = mod(cell.x + cell.y, 4.0);
    float isWeft = (phase < 2.0) ? 1.0 : 0.0;
    outIsWeft = isWeft;

    // Local coordinates along-tow (tAlong) and across-tow (tAcross)
    float tAlong  = (isWeft > 0.5) ? f.x : f.y;
    float tAcross = (isWeft > 0.5) ? f.y : f.x;

    // Smooth pillowed arch across tow width + subtle dive where tow passes under neighbor
    float archAcross = sin(tAcross * 3.14159265);
    float dArchAcross = cos(tAcross * 3.14159265) * 3.14159265;
    float archAlong  = 0.72 + 0.28 * sin(tAlong * 3.14159265);
    float dArchAlong = 0.28 * cos(tAlong * 3.14159265) * 3.14159265;

    // Fine parallel carbon filament micro-ribbing along tow
    float microRib = 0.5 + 0.5 * sin(tAcross * strandFreq * 6.2831853);
    float h = archAcross * archAlong * (0.88 + 0.12 * microRib);

    outH   = h;
    outGap = 1.0 - smoothstep(0.05, 0.24, archAcross);

    vec2 localSlope = (isWeft > 0.5)
                    ? vec2(archAcross * dArchAlong, dArchAcross * archAlong)
                    : vec2(dArchAcross * archAlong, archAcross * dArchAlong);
    // Rotate slope back from weave space to UV tangent space
    outSlope = vec2(ca * localSlope.x + sa * localSlope.y,
                   -sa * localSlope.x + ca * localSlope.y) * 0.42;
}

void applyProceduralCarbonFiber(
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

    float density    = max(weaveParams.x > 0.0 ? weaveParams.x : 44.0, 6.0);
    float strandFreq = max(weaveParams.y > 0.0 ? weaveParams.y : 6.0, 1.0);
    float gapDark    = clamp(weaveParams.z, 0.0, 1.0);
    float angle      = weaveParams.w;

    float h, isWeft, gap;
    vec2 slope;
    evalCarbonTwill(fragUV, density, strandFreq, angle, h, isWeft, gap, slope);

    // View-dependent directional carbon sheen (warp vs weft shifts brightness with view angle)
    vec3 V = normalize(camPos - worldPos);
    float viewShift = abs(dot(V, normalize(T))) - abs(dot(V, normalize(B)));
    float dirSheen  = clamp(0.5 + (isWeft > 0.5 ? 0.5 : -0.5) * (0.65 + 0.35 * viewShift), 0.0, 1.0);
    float contrast  = clamp(warpColorAniso.a > 0.0 ? warpColorAniso.a : 0.85, 0.0, 1.0);

    vec3 col = mix(warpColorAniso.rgb, weftColorClear.rgb, mix(0.5, dirSheen, contrast));
    col *= (0.72 + 0.42 * h) * (1.0 - 0.65 * gapDark * gap);

    float clearCoat = clamp(weftColorClear.a, 0.0, 1.0);
    float towRough  = mix(0.36, 0.14, clearCoat) + gap * 0.25 + (isWeft > 0.5 ? -0.04 : 0.04);

    albedo    = mix(albedo, col, lodWeight);
    roughness = mix(roughness, clamp(towRough, 0.06, 0.85), lodWeight);
    metallic  = mix(metallic, clamp(lodParams.z, 0.0, 0.7), lodWeight);
    ao        = mix(ao, ao * (1.0 - 0.50 * gapDark * gap), lodWeight);

    N = procBumpTBN(N, normalize(T), normalize(B), slope.x, slope.y, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_CARBON_FIBER_GLSL
