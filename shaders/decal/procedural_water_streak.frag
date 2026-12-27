// Pictor — Procedural Water / Oil Drip Streak Decal Shader (Zero Textures)
// 窓枠下・換気扇下・看板ボルト下に投影する雨だれ・油汚れ・サビ垂れストリークを
// テクスチャ 0 枚・純 GPU ALU で描画。DecalSystem::register_material() 互換。
//
// params[0]: rgb = linear grime/streak color, a = seed
// params[1]: x = strandCount [3..14], y = streakLength [0.2..1.0], z = oilySheen [0..1], w = grimeDensity [0..1]

#version 450
#extension GL_GOOGLE_include_directive : require

#include "decal_common.glsl"
#include "../procedural_noise.glsl"

void main() {
    DecalSample s;
    if (!decal_sample(s)) discard;

    vec3  stainCol   = (dot(params[0].rgb, params[0].rgb) > 1e-4)
                       ? params[0].rgb
                       : vec3(0.055, 0.050, 0.042);
    float seed       = params[0].a;
    float strands    = clamp(params[1].x > 0.0 ? params[1].x : 8.0, 3.0, 14.0);
    float maxLen     = clamp(params[1].y > 0.0 ? params[1].y : 0.85, 0.2, 1.0);
    float oilySheen  = clamp(params[1].z, 0.0, 1.0);
    float density    = clamp(params[1].w > 0.0 ? params[1].w : 0.78, 0.05, 1.0);

    vec2 uv = s.uv; // y = 0 (top ledge) -> y = 1 (bottom drip tip)
    float cloud = procCloudFbm2D(vec2(uv.x * 4.5, uv.y * 2.2) + vec2(seed * 7.3, seed * 3.1), 4);
    float fine  = procValueNoise2D(uv * vec2(26.0, 9.0) + vec2(seed * 11.7, 2.3));

    // Top ledge accumulation bar (under window sill / AC unit)
    float horizFade = smoothstep(0.04, 0.16, uv.x) * (1.0 - smoothstep(0.84, 0.96, uv.x));
    float topBand   = (1.0 - smoothstep(0.04, 0.22 + 0.10 * cloud, uv.y)) * horizFade;

    // Multi-strand downward gravity drips with varying reach & organic wobble
    float dripAccum = 0.0;
    int count = int(floor(strands + 0.5));
    for (int i = 0; i < 14; ++i) {
        if (i >= count) break;
        float fi = float(i);
        vec2 rnd = procHash22(vec2(fi + seed * 19.3, seed * 5.7 + 1.3));
        float cx = mix(0.12, 0.88, (fi + 0.25 + 0.50 * rnd.x) / strands);
        float len = maxLen * (0.38 + 0.62 * rnd.y);
        float width = mix(0.018, 0.052, rnd.x) * (1.0 - 0.55 * clamp(uv.y / max(len, 0.05), 0.0, 1.0));

        float wobble = (procValueNoise2D(vec2(uv.y * 6.5 + fi * 3.1, seed + fi)) - 0.5) * 0.042;
        float dx = abs(uv.x - (cx + wobble));
        float body = 1.0 - smoothstep(width * 0.15, width * 1.45, dx);
        float vMask = smoothstep(0.02, 0.12, uv.y) * (1.0 - smoothstep(len * 0.35, len, uv.y));
        float breakup = 0.45 + 0.55 * procCloudFbm2D(vec2(uv.x * 11.0 + fi, uv.y * 4.5 + seed), 3);
        // Subtle pooling drop near the tapered tip
        float tipBulb = exp(-pow((uv.y - len * 0.86) / 0.055, 2.0)) * body * 0.25;
        dripAccum = max(dripAccum, (body * vMask * breakup) * (0.65 + 0.35 * rnd.y) + tipBulb);
    }

    // Broad cloudy runoff veil behind individual drips
    float veil = (1.0 - smoothstep(0.06, maxLen * (0.55 + 0.35 * cloud), uv.y))
               * horizFade * smoothstep(0.28, 0.78, cloud) * 0.60;

    float stainMask = clamp(max(topBand * 0.78, max(dripAccum * 0.85, veil)) * (0.65 + 0.50 * fine) * density, 0.0, 1.0);
    float edgeFade  = smoothstep(0.0, 0.06, uv.y) * (1.0 - smoothstep(0.92, 1.0, uv.y));
    float alpha = clamp(stainMask * edgeFade * opacity * s.fade * 0.88, 0.0, 1.0);
    if (alpha <= 0.005) discard;

    // Darker core in thick drips, lighter dusty runoff on outer veil
    vec3 coreCol = stainCol * (0.55 + 0.60 * (1.0 - dripAccum));
    vec3 col = mix(stainCol * 1.45, coreCol, clamp(dripAccum * 1.2 + topBand * 0.6, 0.0, 1.0));
    // Optional oily vent sheen tint (subtle dark blue-amber cast)
    if (oilySheen > 0.001) {
        vec3 oilCast = vec3(0.04, 0.055, 0.07) * (0.5 + 0.5 * sin(cloud * 10.0));
        col = mix(col, col * 0.65 + oilCast, oilySheen * clamp(topBand + dripAccum * 0.7, 0.0, 1.0));
    }

    outColor = vec4(col, alpha);
}
