// Pictor — Procedural Energy Beam Scorch / Molten Trail Decal Shader (Zero Textures)
// 怪獣の熱線・ビームによる高熱溶融溝・炭化黒縁・赤熱/白熱の残光コアを純 GPU ALU で描画。
// DecalSystem::register_material() で登録して使用 (decalTex は参照しない)。
//
// params[0]: x = トレイル幅 [0.05..0.5], y = 残光ヒート強度 [0..3], z = 炭化エッジ広がり [0..1], w = シード
// params[1]: rgb = 残光エミッシブ色 (linear, 既定 オレンジ白熱), a = 冷却度 [0=灼熱 .. 1=完全冷却]

#version 450
#extension GL_GOOGLE_include_directive : require

#include "decal_common.glsl"
#include "../procedural_noise.glsl"

void main() {
    DecalSample s;
    if (!decal_sample(s)) discard;

    float trailW    = clamp(params[0].x > 0.0 ? params[0].x : 0.22, 0.05, 0.55);
    float heatGlow  = max(params[0].y > 0.0 ? params[0].y : 1.6, 0.0);
    float charSpread = clamp(params[0].z > 0.0 ? params[0].z : 0.70, 0.05, 1.0);
    float seed      = params[0].w;
    vec3  emberCol  = (dot(params[1].rgb, params[1].rgb) > 1e-4)
                      ? params[1].rgb
                      : vec3(1.0, 0.36, 0.06);
    float coolDown  = clamp(params[1].a, 0.0, 1.0);

    vec2  p     = s.uv * 2.0 - 1.0; // Beam streak runs along X [-1, 1]
    float cloud = procCloudFbm2D(vec2(s.uv.x * 4.5, s.uv.y * 8.5) + vec2(seed * 6.3, seed * 2.7), 4);
    vec2  cells = procCellular2D(s.uv * 14.0 + vec2(cloud * 1.6));

    // Slightly sinuous molten groove along X with tapered start/end
    float endTaper = 1.0 - smoothstep(0.62, 0.96, abs(p.x));
    float grooveY  = 0.08 * sin(p.x * 3.8 + seed * 4.0) + (cloud - 0.5) * 0.14;
    float dAxis    = abs(p.y - grooveY);

    // Three concentric thermal bands: superheated molten core -> vitrified crust -> charred soot halo
    float coreMask  = (1.0 - smoothstep(trailW * 0.18, trailW * 0.58, dAxis)) * endTaper;
    float crustMask = (1.0 - smoothstep(trailW * 0.45, trailW * 1.15, dAxis)) * endTaper;
    float charOuter = trailW * (1.35 + 1.45 * charSpread) + 0.16 * cloud;
    float charMask  = (1.0 - smoothstep(trailW * 0.6, charOuter, dAxis)) * smoothstep(0.20, 0.78, cloud) * endTaper;

    // Thermal cooling fractures inside the vitrified core glow hotter than surface crust
    float glowCrack = (1.0 - smoothstep(0.03, 0.18, cells.y)) * crustMask;
    float hotMask   = clamp(max(coreMask * (0.65 + 0.35 * cloud), glowCrack * 0.95) * (1.0 - coolDown), 0.0, 1.0);

    float edgeFade = 1.0 - smoothstep(0.84, 0.99, max(abs(p.x), abs(p.y)));
    float alpha = clamp(max(crustMask, charMask * 0.88) * edgeFade * opacity * s.fade, 0.0, 1.0);
    if (alpha <= 0.005) discard;

    vec3 charColor  = vec3(0.022, 0.020, 0.022);
    vec3 crustColor = vec3(0.075, 0.068, 0.065) * (0.75 + 0.4 * cells.x);
    vec3 baseCol    = mix(charColor, crustColor, crustMask);

    // HDR emissive white-hot center fading to orange-red embers
    vec3 whiteCore  = mix(emberCol, vec3(1.0, 0.92, 0.75), smoothstep(0.55, 0.95, hotMask));
    vec3 finalCol   = baseCol + whiteCore * (hotMask * hotMask * heatGlow);
    outColor = vec4(finalCol, alpha);
}
