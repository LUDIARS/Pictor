// Pictor — Procedural Knit / Wool Sweater Fabric + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 風のニット・ウール生地 (V字メリヤス編みループの立体バンプマップ・
// 撚り糸マイクロテクスチャ・羊毛ファズ逆光光沢・毛羽立ちムラ) を純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_knit_fabric.frag / pbr_gi_knit_fabric.frag)

#ifndef PICTOR_PROCEDURAL_KNIT_FABRIC_GLSL
#define PICTOR_PROCEDURAL_KNIT_FABRIC_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform KnitFabricParams {
    vec4  yarnAltColorFuzz;       // rgb = secondary heathered yarn tint, a = woolFuzzSheen [0..1]
    vec4  knitParams;             // x = stitchCols, y = stitchRows, z = yarnThickness [0.15..0.45], w = ribAccent [0..1]
    vec4  fiberParams;            // x = plyTwist [0..1], y = heatherMix [0..1], z = baseRoughness, w = gapDarkness [0..1]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = pad, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Classic stockinette (V-shaped knit loop) height field
void evalKnitLoop(vec2 uv, float cols, float rows, float thick, float twistAmt, float ribAccent,
                  out float outH, out float outGap, out float outRib) {
    vec2 g = vec2(uv.x * cols, uv.y * rows);
    float colIdx = floor(g.x);
    vec2 f = fract(g); // [0,1]^2 per knit stitch cell

    // Mirror X inside each column to form the left & right arms of the classic knit 'V'
    float mx = abs(f.x - 0.5) * 2.0; // 0 at center valley, 1 at outer edge
    // Slanted overlapping V-curve: rises from bottom-center (mx=0, y=0) to top-outer (mx=1, y=1)
    float yShift = fract(f.y + mx * 0.52);
    // Distance to the rounded yarn strand centerline
    float strandCenter = 0.5;
    float dStrand = abs(yShift - strandCenter);
    float profile = clamp(1.0 - (dStrand / max(thick, 0.12)) * (dStrand / max(thick, 0.12)), 0.0, 1.0);
    float archX = smoothstep(0.04, 0.24, mx) * (1.0 - smoothstep(0.84, 1.0, mx));

    // Twisted wool plies spiraling along each V-arm
    float ply = 0.86 + 0.14 * twistAmt * sin((f.y * 14.0 + mx * 9.0) * 3.14159);
    // Subtle vertical ribbing every other column (sweater rib accent)
    float rib = mix(1.0, (mod(colIdx, 2.0) < 0.5) ? 1.0 : 0.72, ribAccent);

    float h = sqrt(profile) * (0.35 + 0.65 * archX) * ply * rib;
    outH   = h;
    outGap = 1.0 - smoothstep(0.08, 0.35, h);
    outRib = rib;
}

void applyProceduralKnitFabric(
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

    float cols    = max(knitParams.x > 0.0 ? knitParams.x : 26.0, 6.0);
    float rows    = max(knitParams.y > 0.0 ? knitParams.y : 34.0, 6.0);
    float thick   = clamp(knitParams.z > 0.0 ? knitParams.z : 0.34, 0.15, 0.48);
    float ribAcc  = clamp(knitParams.w, 0.0, 1.0);
    float twist   = clamp(fiberParams.x, 0.0, 1.0);
    float heather = clamp(fiberParams.y, 0.0, 1.0);
    float gapDark = clamp(fiberParams.w, 0.0, 1.0);

    float eps = 0.0022;
    float hC, gap, rib, hU, hV, t1, t2;
    evalKnitLoop(fragUV, cols, rows, thick, twist, ribAcc, hC, gap, rib);
    evalKnitLoop(fragUV + vec2(eps, 0.0), cols, rows, thick, twist, ribAcc, hU, t1, t2);
    evalKnitLoop(fragUV + vec2(0.0, eps), cols, rows, thick, twist, ribAcc, hV, t1, t2);

    // Heathered wool fiber speckles + soft surface fuzz
    float woolFiber = procValueNoise2D(fragUV * vec2(cols * 5.0, rows * 5.0));
    float woolCloud = procCloudFbm2D(fragUV * 6.5 + vec2(3.3, 8.7), 3);

    vec3 col = mix(albedo, yarnAltColorFuzz.rgb, smoothstep(0.32, 0.76, woolFiber * 0.65 + woolCloud * 0.35) * heather);
    col *= (0.72 + 0.42 * hC) * (1.0 - 0.65 * gapDark * gap);

    // Soft woolly halo / grazing rim fuzz
    vec3 V = normalize(camPos - worldPos);
    float rim = pow(1.0 - max(dot(N, V), 0.0), 2.4) * clamp(yarnAltColorFuzz.a, 0.0, 1.0);
    col += mix(col, vec3(0.88, 0.86, 0.82), 0.5) * rim * 0.52;

    float baseR = clamp(fiberParams.z > 0.0 ? fiberParams.z : 0.94, 0.55, 0.99);
    albedo    = mix(albedo, col, lodWeight);
    roughness = mix(roughness, baseR, lodWeight);
    metallic  = mix(metallic, 0.0, lodWeight);
    ao        = mix(ao, ao * (1.0 - 0.60 * gapDark * gap), lodWeight);

    float dHdU = ((hU - hC) / eps) * 0.036;
    float dHdV = ((hV - hC) / eps) * 0.036;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_KNIT_FABRIC_GLSL
