// Pictor — Procedural Kaiju Battle Scars Layer + BumpMap (Zero Textures, LOD-Gated)
// 怪獣の表皮に重ねる「傷」専用プロシージャルレイヤー:
//   - 装甲鱗を切り裂く複数の湾曲バトル傷 (V字の深い切れ込み + 盛り上がった瘢痕縁のパーピクセル BumpMap)
//   - 戦闘で鱗が欠け落ちた擦過・剥離パッチ
//   - 古傷 (白っぽく硬化したケロイド) ～ 新しい傷 (赤黒い生傷・光の脈動レイヤーへ傷口マスクを連携)
//
// set = 1, binding = 8 (pbr_kaiju_layered.frag / pbr_gi_kaiju_layered.frag)

#ifndef PICTOR_PROCEDURAL_KAIJU_SCARS_GLSL
#define PICTOR_PROCEDURAL_KAIJU_SCARS_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 8) uniform KaijuScarsParams {
    vec4  healedColorInt;         // rgb = pale calloused scar tissue color,  a = scarIntensity [0..1]
    vec4  woundColorFreshness;    // rgb = deep raw/cauterized wound color,   a = woundFreshness [0=healed .. 1=fresh raw]
    vec4  scarShapeParams;        // x = scarDensity [1..8], y = slashWidth [0.008..0.06], z = chipPatchInt [0..1], w = seed
    vec4  scarLodParams;          // x = lodFadeStart (m), y = lodFadeEnd (m), z = weltRidge [0..1], w = bumpStrength
    uvec4 scarLodControl;         // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Evaluate layered curved battle slashes (multi-claw rakes + diagonal blade scars) + raised scar welt height
void evalKaijuScarsField(vec2 uv, float density, float baseW, float seed,
                         out float outGroove, out float outWelt, out float outHeight) {
    outGroove = 0.0;
    outWelt   = 0.0;
    outHeight = 0.0;

    int slashCount = clamp(int(floor(density + 0.5)), 1, 6);
    float jagFbm  = procCloudFbm2D(uv * 14.0 + vec2(seed * 4.3, seed * 2.1), 3);
    float jagFine = procValueNoise2D(uv * 38.0 + vec2(seed * 6.7, 1.9));

    // Deterministic hero battle scars spread reliably across chest, shoulder, neck, and jaw UVs
    // Include a signature 3-claw parallel rake + bold diagonal cross-slashes
    const vec4 heroSlashes[6] = vec4[6](
        vec4(0.32, 0.52,  0.62, 0.28), // Hero claw rake 1 (chest -> shoulder)
        vec4(0.35, 0.45,  0.60, 0.25), // Hero claw rake 2 (parallel)
        vec4(0.38, 0.38,  0.58, 0.22), // Hero claw rake 3 (parallel)
        vec4(0.68, 0.60, -0.78, 0.27), // Deep counter-slash across opposite flank/neck
        vec4(0.50, 0.76,  0.35, 0.22), // Jaw / upper neck battle gash
        vec4(0.22, 0.28, -0.45, 0.20)  // Lower torso battle scar
    );

    for (int i = 0; i < 6; ++i) {
        if (i >= slashCount) break;
        float fi = float(i);
        vec2 jitter = (procHash22(vec2(fi * 3.17 + seed * 1.9, seed * 2.3 + 1.1)) - 0.5) * 0.06;

        vec2 center   = fract(heroSlashes[i].xy + jitter);
        float angle   = heroSlashes[i].z + jitter.x * 1.4;
        float halfLen = heroSlashes[i].w;
        vec2 dir  = vec2(cos(angle), sin(angle));
        vec2 perp = vec2(-dir.y, dir.x);

        // Wrap-safe shortest UV delta so slashes never clip abruptly at UV seam
        vec2 rel = uv - center;
        rel -= floor(rel + 0.5);

        float along  = dot(rel, dir);
        float across = dot(rel, perp);

        float normAlong = clamp(along / max(halfLen, 0.01), -1.0, 1.0);
        float arcBend   = (normAlong * normAlong) * ((mod(fi, 2.0) < 0.5 ? 1.0 : -1.0) * 0.042);
        float tearWobble = (jagFbm - 0.5) * 0.018 + (jagFine - 0.5) * 0.006;
        float dAcross = abs(across - arcBend - tearWobble);

        // Clean tapered ends so each gash reads as a carved claw/blade tear
        float tipTaper = 1.0 - smoothstep(0.25, 1.0, abs(normAlong));
        float w = baseW * (0.28 + 0.92 * tipTaper);

        // Sharp deep V-groove slash core
        float groove = (1.0 - smoothstep(w * 0.12, w, dAcross)) * tipTaper;
        // Distinct raised pale-calloused welt ridge flanking both sides of the gash
        float welt = smoothstep(w * 0.65, w * 1.30, dAcross)
                   * (1.0 - smoothstep(w * 1.45, w * 2.85, dAcross)) * tipTaper;

        outGroove = max(outGroove, groove);
        outWelt   = max(outWelt, welt);
        outHeight += welt * 0.72 - groove * 1.65;
    }
}

