// Pictor — Procedural Bullet Hole / Impact Crater Decal Shader (Zero Textures)
// 弾痕 (中心貫通孔・放射状ひび割れ・コンクリート/金属欠けリム・硝煙スス) を純 GPU ALU で描画。
// DecalSystem::register_material() で登録して使用 (decalTex は参照しない)。
//
// params[0]: x = 弾痕半径 [0.05..0.45], y = ひび割れ強度 [0..1], z = 硝煙スス強度 [0..1], w = シード
// params[1]: rgb = 欠け縁カラー (linear), a = 金属めくれハイライト [0..1]

#version 450
#extension GL_GOOGLE_include_directive : require

#include "decal_common.glsl"
#include "../procedural_noise.glsl"

void main() {
    DecalSample s;
    if (!decal_sample(s)) discard;

    float holeRadius = clamp(params[0].x > 0.0 ? params[0].x : 0.18, 0.05, 0.45);
    float crackAmt   = clamp(params[0].y > 0.0 ? params[0].y : 0.80, 0.0, 1.0);
    float sootAmt    = clamp(params[0].z > 0.0 ? params[0].z : 0.65, 0.0, 1.0);
    float seed       = params[0].w;
    vec3  chipColor  = (dot(params[1].rgb, params[1].rgb) > 1e-4)
                       ? params[1].rgb
                       : vec3(0.36, 0.34, 0.31);
    float metalRim   = clamp(params[1].a, 0.0, 1.0);

    vec2  p     = s.uv * 2.0 - 1.0; // [-1, 1]^2
    float r     = length(p);
    float angle = atan(p.y, p.x);

    float cloud = procCloudFbm2D(s.uv * 7.5 + vec2(seed * 4.7, seed * 9.1), 4);
    vec2  cells = procCellular2D(s.uv * 12.0 + vec2(seed * 3.1));

    // Irregular penetration hole
    float holeWarp = (cloud - 0.5) * 0.09 + (cells.x - 0.5) * 0.04;
    float holeMask = 1.0 - smoothstep(holeRadius * 0.65, holeRadius + holeWarp, r);

    // Chipped crater rim around the penetration pit
    float rimOuter = holeRadius * 2.15 + 0.08 * cloud;
    float rimMask  = (1.0 - smoothstep(holeRadius, rimOuter, r)) * (1.0 - holeMask * 0.7);
    rimMask *= smoothstep(0.25, 0.75, cloud + 0.25);

    // Radial Voronoi + angular fracture cracks radiating from center
    float rayFreq  = 7.0 + fract(seed * 3.7) * 5.0;
    float rayWave  = abs(sin(angle * rayFreq + cloud * 3.2 + seed * 6.0));
    float rayCrack = (1.0 - smoothstep(0.02, 0.14, rayWave)) * (1.0 - smoothstep(holeRadius, 0.88, r));
    float vorCrack = (1.0 - smoothstep(0.015, 0.065, cells.y)) * (1.0 - smoothstep(holeRadius * 0.8, 0.78, r));
    float crackMask = clamp(max(rayCrack * 0.85, vorCrack) * crackAmt, 0.0, 1.0);

    // Gunpowder soot halo
    float sootMask = exp(-r * 3.0) * smoothstep(0.22, 0.82, cloud) * sootAmt;
    float edgeFade = 1.0 - smoothstep(0.80, 0.98, r);

    float alpha = clamp(max(max(holeMask, rimMask * 0.85), max(crackMask * 0.9, sootMask * 0.7))
                        * edgeFade * opacity * s.fade, 0.0, 1.0);
    if (alpha <= 0.005) discard;

    // Color layering: soot -> chipped concrete / curled bright steel rim -> deep dark bore + cracks
    vec3 sootCol  = vec3(0.04, 0.038, 0.036);
    vec3 rimTint  = mix(chipColor * (0.75 + 0.4 * cloud), vec3(0.62, 0.64, 0.68), metalRim * 0.7);
    vec3 boreCol  = vec3(0.012, 0.012, 0.014);

    vec3 col = mix(sootCol, rimTint, clamp(rimMask, 0.0, 1.0));
    col = mix(col, boreCol, clamp(holeMask + crackMask * 0.85, 0.0, 1.0));
    outColor = vec4(col, alpha);
}
