// Pictor — Procedural Stitched Leather Goods + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 風の革製品 (シボ粒・折り皺・パネル境界の縫い目ステッチ糸ループ & 針穴バンプ・
// エイジング擦れパティーナ) をテクスチャ 0 枚・純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_stitched_leather.frag / pbr_gi_stitched_leather.frag)

#ifndef PICTOR_PROCEDURAL_STITCHED_LEATHER_GLSL
#define PICTOR_PROCEDURAL_STITCHED_LEATHER_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform StitchedLeatherParams {
    vec4  stitchColorInt;         // rgb = waxed thread stitch color,  a = stitchIntensity [0..1]
    vec4  patinaColorInt;         // rgb = worn leather patina tint,   a = patinaWear [0..1]
    vec4  leatherParams;          // x = grainDensity, y = panelGridScale, z = stitchCountPerPanel, w = doubleStitch (0=single, 1=double)
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = baseRoughness, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void evalStitchedLeatherHeight(vec2 uv, float grainDens, float panelScale, float stitchFreq, float dblStitch,
                               out float outH, out float outPore, out float outSeam, out float outThread, out float outHole) {
    // 1. Natural leather pebble grain + soft supple creases
    float warp = procCloudFbm2D(uv * 3.8 + vec2(2.7, 8.1), 3);
    vec2  cPeb = procCellular2D(uv * grainDens + vec2((warp - 0.5) * 0.85));
    float pore = 1.0 - smoothstep(0.02, 0.16, cPeb.y);
    float grainDome = smoothstep(0.02, 0.22, cPeb.y) * (1.0 - 0.30 * cPeb.x);
    float crease = (procCloudFbm2D(vec2(uv.x * 5.0, uv.y * 2.2) + vec2(warp * 0.9), 2) - 0.5) * 0.35;

    // 2. Leather panel seam groove (e.g. handbag / jacket / sofa panel join)
    vec2 pPanel = fract(uv * panelScale);
    float dSeamX = min(pPanel.x, 1.0 - pPanel.x);
    float dSeamY = min(pPanel.y, 1.0 - pPanel.y);
    float seamD  = min(dSeamX, dSeamY);
    float seamGroove = 1.0 - smoothstep(0.004, 0.022, seamD);
    // Subtle pillowed leather tucking near the seam
    float seamPillow = smoothstep(0.015, 0.095, seamD);

    // 3. Running saddle-stitch thread loops & needle punch holes flanking the seam
    float thread = 0.0;
    float hole   = 0.0;
    float seamCoord = (dSeamX < dSeamY) ? pPanel.y : pPanel.x;
    float perpDist  = seamD;

    // Check stitch line 1 (close to seam) and optional line 2 (double stitch)
    for (int s = 0; s < 2; ++s) {
        if (s == 1 && dblStitch < 0.5) break;
        float offset = (s == 0) ? 0.052 : 0.092;
        float distToLine = abs(perpDist - offset);
        float stPhase = fract(seamCoord * stitchFreq + float(s) * 0.25);
        // Each stitch segment occupies [0.14..0.86], with needle holes at 0.14 & 0.86
        float segMask = smoothstep(0.10, 0.20, stPhase) * (1.0 - smoothstep(0.80, 0.90, stPhase));
        float arch    = sin(clamp((stPhase - 0.12) / 0.76, 0.0, 1.0) * 3.14159265);
        float tWidth  = 0.012;
        float tProfile = (1.0 - smoothstep(0.0, tWidth, distToLine)) * segMask * sqrt(max(arch, 0.0));
        // Slight twisted yarn texture along thread
        float yarnTwist = 0.82 + 0.18 * sin(stPhase * 28.0 + distToLine * 220.0);
        thread = max(thread, tProfile * yarnTwist);

        float dH1 = length(vec2(distToLine, (stPhase - 0.12) / stitchFreq));
        float dH2 = length(vec2(distToLine, (stPhase - 0.88) / stitchFreq));
        float hMask = 1.0 - smoothstep(0.005, 0.015, min(dH1, dH2));
        hole = max(hole, hMask);
    }
    // Suppress stitch right at panel corners where X and Y seams cross
    float cornerClear = smoothstep(0.06, 0.12, max(dSeamX, dSeamY));
    thread *= cornerClear;
    hole   *= cornerClear;

    outPore   = pore;
    outSeam   = seamGroove;
    outThread = thread;
    outHole   = hole;
    outH      = (grainDome * 0.48 + crease) * (0.45 + 0.55 * seamPillow)
              - seamGroove * 1.15 - hole * 0.85 + thread * 1.45;
}

void applyProceduralStitchedLeather(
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

    float grainDens  = max(leatherParams.x > 0.0 ? leatherParams.x : 44.0, 8.0);
    float panelScale = max(leatherParams.y > 0.0 ? leatherParams.y : 2.0, 0.5);
    float stitchFreq = max(leatherParams.z > 0.0 ? leatherParams.z : 14.0, 4.0);
    float dblStitch  = clamp(leatherParams.w, 0.0, 1.0);
    float stitchInt  = clamp(stitchColorInt.a, 0.0, 1.0);
    float patinaInt  = clamp(patinaColorInt.a, 0.0, 1.0);

    float eps = 0.0020;
    float hC, pore, seam, thread, hole, hU, hV, t1, t2, t3, t4;
    evalStitchedLeatherHeight(fragUV, grainDens, panelScale, stitchFreq, dblStitch, hC, pore, seam, thread, hole);
    evalStitchedLeatherHeight(fragUV + vec2(eps, 0.0), grainDens, panelScale, stitchFreq, dblStitch, hU, t1, t2, t3, t4);
    evalStitchedLeatherHeight(fragUV + vec2(0.0, eps), grainDens, panelScale, stitchFreq, dblStitch, hV, t1, t2, t3, t4);

    // Warm burnished edge patina along rubbed areas & near seam pillows
    float wearCloud = smoothstep(0.32, 0.78, procCloudFbm2D(fragUV * 3.4 + vec2(6.2, 3.1), 3));
    float patinaMask = clamp(wearCloud * (1.0 - pore) * patinaInt, 0.0, 1.0);

    vec3 col = mix(albedo, patinaColorInt.rgb, patinaMask * 0.58);
    col = mix(col, col * 0.66, pore * 0.42);
    col = mix(col, col * 0.22, clamp(seam + hole * 0.85, 0.0, 1.0));
    col = mix(col, stitchColorInt.rgb, clamp(thread * 1.25 * stitchInt, 0.0, 1.0));

    float baseR = clamp(lodParams.z > 0.0 ? lodParams.z : 0.44, 0.12, 0.90);
    float targetR = clamp(baseR + pore * 0.18 - patinaMask * 0.20 + seam * 0.30, 0.14, 0.95);
    targetR = mix(targetR, 0.82, clamp(thread * stitchInt, 0.0, 1.0));

    albedo    = mix(albedo, col, lodWeight);
    roughness = mix(roughness, targetR, lodWeight);
    metallic  = mix(metallic, 0.0, lodWeight);
    ao        = mix(ao, ao * (1.0 - 0.18 * pore - 0.72 * seam - 0.58 * hole), lodWeight);

    float dHdU = ((hU - hC) / eps) * 0.022;
    float dHdV = ((hV - hC) / eps) * 0.022;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_STITCHED_LEATHER_GLSL
