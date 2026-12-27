// Pictor — Procedural Glass & Acrylic Weathering Shader (Zero Textures, LOD-Gated)
// ガラス・アクリルの経年劣化 (サッシ際の白曇り・水垢スポット/垂れ・
// Cellular結露水滴と重力垂れ・細かな擦り傷) を GPU ALU のみで近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_glass_weathering.frag / pbr_gi_glass_weathering.frag)

#ifndef PICTOR_PROCEDURAL_GLASS_WEATHERING_GLSL
#define PICTOR_PROCEDURAL_GLASS_WEATHERING_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform GlassWeatheringParams {
    vec4  hazeScaleColorInt;      // rgb = milky limescale/frost color, a = hazeIntensity [0..1]
    vec4  dropletScratchParams;   // x = worldScale, y = dropletIntensity [0..1], z = waterSpotInt [0..1], w = scratchInt [0..1]
    vec4  edgeFrostParams;        // x = edgeFrameBias [0..1], y = dropletScale, z = condensationStreak [0..1], w = pad
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = pad, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralGlassWeathering(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  N
) {
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float hazeInt    = clamp(hazeScaleColorInt.a, 0.0, 1.0);
    float dropInt    = clamp(dropletScratchParams.y, 0.0, 1.0);
    float spotInt    = clamp(dropletScratchParams.z, 0.0, 1.0);
    float scratchInt = clamp(dropletScratchParams.w, 0.0, 1.0);
    if (hazeInt <= 0.0001 && dropInt <= 0.0001 && spotInt <= 0.0001 && scratchInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float wScale  = max(dropletScratchParams.x, 0.1);
    float dScale  = max(edgeFrostParams.y > 0.0 ? edgeFrostParams.y : 6.0, 1.0);
    float edgeBias = clamp(edgeFrostParams.x, 0.0, 1.0);

    vec3 p = worldPos * wScale;
    float cloud = procCloudFbm3D(p, octaves);
    float heightForBump = 0.0;

    // Distance to nearest UV pane border (stronger dust/limescale near window sash)
    vec2 uvEdge = min(fragUV, 1.0 - fragUV);
    float borderDist = min(uvEdge.x, uvEdge.y);
    float frameMask  = mix(1.0, 0.35 + 1.15 * (1.0 - smoothstep(0.0, 0.24, borderDist)), edgeBias);

    // 1. Milky haze / dust film & condensation frost
    if (hazeInt > 0.0001) {
        float hazeMask = clamp(smoothstep(0.28, 0.80, cloud * frameMask) * hazeInt * lodWeight, 0.0, 1.0);
        albedo    = mix(albedo, hazeScaleColorInt.rgb, hazeMask * 0.52);
        roughness = mix(roughness, 0.68, hazeMask);
    }

    // 2. Dried mineral water spots & limescale rings
    if (spotInt > 0.0001) {
        vec2 cSpot = procCellular2D(vec2(worldPos.x + worldPos.z, worldPos.y) * (wScale * 4.5) + vec2(cloud * 0.5));
        float ring = smoothstep(0.18, 0.24, cSpot.x) * (1.0 - smoothstep(0.25, 0.34, cSpot.x));
        float spotMask = clamp(ring * smoothstep(0.38, 0.72, cloud * frameMask) * spotInt * lodWeight, 0.0, 1.0);
        albedo    = mix(albedo, hazeScaleColorInt.rgb * 1.05, spotMask * 0.68);
        roughness = mix(roughness, 0.76, spotMask);
    }

    // 3. Condensation water droplets with downward gravity stretch
    if (dropInt > 0.0001) {
        vec2 pDrop = vec2(worldPos.x + worldPos.z, worldPos.y * 0.72) * (wScale * dScale);
        vec2 cDrop = procCellular2D(pDrop);
        float dropBody = (1.0 - smoothstep(0.12, 0.28, cDrop.x)) * smoothstep(0.32, 0.72, cloud);
        // Subtle downward drip trail below larger drops
        vec2 pTrail = vec2(pDrop.x, pDrop.y * 0.28);
        float trail = smoothstep(0.64, 0.80, procCloudFbm2D(pTrail, 2)) * clamp(edgeFrostParams.z, 0.0, 1.0);
        float dropMask = clamp(max(dropBody, trail * 0.55) * dropInt * lodWeight, 0.0, 1.0);

        roughness = mix(roughness, 0.04, dropMask);
        albedo    = mix(albedo, mix(albedo, vec3(0.85, 0.90, 0.94), 0.18), dropBody * dropInt * lodWeight);
        heightForBump += dropBody * dropInt * lodWeight * 1.45;
    }

    // 4. Fine micro-scratches across acrylic/glass
    if (scratchInt > 0.0001) {
        vec2 pS1 = vec2(worldPos.x * 1.4 + worldPos.y * 0.6, worldPos.y * 0.25 - worldPos.x * 0.15) * (wScale * 7.5);
        vec2 cS  = procCellular2D(pS1);
        float scLine = (1.0 - smoothstep(0.004, 0.018, cS.y)) * smoothstep(0.55, 0.80, cloud);
        float scMask = clamp(scLine * scratchInt * lodWeight, 0.0, 1.0);
        albedo    = mix(albedo, vec3(0.82, 0.84, 0.86), scMask * 0.45);
        roughness = mix(roughness, 0.65, scMask);
        heightForBump -= scMask * 0.40;
    }

    N = procPerturbNormal(worldPos, N, heightForBump, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_GLASS_WEATHERING_GLSL
