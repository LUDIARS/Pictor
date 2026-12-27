// Pictor — Procedural Explosion Blast Char / Soot Decal Shader (Zero Textures)
// 爆発による焦げ (中心クレーター煤・放射状爆風スス筋・雲状FBM焦げリング・外周灰かぶり) を
// テクスチャを生成せず純 GPU ALU で描画。DecalSystem::register_material() で登録して使用。
//
// params[0]: x = 爆風半径 [0.2..1.0], y = 放射筋の鋭さ [0..1], z = 残り火強度 [0..2], w = シード
// params[1]: rgb = 灰/焦げ色シフト (linear), a = 中心クレーター暗さ [0..1]

#version 450
#extension GL_GOOGLE_include_directive : require

#include "decal_common.glsl"
#include "../procedural_noise.glsl"

void main() {
    DecalSample s;
    if (!decal_sample(s)) discard;

    float blastRadius = clamp(params[0].x > 0.0 ? params[0].x : 0.85, 0.2, 1.0);
    float raySharp    = clamp(params[0].y > 0.0 ? params[0].y : 0.70, 0.0, 1.0);
    float emberInt    = max(params[0].z, 0.0);
    float seed        = params[0].w;
    vec3  ashTint     = (dot(params[1].rgb, params[1].rgb) > 1e-4)
                        ? params[1].rgb
                        : vec3(0.14, 0.13, 0.12);
    float craterDark  = clamp(params[1].a > 0.0 ? params[1].a : 0.85, 0.0, 1.0);

    vec2  p    = s.uv * 2.0 - 1.0; // [-1, 1]^2
    float lenP = length(p);
    float r    = lenP / blastRadius;
    vec2  dir  = (lenP > 1e-4) ? (p / lenP) : vec2(1.0, 0.0);

    // Seamless circular-domain cloud FBM for explosive outward soot streaks (no -PI/+PI seam)
    vec2  polarP = dir * 3.1 + vec2(r * 1.15 + seed * 4.1, seed * 2.7 - r * 0.65);
    float rayCloud = procCloudFbm2D(polarP, 4);
    float billow   = procCloudFbm2D(s.uv * 5.8 + vec2(seed * 8.3, seed * 3.7), 4);
    vec2  cells    = procCellular2D(s.uv * 11.0 + vec2(billow * 1.2));

    float streakFactor = mix(1.0, 0.45 + 1.15 * rayCloud, raySharp);
    float radialDist   = r / max(streakFactor, 0.25);

    // Layered blast zones: carbonized center -> blast soot rays -> dusty outer ash ring
    float centerChar = 1.0 - smoothstep(0.08, 0.48 + 0.18 * billow, radialDist);
    float sootRays   = (1.0 - smoothstep(0.25, 0.96, radialDist)) * smoothstep(0.22, 0.78, billow * 0.65 + rayCloud * 0.45);
    float ashRing    = (1.0 - smoothstep(0.55, 1.05, r)) * smoothstep(0.32, 0.80, billow) * (1.0 - centerChar * 0.7);

    // Optional smoldering embers trapped in crater fractures
    float emberMask = (1.0 - smoothstep(0.02, 0.14, cells.y)) * centerChar * smoothstep(0.45, 0.82, billow);

    float edgeFade = 1.0 - smoothstep(0.84, 1.0, length(p));
    float alpha = clamp(max(centerChar, max(sootRays * 0.88, ashRing * 0.48))
                        * edgeFade * opacity * s.fade, 0.0, 1.0);
    if (alpha <= 0.005) discard;

    vec3 deepCarbon = vec3(0.015, 0.014, 0.015) * (1.15 - 0.8 * craterDark);
    vec3 midSoot    = vec3(0.045, 0.040, 0.038) * (0.75 + 0.45 * billow);
    vec3 col = mix(ashTint * (0.75 + 0.35 * billow), midSoot, clamp(sootRays * 1.2, 0.0, 1.0));
    col = mix(col, deepCarbon, clamp(centerChar, 0.0, 1.0));

    if (emberInt > 0.001) {
        col += vec3(1.0, 0.32, 0.05) * (emberMask * emberInt);
    }
    outColor = vec4(col, alpha);
}
