// Pictor — Procedural Hammered Metal Paint + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 定番のハンマートーン塗装 (Cellular ハンマー打痕ディンプルバンプマップ・
// メタリックフレークきらめき・窪み底の顔料濃淡) を純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_hammered_metal.frag / pbr_gi_hammered_metal.frag)

#ifndef PICTOR_PROCEDURAL_HAMMERED_METAL_GLSL
#define PICTOR_PROCEDURAL_HAMMERED_METAL_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform HammeredMetalParams {
    vec4  dimpleColorDepth;       // rgb = deep dimple valley tint,  a = dimpleDepth [0..1]
    vec4  flakeColorInt;          // rgb = metallic flake sparkle,   a = flakeIntensity [0..1]
    vec4  patternParams;          // x = dimpleScale, y = ridgeSharpness [0.5..3.0], z = flakeScale, w = baseRoughness
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = paintMetallic [0.2..0.95], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Multi-scale Cellular concave hammer dimple field (returns height & exact analytic gradient)
void evalHammerDimples(vec2 uv, float scale, float sharp, out float outH, out float outRidge, out vec2 outSlope) {
    vec2 p = uv * scale;
    vec2 n = floor(p);
    vec2 f = fract(p);
    float md1 = 8.0, md2 = 8.0;
    vec2 bestR = vec2(0.0);
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 o = procHash22(n + g) * 0.76 + 0.12;
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < md1) { md2 = md1; md1 = d; bestR = r; }
            else if (d < md2) { md2 = d; }
        }
    }
    // Concave bowl height: lowest at cell center (md1 = 0), rises smoothly toward Voronoi ridge
    float f1 = sqrt(md1);
    float edge = sqrt(md2) - f1;
    outH = pow(clamp(f1 * 1.15, 0.0, 1.0), sharp);
    outRidge = 1.0 - smoothstep(0.02, 0.22, edge);
    // Analytic gradient of bowl: points away from cell center (-bestR)
    float bowlSlopeMag = sharp * pow(max(f1 * 1.15, 0.02), sharp - 1.0);
    outSlope = (-bestR / max(f1, 0.02)) * min(bowlSlopeMag, 2.5) * 0.65;
}

void applyProceduralHammeredMetal(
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

    float depth = clamp(dimpleColorDepth.a, 0.0, 1.0);
    if (depth <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    float scale = max(patternParams.x > 0.0 ? patternParams.x : 18.0, 3.0);
    float sharp = clamp(patternParams.y > 0.0 ? patternParams.y : 1.55, 0.5, 3.0);
    float fScale = max(patternParams.z > 0.0 ? patternParams.z : 140.0, 20.0);

    float h1, r1, h2, r2;
    vec2 s1, s2;
    evalHammerDimples(fragUV, scale, sharp, h1, r1, s1);
    evalHammerDimples(fragUV + vec2(3.7, 8.2), scale * 1.85, sharp, h2, r2, s2);

    float h = h1 * 0.72 + h2 * 0.28;
    float ridge = max(r1, r2 * 0.55);
    vec2 slope = (s1 * 0.72 + s2 * 0.28) * depth;

    // Fine metallic aluminum flakes suspended in hammer-finish enamel
    float flakeHash = procHash21(floor(fragUV * fScale));
    float flakeSparkle = smoothstep(0.84, 0.99, flakeHash) * clamp(flakeColorInt.a, 0.0, 1.0);

    // Classic hammer-tone optical pool: darker pigment pools in centers, silvery highlight on ridges
    vec3 col = mix(dimpleColorDepth.rgb, albedo * 1.18, clamp(h * 0.85 + ridge * 0.35, 0.0, 1.0));
    col = mix(col, flakeColorInt.rgb, flakeSparkle * 0.55);

    float baseR = clamp(patternParams.w > 0.0 ? patternParams.w : 0.28, 0.06, 0.75);
    float targetR = clamp(baseR + (1.0 - h) * 0.14 - flakeSparkle * 0.10, 0.06, 0.85);

    float mask = depth * lodWeight;
    albedo    = mix(albedo, col, mask);
    roughness = mix(roughness, targetR, mask);
    metallic  = mix(metallic, clamp(lodParams.z > 0.0 ? lodParams.z : 0.72, 0.1, 1.0), mask);
    ao        = mix(ao, mix(0.82, 1.0, h), mask);

    N = procBumpTBN(N, normalize(T), normalize(B), slope.x, slope.y, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_HAMMERED_METAL_GLSL
