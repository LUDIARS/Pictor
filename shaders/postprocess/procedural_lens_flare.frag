// Pictor — Procedural Lens Flare Fullscreen Pass (Zero Dirt/Bokeh Textures)
// 既存の lens_flare.frag と同じ descriptor (set=0, binding=0 bloomTex) &
// push_constant (LensFlarePC) 契約を維持しつつ、レンズ汚れ・六角スターバースト・
// アナモルフィック筋・色収差ゴースト・回折ハローをすべて GPU プロシージャル計算で生成する。

#version 450
#extension GL_GOOGLE_include_directive : require

#include "../procedural_noise.glsl"

layout(location = 0) in  vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D bloomTex;

layout(push_constant) uniform LensFlarePC {
    float intensity;
    float ghost_spacing;
    float halo_radius;
    float halo_intensity;
    uint  ghost_count;      // 上限 8
    float texel_x;
    float texel_y;
    float anamorphic_strength; // 0..1 (既存 _pad0 を後方互換拡張、0 でも既定フレア動作)
};

// Chromatic RGB radial sample of bloomTex for spectral dispersion
vec3 sampleChromaticBloom(vec2 uv, vec2 dir, float dispersion) {
    vec2 uvR = clamp(uv + dir * dispersion, vec2(0.0), vec2(1.0));
    vec2 uvG = clamp(uv,                    vec2(0.0), vec2(1.0));
    vec2 uvB = clamp(uv - dir * dispersion, vec2(0.0), vec2(1.0));
    return vec3(
        texture(bloomTex, uvR).r,
        texture(bloomTex, uvG).g,
        texture(bloomTex, uvB).b
    );
}

// 6-blade hexagonal aperture starburst & spectral diffraction weight
float proceduralStarburst(vec2 centeredUV) {
    float angle = atan(centeredUV.y, centeredUV.x);
    float dist  = length(centeredUV);
    float blades6 = pow(abs(cos(angle * 3.0)), 14.0);
    float blades12 = pow(abs(cos(angle * 6.0 + 0.5236)), 24.0) * 0.45;
    float radial = exp(-dist * 5.5);
    return (blades6 + blades12) * radial;
}

// Pure-GPU cloud-FBM + cellular lens dust / micro-bokeh mask (zero dirt texture)
float proceduralLensDust(vec2 uv) {
    float cloud = procCloudFbm2D(uv * 5.5 + vec2(3.1, 7.4), 3);
    vec2  cells = procCellular2D(uv * 11.0 + vec2(cloud * 0.6));
    float bokeh = 1.0 - smoothstep(0.08, 0.24, cells.x);
    return clamp(cloud * 0.55 + bokeh * 0.75, 0.0, 1.0);
}

void main() {
    vec3 bloom = texture(bloomTex, inUV).rgb;
    if (intensity <= 0.0) {
        outColor = vec4(bloom, 1.0);
        return;
    }

    vec2 centered = inUV - vec2(0.5);
    vec2 flipUV   = vec2(1.0) - inUV;
    vec2 toCenter = (vec2(0.5) - flipUV) * ghost_spacing;
    vec2 radialDir = normalize(centered + vec2(1e-5));
    float radialDist = length(centered);

    vec3 flare = vec3(0.0);

    // 1. Chromatic Ghost Chain (with procedural hexagonal iris tint)
    uint ghosts = min(ghost_count, 8u);
    for (uint i = 0u; i < ghosts; ++i) {
        float fi = float(i);
        vec2 uv = flipUV + toCenter * fi;
        float distCenter = length(vec2(0.5) - uv);
        float w = clamp(1.0 - distCenter * 1.41421356, 0.0, 1.0);
        w = w * w;

        // Subtle spectral tint shifting along optical axis
        vec3 irisTint = 0.55 + 0.45 * cos(vec3(0.0, 2.094, 4.188) + fi * 0.85 + radialDist * 2.5);
        float disp = (0.004 + 0.002 * fi) * max(texel_x * 640.0, 0.5);
        flare += sampleChromaticBloom(uv, radialDir, disp) * irisTint * w;
    }
    flare /= float(max(ghosts, 1u));

    // 2. Spectral Diffraction Halo Ring
    if (halo_intensity > 0.0) {
        vec2 haloUV = inUV - radialDir * halo_radius;
        float ring = clamp(1.0 - abs(radialDist - halo_radius) * 6.5, 0.0, 1.0);
        ring = ring * ring;
        vec3 haloSample = sampleChromaticBloom(haloUV, radialDir, 0.018);
        flare += haloSample * ring * halo_intensity * 1.4;
    }

    // 3. Procedural Anamorphic Horizontal Streak (13-tap wide cinema/Shibuya neon smear)
    float anam = (anamorphic_strength > 0.0) ? anamorphic_strength : 0.45;
    vec3 streak = vec3(0.0);
    for (int k = -6; k <= 6; ++k) {
        float fk = float(k);
        vec2 suv = vec2(clamp(inUV.x + fk * 0.036, 0.0, 1.0), inUV.y);
        float sw = exp(-abs(fk) * 0.34);
        streak += texture(bloomTex, suv).rgb * sw;
    }
    streak *= (1.0 / 5.4) * vec3(0.45, 0.78, 1.25) * anam;
    flare += streak * 0.55;

    // 4. Local 6-Blade Hexagonal Starburst (6 radial diffraction axes around every bright source)
    vec3 starRays = vec3(0.0);
    const vec2 starDirs[3] = vec2[3](
        vec2(1.0, 0.0),
        vec2(0.5, 0.8660254),
        vec2(-0.5, 0.8660254)
    );
    for (int d = 0; d < 3; ++d) {
        vec2 dir = starDirs[d];
        for (int k = -4; k <= 4; ++k) {
            if (k == 0) continue;
            float fk = float(k);
            vec2 suv = clamp(inUV + dir * (fk * 0.022), vec2(0.0), vec2(1.0));
            float w = exp(-abs(fk) * 0.58);
            starRays += texture(bloomTex, suv).rgb * w;
        }
    }
    starRays *= (1.0 / 9.0);

    // 5. Screen-space aperture starburst & procedural lens dust modulation
    float star = proceduralStarburst(centered);
    float dust = proceduralLensDust(inUV);
    flare = (flare + starRays * 0.65) * (0.78 + 0.48 * dust);
    flare += bloom * star * (0.45 + 0.35 * dust);

    outColor = vec4(bloom + flare * intensity, 1.0);
}
