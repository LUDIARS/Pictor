// Pictor — Procedural Twisted Hemp / Shimenawa Rope + BumpMap (Zero Textures, LOD-Gated)
// 縄・麻ロープ・しめ縄のプロシージャル質感 (3本撚り斜め螺旋ストランドの太い凹凸バンプマップ・
// ストランド内の細い麻繊維マイクロバンプ・撚り谷の深いAO・乾燥毛羽立ちファズ) を
// テクスチャ 0 枚・純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_twisted_rope.frag / pbr_gi_twisted_rope.frag)

#ifndef PICTOR_PROCEDURAL_TWISTED_ROPE_GLSL
#define PICTOR_PROCEDURAL_TWISTED_ROPE_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform TwistedRopeParams {
    vec4  valleyColorFuzz;        // rgb = deep strand-valley shadow tint, a = fiberFuzz [0..1]
    vec4  ropeParams;             // x = strandCount [2..5], y = twistRate, z = fiberDensity, w = ropeAngle (rad)
    vec4  wearParams;             // x = frayRoughness [0.6..1.0], y = colorVariation [0..1], z = valleyDepth [0..1], w = grimeInt [0..1]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = pad, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Helical multi-strand twisted rope height field + individual coarse hemp fibers
void evalTwistedRope(vec2 uv, float strands, float twistRate, float fiberDens, float angle,
                     out float outH, out float outValley, out float outFiber, out float outStrandId) {
    float ca = cos(angle), sa = sin(angle);
    vec2 rot = vec2(ca * uv.x - sa * uv.y, sa * uv.x + ca * uv.y);

    // Helical twist coordinate along rope axis (rot.y = along rope, rot.x = around circumference)
    float helix = rot.x * strands + rot.y * twistRate;
    outStrandId = floor(helix);
    float sF    = fract(helix); // [0..1] across one twisted rope strand

    // Rounded plump rope strand cross-section (semi-ellipse with tight crease in valley)
    float arch = sin(sF * 3.14159265);
    float strandH = pow(max(arch, 0.0), 0.72);
    outValley = 1.0 - smoothstep(0.05, 0.28, arch);

    // Fine twisted hemp sub-fibers running diagonally counter-twisted along each strand
    float subAngle = sF * fiberDens - rot.y * (twistRate * 0.45);
    float fiberLine = procValueNoise2D(vec2(subAngle * 2.4, rot.y * 6.5 + outStrandId * 3.7));
    float microStraw = procValueNoise2D(vec2(subAngle * 6.5, rot.y * 14.0 + outStrandId * 7.1));
    outFiber = fiberLine * 0.62 + microStraw * 0.38;

    outH = strandH * (0.78 + 0.28 * outFiber);
}

void applyProceduralTwistedRope(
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

    float strands   = clamp(ropeParams.x > 0.0 ? ropeParams.x : 3.0, 2.0, 6.0);
    float twistRate = max(ropeParams.y > 0.0 ? ropeParams.y : 6.5, 1.0);
    float fiberDens = max(ropeParams.z > 0.0 ? ropeParams.z : 14.0, 4.0);
    float angle     = ropeParams.w;

    float eps = 0.0024;
    float hC, val, fib, sId, hU, hV, t1, t2, t3;
    evalTwistedRope(fragUV, strands, twistRate, fiberDens, angle, hC, val, fib, sId);
    evalTwistedRope(fragUV + vec2(eps, 0.0), strands, twistRate, fiberDens, angle, hU, t1, t2, t3);
    evalTwistedRope(fragUV + vec2(0.0, eps), strands, twistRate, fiberDens, angle, hV, t1, t2, t3);

    float strandTint = procHash21(vec2(sId, 1.7));
    float grime = smoothstep(0.35, 0.78, procCloudFbm2D(fragUV * 4.5 + vec2(5.1, 2.9), 3)) * clamp(wearParams.w, 0.0, 1.0);
    float colVar = clamp(wearParams.y, 0.0, 1.0);
    float valDepth = clamp(wearParams.z > 0.0 ? wearParams.z : 0.85, 0.0, 1.0);

    vec3 hempCol = albedo * (0.82 + 0.36 * fib) * mix(1.0, 0.86 + 0.28 * strandTint, colVar);
    hempCol = mix(hempCol, valleyColorFuzz.rgb, clamp(val * valDepth, 0.0, 1.0));
    hempCol = mix(hempCol, hempCol * 0.48, grime * 0.65);

    // Dry fibrous hemp fuzz catching backlit grazing sheen
    vec3 V = normalize(camPos - worldPos);
    float fuzz = pow(1.0 - max(dot(N, V), 0.0), 2.2) * clamp(valleyColorFuzz.a, 0.0, 1.0);
    hempCol += mix(hempCol, vec3(0.82, 0.76, 0.62), 0.55) * fuzz * 0.45;

    albedo    = mix(albedo, hempCol, lodWeight);
    roughness = mix(roughness, clamp(wearParams.x > 0.0 ? wearParams.x : 0.94, 0.55, 0.99), lodWeight);
    metallic  = mix(metallic, 0.0, lodWeight);
    ao        = mix(ao, ao * (1.0 - 0.72 * val * valDepth), lodWeight);

    float dHdU = ((hU - hC) / eps) * 0.042;
    float dHdV = ((hV - hC) / eps) * 0.042;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_TWISTED_ROPE_GLSL