void applyProceduralKaijuScarsLayer(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    vec3  T,
    vec3  B,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  N,
    out   float outFreshWoundMask
) {
    outFreshWoundMask = 0.0;
    if ((scarLodControl.w & 1u) == 0u) return;
    if (scarLodControl.x > scarLodControl.y) return;

    float scarInt = clamp(healedColorInt.a, 0.0, 1.0);
    if (scarInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(scarLodParams.x, 0.0);
    float fadeEnd   = max(scarLodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    float density   = clamp(scarShapeParams.x > 0.0 ? scarShapeParams.x : 5.0, 1.0, 6.0);
    float baseW     = clamp(scarShapeParams.y > 0.0 ? scarShapeParams.y : 0.018, 0.005, 0.06);
    float chipInt   = clamp(scarShapeParams.z, 0.0, 1.0);
    float seed      = scarShapeParams.w;
    float freshness = clamp(woundColorFreshness.a, 0.0, 1.0);
    float weltAmt   = clamp(scarLodParams.z > 0.0 ? scarLodParams.z : 0.85, 0.0, 1.0);

    // Central-difference per-pixel scar BumpMap
    float eps = 0.0022;
    float groove, welt, hC, hU, hV, tmp1, tmp2;
    evalKaijuScarsField(fragUV, density, baseW, seed, groove, welt, hC);
    evalKaijuScarsField(fragUV + vec2(eps, 0.0), density, baseW, seed, tmp1, tmp2, hU);
    evalKaijuScarsField(fragUV + vec2(0.0, eps), density, baseW, seed, tmp1, tmp2, hV);

    // Fine chipped/cracked scale scuffing localized near combat wear (NO giant round blotches!)
    float chipDetail = procValueNoise2D(fragUV * 34.0 + vec2(seed * 3.1));
    vec2  crkCell    = procCellular2D(fragUV * 12.0 + vec2(seed * 4.7, seed * 2.9));
    float microCrack = (1.0 - smoothstep(0.01, 0.065, crkCell.y))
                     * smoothstep(0.42, 0.72, procCloudFbm2D(fragUV * 4.5 + vec2(seed), 3)) * chipInt;

    float mask = scarInt * lodWeight;
    float totalGroove = clamp(groove * mask, 0.0, 1.0);
    float totalWelt   = clamp(welt * weltAmt * mask, 0.0, 1.0);
    float totalCrack  = clamp(microCrack * mask, 0.0, 1.0);

    // Contrasty pale ash-bone calloused scar lips vs deep raw crimson battle gash
    vec3 healedCol = healedColorInt.rgb * (0.85 + 0.35 * chipDetail);
    vec3 woundCol  = woundColorFreshness.rgb * (0.80 + 0.40 * chipDetail);
    vec3 grooveCol = mix(healedCol * 0.55, woundCol, freshness);

    // Apply micro-scuff cracks, pale raised welt rim, then deep carved battle gash
    albedo = mix(albedo, mix(healedCol * 0.82, woundCol, freshness * 0.5), totalCrack * 0.70);
    albedo = mix(albedo, healedCol * 1.15, totalWelt * 0.88);
    albedo = mix(albedo, grooveCol, totalGroove * 0.96);

    // Fresh wounds look wet/raw; raised calloused scar tissue is dry & fibrous
    float woundRough = mix(0.84, 0.24, freshness);
    roughness = mix(roughness, 0.82, totalWelt * 0.72);
    roughness = mix(roughness, woundRough, totalGroove);
    metallic  = mix(metallic, 0.0, max(totalGroove, totalWelt));
    ao        = mix(ao, ao * (1.0 - 0.85 * totalGroove - 0.30 * totalCrack), 1.0);

    // Export ONLY sharp carved slash interiors + fine battle fissures so Layer 3 glows cleanly along wounds!
    outFreshWoundMask = clamp(max(pow(totalGroove, 1.2) * freshness, totalCrack * freshness * 0.55), 0.0, 1.0);

    // Apply carved scar BumpMap cleanly on top of Layer 1's scale normal
    float dHdU = ((hU - hC) / eps) * 0.048;
    float dHdV = ((hV - hC) / eps) * 0.048;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(scarLodParams.w, 0.0) * mask);
}

#endif // PICTOR_PROCEDURAL_KAIJU_SCARS_GLSL
