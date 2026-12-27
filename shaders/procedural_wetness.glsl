// Pictor — Procedural Rain Wetness, Puddles & Ripples Shader (Zero Textures, LOD-Gated)
// 雨濡れ・水たまり (鏡面化 roughness→0.04 + 多孔質暗化)・時間連動の雨粒波紋・
// 壁面の垂れる雨筋を GPU ALU のみで近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_wetness.frag / pbr_gi_wetness.frag)

#ifndef PICTOR_PROCEDURAL_WETNESS_GLSL
#define PICTOR_PROCEDURAL_WETNESS_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform WetnessParams {
    vec4  wetPuddleParams;        // x = wetness [0..1], y = puddleAmount [0..1], z = porosityDarken [0..1], w = worldScale
    vec4  rippleStreakParams;     // x = rippleIntensity [0..1], y = rippleSpeed, z = wallStreakInt [0..1], w = rainTimeOverride (>=0 overrides SceneParams.time)
    vec4  puddleTintParams;       // rgb = murky puddle tint, a = puddleMinRoughness [0.02..0.2]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = upThreshold [0..1], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Animated concentric raindrop ripples in a 2D Voronoi cell grid (zero textures)
float procRainRipples(vec2 xz, float t) {
    vec2 cellId = floor(xz);
    vec2 f = fract(xz);
    float rippleSum = 0.0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 h = procHash22(cellId + g);
            float phase = fract(t * (0.75 + 0.55 * h.x) + h.y);
            vec2 diff = g + h - f;
            float dist = length(diff);
            float radius = phase * 0.85;
            float ring = sin((dist - radius) * 34.0) * exp(-abs(dist - radius) * 14.0);
            float life = (1.0 - phase) * smoothstep(0.0, 0.08, phase);
            rippleSum += ring * life;
        }
    }
    return clamp(rippleSum, -1.0, 1.0);
}

void applyProceduralWetness(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    float sceneTime,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  N
) {
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float wetInt    = clamp(wetPuddleParams.x, 0.0, 1.0);
    float puddleAmt = clamp(wetPuddleParams.y, 0.0, 1.0);
    float streakInt = clamp(rippleStreakParams.z, 0.0, 1.0);
    if (wetInt <= 0.0001 && puddleAmt <= 0.0001 && streakInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float wScale  = max(wetPuddleParams.w, 0.1);
    float porous  = clamp(wetPuddleParams.z, 0.0, 1.0);
    float minR    = clamp(puddleTintParams.a > 0.0 ? puddleTintParams.a : 0.04, 0.02, 0.25);
    float t       = (rippleStreakParams.w >= 0.0) ? rippleStreakParams.w : sceneTime;
    float rSpeed  = max(rippleStreakParams.y, 0.1);

    float dampCloud = procCloudFbm3D(worldPos * wScale, octaves);
    float upMask    = smoothstep(clamp(lodParams.z, 0.1, 0.95) - 0.18, clamp(lodParams.z, 0.1, 0.95) + 0.12, N.y);
    float heightForBump = 0.0;

    // 1. General porous dampness darkening + glossy sheen
    float dampMask = clamp(smoothstep(0.18, 0.78, dampCloud + 0.45 * wetInt) * wetInt * lodWeight, 0.0, 1.0);
    float darken = 1.0 - porous * (1.0 - metallic) * 0.48 * dampMask;
    albedo    *= darken;
    roughness  = mix(roughness, min(roughness * 0.42, 0.28), dampMask);

    // 2. Vertical rain streaks / rivulets running down walls
    if (streakInt > 0.0001) {
        float wallMask = 1.0 - upMask;
        vec2 pStr = vec2((worldPos.x + worldPos.z) * wScale * 4.2, worldPos.y * wScale * 0.75 + t * rSpeed * 0.35);
        float riv = procCloudFbm2D(pStr + vec2(dampCloud * 0.8, 0.0), octaves);
        float streakMask = smoothstep(0.56, 0.76, riv) * wallMask * streakInt * lodWeight;
        roughness = mix(roughness, 0.08, streakMask);
        albedo   *= (1.0 - 0.24 * porous * streakMask);
        heightForBump += streakMask * 0.45;
    }

    // 3. Standing puddles on upward-facing surfaces + animated raindrop ripples
    if (puddleAmt > 0.0001 && upMask > 0.001) {
        float puddleNoise = procCloudFbm2D(worldPos.xz * (wScale * 0.65) + vec2(4.3, 9.1), octaves);
        float thresh = mix(0.82, 0.30, puddleAmt);
        float puddleMask = smoothstep(thresh, thresh + 0.08, puddleNoise) * upMask * lodWeight;

        if (puddleMask > 0.001) {
            // Flat mirror water normal blended with animated concentric raindrop ripples
            vec3 waterN = vec3(0.0, 1.0, 0.0);
            float ripInt = clamp(rippleStreakParams.x, 0.0, 1.0);
            if (ripInt > 0.001) {
                float rVal = procRainRipples(worldPos.xz * (wScale * 2.8), t * rSpeed);
                heightForBump += rVal * puddleMask * ripInt * 1.1;
            }
            N         = normalize(mix(N, waterN, puddleMask * 0.92));
            albedo    = mix(albedo, mix(albedo * 0.42, puddleTintParams.rgb, 0.35), puddleMask);
            roughness = mix(roughness, minR, puddleMask);
            metallic  = mix(metallic, 0.02, puddleMask);
        }
    }

    N = procPerturbNormal(worldPos, N, heightForBump, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_WETNESS_GLSL
