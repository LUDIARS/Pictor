// Pictor — Procedural Anisotropic Brushed Metal + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 定番のブラッシュドメタル (直線/放射状スピンヘアラインバンプマップ・
// 異方性ラフネス変調・微細スクラッチ・指紋/くすみムラ) を純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_brushed_metal.frag / pbr_gi_brushed_metal.frag)

#ifndef PICTOR_PROCEDURAL_BRUSHED_METAL_GLSL
#define PICTOR_PROCEDURAL_BRUSHED_METAL_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform BrushedMetalParams {
    vec4  brushParams;            // x = grainDensity, y = streakAnisotropy, z = radialMode (0=linear, 1=radial spun), w = brushAngle (rad)
    vec4  wearParams;             // x = scratchInt [0..1], y = smudgeInt [0..1], z = baseRoughness, w = roughnessContrast
    vec4  tintParams;             // rgb = metallic tint multiplier, a = metallicFloor [0.7..1.0]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = pad, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

float evalBrushHeight(vec2 uv, float density, float aniso, float radial, float angle) {
    vec2 p;
    if (radial > 0.5) {
        vec2 c = uv - 0.5;
        float r = length(c);
        float a = atan(c.y, c.x);
        // Seamless concentric lathe rings via radial coordinate + low-freq cos/sin modulation
        p = vec2(r * density * aniso, (cos(a * 2.0) + sin(a * 3.0)) * 0.45);
    } else {
        float ca = cos(angle), sa = sin(angle);
        vec2 rot = vec2(ca * uv.x - sa * uv.y, sa * uv.x + ca * uv.y);
        p = vec2(rot.x * density, rot.y * density * aniso);
    }
    float g1 = procValueNoise2D(p);
    float g2 = procValueNoise2D(p * vec2(1.0, 2.7) + vec2(5.1, 13.7));
    return g1 * 0.65 + g2 * 0.35;
}

void applyProceduralBrushedMetal(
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

    float density  = max(brushParams.x > 0.0 ? brushParams.x : 18.0, 2.0);
    float aniso    = max(brushParams.y > 0.0 ? brushParams.y : 14.0, 1.0);
    float radial   = clamp(brushParams.z, 0.0, 1.0);
    float angle    = brushParams.w;

    float eps = 0.0022;
    float hC = evalBrushHeight(fragUV, density, aniso, radial, angle);
    float hU = evalBrushHeight(fragUV + vec2(eps, 0.0), density, aniso, radial, angle);
    float hV = evalBrushHeight(fragUV + vec2(0.0, eps), density, aniso, radial, angle);

    // Random fine cross-scratches
    float scratchInt = clamp(wearParams.x, 0.0, 1.0);
    float scratch = 0.0;
    if (scratchInt > 0.001) {
        vec2 scUV = vec2(fragUV.x * 9.0 + fragUV.y * 4.5, fragUV.y * 1.4 - fragUV.x * 0.8);
        vec2 sc = procCellular2D(scUV);
        float scGate = smoothstep(0.55, 0.80, procCloudFbm2D(fragUV * 4.5, 2));
        scratch = (1.0 - smoothstep(0.004, 0.016, sc.y)) * scGate * scratchInt;
    }

    // Subtle oil smudge / tarnish clouds
    float smudgeInt = clamp(wearParams.y, 0.0, 1.0);
    float smudge = smoothstep(0.38, 0.78, procCloudFbm2D(fragUV * 3.8 + vec2(8.2, 4.1), 3)) * smudgeInt;

    // Anisotropic highlight sheen along brush streaks
    vec3 tint = (dot(tintParams.rgb, tintParams.rgb) > 1e-4) ? tintParams.rgb : vec3(1.0);
    vec3 metalCol = albedo * tint * (0.86 + 0.24 * hC);
    metalCol = mix(metalCol, metalCol * 0.78, smudge * 0.45);
    metalCol = mix(metalCol, metalCol * 1.25, scratch * 0.65);

    float baseR = clamp(wearParams.z > 0.0 ? wearParams.z : 0.26, 0.06, 0.85);
    float rCont = clamp(wearParams.w > 0.0 ? wearParams.w : 0.22, 0.0, 0.5);
    float targetR = clamp(baseR + (hC - 0.5) * rCont + smudge * 0.22 - scratch * 0.12, 0.06, 0.92);

    albedo    = mix(albedo, metalCol, lodWeight);
    roughness = mix(roughness, targetR, lodWeight);
    metallic  = mix(metallic, clamp(tintParams.a > 0.0 ? tintParams.a : 0.92, 0.5, 1.0), lodWeight);

    float dHdU = ((hU - hC) / eps) * 0.012;
    float dHdV = ((hV - hC) / eps) * 0.012;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_BRUSHED_METAL_GLSL
