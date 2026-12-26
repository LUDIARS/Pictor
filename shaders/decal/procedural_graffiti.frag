// Pictor — Procedural Graffiti Decal Shader (Zero Textures, DecalSystem Compatible)
// スプレー落書き・タグ・垂れ・オーバースプレー霧・壁面剥がれを純 GPU ALU で描画。
// DecalSystem::register_material() で登録して使用 (decalTex は参照しない)。
//
// params[0]: rgb = メイン塗料色 (linear), a = スプレーシード / スタイル番号
// params[1]: x = 輪郭色シフト (hue/accent), y = 垂れ強度 [0..1], z = 経年剥がれ [0..1], w = 霧オーバースプレー [0..1]

#version 450
#extension GL_GOOGLE_include_directive : require

#include "decal_common.glsl"
#include "../procedural_noise.glsl"

void main() {
    DecalSample s;
    if (!decal_sample(s)) discard;

    vec3  paintColor = (dot(params[0].rgb, params[0].rgb) > 1e-4)
                       ? params[0].rgb
                       : vec3(0.92, 0.16, 0.24);
    float seed       = params[0].a;
    float accentHue  = params[1].x;
    float dripAmt    = clamp(params[1].y > 0.0 ? params[1].y : 0.55, 0.0, 1.0);
    float wearAmt    = clamp(params[1].z, 0.0, 1.0);
    float mistAmt    = clamp(params[1].w > 0.0 ? params[1].w : 0.45, 0.0, 1.0);

    vec2 uv = s.uv;
    vec2 p  = uv * 2.0 - 1.0; // [-1, 1]^2

    // Domain-warped cloud noise for organic spray jitter & wall texture bleed
    float cloud = procCloudFbm2D(uv * 5.2 + vec2(seed * 7.1, seed * 3.9), 4);
    vec2 jitter = vec2(cloud - 0.5, procValueNoise2D(uv * 11.0 + vec2(seed * 13.3)) - 0.5) * 0.08;
    vec2 pj = p + jitter;

    // 5 procedural graffiti tag strokes (wildstyle connected gesture driven by seed)
    float minD = 10.0;
    vec2 prev = vec2(-0.68, -0.15 + 0.25 * sin(seed * 2.3));
    for (int i = 0; i < 5; ++i) {
        float fi = float(i);
        float ang = seed * 3.17 + fi * 1.65;
        vec2 next = vec2(
            mix(-0.62, 0.68, (fi + 1.0) / 5.0) + 0.14 * cos(ang),
            0.38 * sin(ang * 1.45 + fi * 0.7)
        );
        // Curved wave modulation along stroke
        vec2 mid = 0.5 * (prev + next) + vec2(0.0, 0.18 * cos(ang * 2.1));
        minD = min(minD, procSegmentDist(pj, prev, mid));
        minD = min(minD, procSegmentDist(pj, mid, next));
        prev = next;
    }

    // Thick fill stroke + darker outline + fine spray spatter + gravity drips
    float strokeWidth = 0.11 + 0.03 * (cloud - 0.5);
    float fillMask    = 1.0 - smoothstep(strokeWidth * 0.55, strokeWidth, minD);
    float outlineMask = (1.0 - smoothstep(strokeWidth, strokeWidth + 0.055, minD)) * (1.0 - fillMask * 0.85);
    float mistMask    = exp(-minD * 4.5) * mistAmt * smoothstep(0.25, 0.85, cloud);

    // Gravity paint drips hanging downward (+v in decal UV)
    float dripMask = 0.0;
    if (dripAmt > 0.01) {
        float dripCol = procValueNoise2D(vec2(uv.x * 26.0 + seed * 5.7, 1.3));
        float dripLen = smoothstep(0.62, 0.92, dripCol) * 0.42 * dripAmt;
        vec2  pUp     = vec2(pj.x, pj.y - dripLen);
        float dUp     = procSegmentDist(pUp, vec2(-0.55, 0.0), vec2(0.55, 0.0));
        float nearTag = 1.0 - smoothstep(0.05, 0.35, minD);
        float fineCol = smoothstep(0.68, 0.82, procValueNoise2D(vec2(uv.x * 42.0 + seed, uv.y * 3.0)));
        dripMask = nearTag * fineCol * smoothstep(0.0, 0.15, dripLen) * (1.0 - smoothstep(0.2, 0.95, uv.y));
    }

    // Accent outline / shadow color
    vec3 outlineColor = mix(vec3(0.03, 0.03, 0.04),
                            0.5 + 0.5 * cos(vec3(0.0, 2.094, 4.188) + accentHue * 6.2831),
                            clamp(abs(accentHue), 0.0, 1.0) * 0.65);

    // Subtle spray grain + aged wall-bleed erosion
    float grain = procValueNoise2D(uv * 54.0 + vec2(seed * 19.0));
    float wearMask = 1.0 - wearAmt * smoothstep(0.45, 0.78, procCloudFbm2D(uv * 9.5 + vec2(seed), 3));
    float edgeFade = 1.0 - smoothstep(0.82, 0.98, max(abs(p.x), abs(p.y)));

    float alpha = max(max(fillMask, outlineMask), max(mistMask * 0.55, dripMask * 0.85));
    alpha *= (0.86 + 0.14 * grain) * wearMask * edgeFade * opacity * s.fade;
    if (alpha <= 0.005) discard;

    vec3 col = mix(outlineColor, paintColor * (0.88 + 0.24 * cloud), clamp(fillMask + dripMask, 0.0, 1.0));
    col = mix(col, paintColor * 0.85, mistMask * (1.0 - fillMask) * 0.5);
    outColor = vec4(col, clamp(alpha, 0.0, 1.0));
}
