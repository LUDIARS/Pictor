// Pictor — Procedural Ceramic Tile & Brick Masonry + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 定番の「Tile / Brick Generator」再現 (ランニングボンド目地バンプマップ・
// タイル別ランダム色/明度/微傾斜法線・目地凹み汚れ・釉薬ハイライト・角の微細欠け) を
// 純 GPU ALU のみで近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_tile_masonry.frag / pbr_gi_tile_masonry.frag)

#ifndef PICTOR_PROCEDURAL_TILE_MASONRY_GLSL
#define PICTOR_PROCEDURAL_TILE_MASONRY_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform TileMasonryParams {
    vec4  groutColorWidth;        // rgb = mortar/grout albedo,      a = groutWidth [0.02..0.20]
    vec4  gridParams;             // x = tilesX, y = tilesY, z = rowStagger (0=grid, 0.5=running bond), w = colorVariation [0..1]
    vec4  surfaceParams;          // x = tileRoughness, y = tileTiltRand [0..1], z = edgeChipInt [0..1], w = groutDirtInt [0..1]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = bevelWidth [0.02..0.2], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralTileMasonry(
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

    float tilesX  = max(gridParams.x > 0.0 ? gridParams.x : 6.0, 1.0);
    float tilesY  = max(gridParams.y > 0.0 ? gridParams.y : 12.0, 1.0);
    float stagger = clamp(gridParams.z, 0.0, 1.0);
    float colVar  = clamp(gridParams.w, 0.0, 1.0);

    vec2 scaled = vec2(fragUV.x * tilesX, fragUV.y * tilesY);
    float rowIdx = floor(scaled.y);
    scaled.x += mod(rowIdx, 2.0) * stagger;

    vec2 tileId = floor(scaled);
    vec2 f      = fract(scaled); // [0, 1]^2 inside each tile

    // Per-tile deterministic random attributes (hue/value shift + subtle surface tilt)
    vec2 rndA = procHash22(tileId + vec2(3.7, 11.3));
    vec2 rndB = procHash22(tileId + vec2(29.1, 5.9));

    float groutW = clamp(groutColorWidth.a > 0.0 ? groutColorWidth.a : 0.06, 0.015, 0.25);
    float bevelW = clamp(lodParams.z > 0.0 ? lodParams.z : 0.08, 0.015, 0.25);
    float chipInt = clamp(surfaceParams.z, 0.0, 1.0);

    // Edge distance in [0, 0.5], slightly chipped by high-freq noise along tile rim
    float chipNoise = procValueNoise2D(scaled * 9.5 + vec2(rndA.x * 13.0, rndA.y * 7.0));
    float chipOffset = (chipNoise - 0.5) * 0.055 * chipInt;
    float dL = f.x + chipOffset;
    float dR = (1.0 - f.x) + chipOffset;
    float dB = f.y + chipOffset;
    float dT = (1.0 - f.y) + chipOffset;

    float halfG = groutW * 0.5;
    float edgeX = min(dL, dR);
    float edgeY = min(dB, dT);
    float edgeMin = min(edgeX, edgeY);

    float isTile = smoothstep(halfG, halfG + 0.018, edgeMin);
    float bevelX = smoothstep(halfG, halfG + bevelW, edgeX);
    float bevelY = smoothstep(halfG, halfG + bevelW, edgeY);

    // Analytic bevel slope (clean crisp bevels on all 4 tile sides!) + subtle per-tile tilt
    float sx = 0.0;
    if (dL < halfG + bevelW && dL > halfG) sx = -1.0;
    else if (dR < halfG + bevelW && dR > halfG) sx = 1.0;
    float sy = 0.0;
    if (dB < halfG + bevelW && dB > halfG) sy = -1.0;
    else if (dT < halfG + bevelW && dT > halfG) sy = 1.0;

    float tiltAmp = clamp(surfaceParams.y, 0.0, 1.0) * 0.22;
    vec2 tileTilt = (rndB - 0.5) * tiltAmp;
    // Slight handmade glaze waviness across each ceramic tile
    float glazeWave = procValueNoise2D(scaled * 3.2 + rndA * 10.0) - 0.5;
    vec2 slope = vec2(sx, sy) * 1.15 * isTile + tileTilt * isTile + vec2(glazeWave, -glazeWave) * 0.14 * isTile;

    // Color variation per tile + dirty recessed grout
    float grimeCloud = procCloudFbm2D(fragUV * 4.2 + vec2(5.1, 8.3), 3);
    vec3 tileShift = vec3(1.0 + (rndA.x - 0.5) * 0.24 * colVar,
                          1.0 + (rndA.y - 0.5) * 0.20 * colVar,
                          1.0 + (rndB.x - 0.5) * 0.22 * colVar);
    vec3 tileCol = albedo * tileShift * (0.94 + 0.12 * glazeWave);
    // Subtle dark glaze pooling along bevel edge
    tileCol *= (0.90 + 0.10 * min(bevelX, bevelY));

    float groutDirt = clamp(surfaceParams.w, 0.0, 1.0);
    vec3 groutCol = groutColorWidth.rgb * mix(1.0, 0.45 + 0.65 * grimeCloud, groutDirt);

    vec3 finalCol = mix(groutCol, tileCol, isTile);
    float tileRough = clamp(surfaceParams.x > 0.0 ? surfaceParams.x : 0.22, 0.05, 0.92);
    tileRough = clamp(tileRough + (rndB.y - 0.5) * 0.10 * colVar, 0.05, 0.95);
    float finalRough = mix(0.94, tileRough, isTile);

    albedo    = mix(albedo, finalCol, lodWeight);
    roughness = mix(roughness, finalRough, lodWeight);
    metallic  = mix(metallic, metallic * isTile, lodWeight);
    ao        = mix(ao, ao * mix(0.58, 1.0, isTile), lodWeight);

    N = procBumpTBN(N, normalize(T), normalize(B), slope.x, slope.y, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_TILE_MASONRY_GLSL
