// Pictor — Procedural Asphalt Road Wear Shader (Zero Textures, LOD-Gated)
// アスファルト路面の自然劣化 (骨材グレイン・タイヤわだち研磨・アリゲータークラック・
// 黒コールタール補修筋・薄膜干渉の虹色オイル染み) を GPU ALU のみで近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_asphalt_wear.frag / pbr_gi_asphalt_wear.frag)

#ifndef PICTOR_PROCEDURAL_ASPHALT_WEAR_GLSL
#define PICTOR_PROCEDURAL_ASPHALT_WEAR_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform AsphaltWearParams {
    vec4  wearParams;             // x = worldScale, y = crackIntensity [0..1], z = tarPatchInt [0..1], w = rutWear [0..1]
    vec4  oilAggregateParams;     // x = oilSlickInt [0..1], y = aggregateGrain [0..1], z = rutAxisAngle (rad), w = rutSpacing (m)
    vec4  tarColorParams;         // rgb = glossy black tar color, a = tarRoughness [0.1..0.5]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = pad, w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralAsphaltWear(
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

    float crackInt = clamp(wearParams.y, 0.0, 1.0);
    float tarInt   = clamp(wearParams.z, 0.0, 1.0);
    float rutInt   = clamp(wearParams.w, 0.0, 1.0);
    float oilInt   = clamp(oilAggregateParams.x, 0.0, 1.0);
    float aggInt   = clamp(oilAggregateParams.y, 0.0, 1.0);
    if (crackInt <= 0.0001 && tarInt <= 0.0001 && rutInt <= 0.0001 && oilInt <= 0.0001 && aggInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    int maxOct = clamp(int(lodControl.z), 1, 4);
    float distRatio = camDist / fadeEnd;
    int octaves = (distRatio > 0.65) ? min(maxOct, 2) : ((distRatio > 0.35) ? min(maxOct, 3) : maxOct);

    float wScale = max(wearParams.x, 0.1);
    // Support both horizontal roads (XZ) and vertical preview panels (XY) cleanly via dominant plane
    vec2 pRoad = (abs(N.y) > 0.5) ? worldPos.xz : worldPos.xy;
    vec2 p = pRoad * wScale;

    float baseCloud = procCloudFbm2D(p, octaves);
    float stone1    = procValueNoise2D(p * 24.0);
    float stone2    = procValueNoise2D(p * 52.0);
    float aggregate = stone1 * 0.6 + stone2 * 0.4;
    float heightForBump = (aggregate - 0.5) * 0.45 * aggInt;

    // 1. Mineral aggregate speckle on weathered bitumen
    if (aggInt > 0.0001) {
        float aggMask = aggInt * lodWeight;
        albedo    = mix(albedo, albedo * (0.72 + 0.58 * aggregate), aggMask);
        roughness = mix(roughness, clamp(0.84 + 0.12 * (1.0 - stone1), 0.04, 1.0), aggMask);
    }

    // 2. Tire wheel-track rutting (slightly paler & smoother polished lanes)
    if (rutInt > 0.0001) {
        float ang = oilAggregateParams.z;
        float ca = cos(ang), sa = sin(ang);
        vec2 rotP = vec2(ca * pRoad.x - sa * pRoad.y, sa * pRoad.x + ca * pRoad.y);
        float spacing = max(oilAggregateParams.w, 0.8);
        float laneWave = pow(0.5 + 0.5 * cos(rotP.x * (6.2831853 / spacing)), 3.0);
        float rutMask = clamp(laneWave * (0.65 + 0.35 * baseCloud) * rutInt * lodWeight, 0.0, 1.0);
        albedo    = mix(albedo, albedo * 1.18 + vec3(0.02), rutMask * 0.55);
        roughness = mix(roughness, 0.52, rutMask * 0.65);
    }

    // 3. Alligator fatigue cracking (Voronoi network) + glossy black tar sealant strips
    if (crackInt > 0.0001 || tarInt > 0.0001) {
        vec2 c = procCellular2D(p * 1.85 + vec2(baseCloud * 0.72));
        float crackLine = (1.0 - smoothstep(0.008, 0.036, c.y)) * smoothstep(0.32, 0.70, baseCloud);
        float tarLine   = (1.0 - smoothstep(0.025, 0.088, c.y)) * smoothstep(0.48, 0.72, baseCloud);

        if (tarInt > 0.0001) {
            float tm = clamp(tarLine * tarInt * lodWeight, 0.0, 1.0);
            float tarRough = clamp(tarColorParams.a > 0.0 ? tarColorParams.a : 0.22, 0.08, 0.6);
            albedo    = mix(albedo, tarColorParams.rgb, tm);
            roughness = mix(roughness, tarRough, tm);
            heightForBump += tm * 0.35;
        }
        if (crackInt > 0.0001) {
            float cm = clamp(crackLine * crackInt * lodWeight, 0.0, 1.0);
            albedo    = mix(albedo, vec3(0.015), cm);
            roughness = mix(roughness, 0.98, cm);
            ao        = mix(ao, ao * (1.0 - 0.75 * cm), cm);
            heightForBump -= cm * 1.35;
        }
    }

    // 4. Iridescent thin-film motor-oil slicks
    if (oilInt > 0.0001) {
        float oilCloud = procCloudFbm2D(p * 1.15 + vec2(17.4, 8.9), octaves);
        float oilMask = smoothstep(0.56, 0.76, oilCloud) * oilInt * lodWeight;
        if (oilMask > 0.001) {
            vec3 V = normalize(camPos - worldPos);
            float NdotV = max(dot(N, V), 0.0);
            float phase = (oilCloud * 11.0 + NdotV * 5.2);
            vec3 rainbow = 0.5 + 0.5 * cos(phase + vec3(0.0, 2.094, 4.188));
            vec3 oilCol  = mix(vec3(0.025, 0.028, 0.035), rainbow * 0.42, 0.68);
            albedo    = mix(albedo, oilCol, oilMask * 0.85);
            roughness = mix(roughness, 0.10, oilMask);
            metallic  = mix(metallic, 0.35, oilMask);
        }
    }

    N = procPerturbNormal(worldPos, N, heightForBump, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_ASPHALT_WEAR_GLSL
