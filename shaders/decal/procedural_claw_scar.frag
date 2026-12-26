// Pictor — Procedural Kaiju Claw Scar / Gouge Decal Shader (Zero Textures)
// 怪獣との戦いによる爪痕・深い裂傷・コンクリート/鉄板のめくれを純 GPU ALU で描画。
// DecalSystem::register_material() で登録して使用 (decalTex は参照しない)。
//
// params[0]: x = 爪本数 (2..5, 既定 3), y = 傷の深さ/暗さ [0..1], z = 曲率 [-1..1], w = シード
// params[1]: rgb = 欠けた下地/めくれ縁色 (linear), a = 縁の粉砕広がり [0..1]

#version 450
#extension GL_GOOGLE_include_directive : require

#include "decal_common.glsl"
#include "../procedural_noise.glsl"

void main() {
    DecalSample s;
    if (!decal_sample(s)) discard;

    int   clawCount = clamp(int(round(params[0].x > 0.5 ? params[0].x : 3.0)), 2, 5);
    float depthAmt  = clamp(params[0].y > 0.0 ? params[0].y : 0.85, 0.1, 1.0);
    float curvature = clamp(params[0].z, -1.0, 1.0);
    float seed      = params[0].w;
    vec3  rimColor  = (dot(params[1].rgb, params[1].rgb) > 1e-4)
                      ? params[1].rgb
                      : vec3(0.32, 0.30, 0.27);
    float chipSpread = clamp(params[1].a > 0.0 ? params[1].a : 0.55, 0.0, 1.0);

    vec2 p = s.uv * 2.0 - 1.0; // [-1, 1]^2, claw runs along X with slight arc
    float cloud = procCloudFbm2D(s.uv * 8.5 + vec2(seed * 5.3, seed * 2.1), 4);
    vec2  cells = procCellular2D(s.uv * 16.0 + vec2(cloud * 1.4));

    float deepGouge = 0.0;
    float chipRim   = 0.0;

    float spacing = 0.34 / float(max(clawCount - 1, 1)) * 2.0;
    for (int i = 0; i < 5; ++i) {
        if (i >= clawCount) break;
        float fi = float(i) - 0.5 * float(clawCount - 1);
        float yOffset = fi * spacing;
        float lenScale = 1.0 - 0.14 * abs(fi);

        // Curved claw slash centerline
        float arcY = yOffset + curvature * 0.28 * (p.x * p.x - 0.35)
                   + 0.04 * sin(p.x * 5.0 + seed + fi * 1.7);
        float taper = clamp(1.0 - abs(p.x) / (0.86 * lenScale), 0.0, 1.0);
        taper = pow(taper, 0.55);

        float widthCore = (0.048 + 0.018 * (cloud - 0.5)) * taper;
        float dLine = abs(p.y - arcY) + (cells.x - 0.5) * 0.022;

        float gouge = (1.0 - smoothstep(widthCore * 0.35, widthCore, dLine)) * smoothstep(0.0, 0.12, taper);
        float rimW  = widthCore + 0.065 * chipSpread * taper;
        float rim   = (1.0 - smoothstep(widthCore, rimW, dLine)) * smoothstep(0.25, 0.78, cloud + 0.2 * (1.0 - cells.y));

        deepGouge = max(deepGouge, gouge);
        chipRim   = max(chipRim, rim);
    }

    // Stress micro-cracks radiating slightly off the gouge edge
    float microCrack = (1.0 - smoothstep(0.02, 0.07, cells.y)) * chipRim * 0.65;
    float edgeFade   = 1.0 - smoothstep(0.84, 0.99, max(abs(p.x), abs(p.y)));

    float alpha = clamp(max(deepGouge, max(chipRim * 0.72, microCrack)) * edgeFade * opacity * s.fade, 0.0, 1.0);
    if (alpha <= 0.005) discard;

    // Deep shadowed gouge interior vs bright fractured concrete/metal rim
    vec3 coreColor = vec3(0.025, 0.022, 0.020) * (1.15 - 0.85 * depthAmt);
    vec3 crackedRim = rimColor * (0.72 + 0.45 * cloud);
    vec3 col = mix(crackedRim, coreColor, clamp(deepGouge * 1.15 + microCrack * 0.7, 0.0, 1.0));
    outColor = vec4(col, alpha);
}
