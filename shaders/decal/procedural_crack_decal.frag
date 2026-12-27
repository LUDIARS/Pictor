// Pictor — Procedural Surface Crack & Fissure Decal Shader (Zero Textures)
// 道路アスファルト・コンクリート壁面の経年亀裂・地震/怪獣足音クラックを
// テクスチャ 0 枚・純 GPU ALU (主亀裂 + 分岐 Voronoi 網 + 縁欠け) で描画。
// DecalSystem::register_material() 互換。
//
// params[0]: x = crackWidth [0.005..0.05], y = branchAmount [0..1], z = chipSpread [0..1], w = seed
// params[1]: rgb = chipped edge color (linear), a = depthDarkness [0..1]

#version 450
#extension GL_GOOGLE_include_directive : require

#include "decal_common.glsl"
#include "../procedural_noise.glsl"

void main() {
    DecalSample s;
    if (!decal_sample(s)) discard;

    float baseWidth   = clamp(params[0].x > 0.0 ? params[0].x : 0.018, 0.005, 0.06);
    float branchAmt   = clamp(params[0].y > 0.0 ? params[0].y : 0.78, 0.0, 1.0);
    float chipSpread  = clamp(params[0].z > 0.0 ? params[0].z : 0.60, 0.0, 1.0);
    float seed        = params[0].w;
    vec3  chipColor   = (dot(params[1].rgb, params[1].rgb) > 1e-4)
                        ? params[1].rgb
                        : vec3(0.42, 0.40, 0.37);
    float depthDark   = clamp(params[1].a > 0.0 ? params[1].a : 0.90, 0.0, 1.0);

    vec2 p = s.uv * 2.0 - 1.0; // [-1, 1]^2
    float r = length(p);

    // Jagged domain-warped coordinates for primary fault line running across decal
    float fbm1 = procCloudFbm2D(s.uv * 5.2 + vec2(seed * 6.7, seed * 2.9), 4);
    float fbm2 = procCloudFbm2D(s.uv * 13.5 + vec2(seed * 11.3, 4.1), 3);

    // Primary jagged fissure (tapers naturally at both ends)
    float jagY = (fbm1 - 0.5) * 0.42 + (fbm2 - 0.5) * 0.14;
    float endTaper = 1.0 - smoothstep(0.62, 0.94, abs(p.x));
    float mainDist = abs(p.y - jagY);
    float wMain = baseWidth * (0.45 + 0.95 * endTaper) * (0.7 + 0.6 * fbm2);
    float mainCrack = (1.0 - smoothstep(wMain * 0.35, wMain, mainDist)) * endTaper;
    float mainChip  = (1.0 - smoothstep(wMain, wMain * (2.6 + 2.4 * chipSpread), mainDist))
                    * endTaper * smoothstep(0.32, 0.75, fbm2);

    // Secondary branching fissures splitting off the primary fault via Voronoi F2-F1
    vec2  pVor = (s.uv + vec2((fbm1 - 0.5) * 0.12, (fbm2 - 0.5) * 0.10)) * 5.4 + vec2(seed * 4.3, seed * 8.1);
    vec2  c1   = procCellular2D(pVor);
    vec2  c2   = procCellular2D(pVor * 2.1 + vec2(9.2, 3.7));
    float proximity = exp(-mainDist * 3.1) * (1.0 - smoothstep(0.55, 0.95, r));
    float subLine1  = (1.0 - smoothstep(0.008, 0.055, c1.y)) * proximity * branchAmt;
    float subLine2  = (1.0 - smoothstep(0.006, 0.038, c2.y)) * proximity * branchAmt * 0.65;
    float subChip   = (1.0 - smoothstep(0.04, 0.11, c1.y)) * proximity * branchAmt * chipSpread * 0.55;

    float fissure = clamp(max(mainCrack, max(subLine1, subLine2)), 0.0, 1.0);
    float chipped = clamp(max(mainChip, subChip) * (1.0 - fissure * 0.65), 0.0, 1.0);

    float edgeFade = 1.0 - smoothstep(0.84, 1.0, r);
    float alpha = clamp(max(fissure, chipped * 0.72) * edgeFade * opacity * s.fade, 0.0, 1.0);
    if (alpha <= 0.005) discard;

    vec3 deepVoid = vec3(0.015, 0.014, 0.013) * (1.1 - 0.85 * depthDark);
    vec3 rimCol   = chipColor * (0.72 + 0.45 * fbm2);
    vec3 col      = mix(rimCol, deepVoid, smoothstep(0.15, 0.65, fissure));

    outColor = vec4(col, alpha);
}
