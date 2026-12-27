// Pictor — Procedural Kaiju Bio-Luminescent Pulse Layer (Zero Textures, LOD-Gated)
// 怪獣の表皮＋傷に重ねる「光の脈動」専用プロシージャルレイヤー:
//   - 心拍のような二段パルス (double-beat heartbeat) + 背→首→顎へ駆け上がるチャージ波動 (charge wave)
//   - 鱗の隙間 (Layer 1 creviceMask) と新しい戦闘傷口 (Layer 2 freshWoundMask) の両方からエネルギーが漏れ出す
//   - 皮下脈管ネットワーク + ピーク時の周囲鱗ベベルへのサブサーフェス色滲み
//
// set = 1, binding = 7 (pbr_kaiju_layered.frag / pbr_gi_kaiju_layered.frag)

#ifndef PICTOR_PROCEDURAL_KAIJU_PULSE_GLSL
#define PICTOR_PROCEDURAL_KAIJU_PULSE_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 7) uniform KaijuPulseParams {
    vec4  coreGlowColorInt;       // rgb = peak hot core bio-light color,    a = pulseIntensity [0..6]
    vec4  edgeGlowColorBias;      // rgb = outer subsurface spill color,     a = woundGlowBoost [0..3]
    vec4  waveParams;             // x = pulseSpeed, y = waveFrequency, z = heartbeatSharpness [1..6], w = timeOverride (<0 uses SceneParams.time)
    vec4  pulseLodParams;         // x = lodFadeStart (m), y = lodFadeEnd (m), z = subdermalVeinInt [0..1], w = subsurfaceBleed [0..1]
    uvec4 pulseLodControl;        // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

void applyProceduralKaijuPulseLayer(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    float sceneTime,
    float hideCreviceMask,
    float freshWoundMask,
    inout vec3  albedo,
    inout vec3  emissive
) {
    if ((pulseLodControl.w & 1u) == 0u) return;
    if (pulseLodControl.x > pulseLodControl.y) return;

    float baseInt = max(coreGlowColorInt.a, 0.0);
    if (baseInt <= 0.0001) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(pulseLodParams.x, 0.0);
    float fadeEnd   = max(pulseLodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    float t          = (waveParams.w >= 0.0) ? waveParams.w : sceneTime;
    float speed      = max(waveParams.x > 0.0 ? waveParams.x : 1.4, 0.05);
    float waveFreq   = max(waveParams.y > 0.0 ? waveParams.y : 2.6, 0.2);
    float sharpness  = clamp(waveParams.z > 0.0 ? waveParams.z : 2.8, 0.8, 8.0);
    float woundBoost = max(edgeGlowColorBias.a, 0.0);
    float veinInt    = clamp(pulseLodParams.z, 0.0, 1.0);
    float sssBleed   = clamp(pulseLodParams.w, 0.0, 1.0);

    // 1. Organic subdermal energy vein field flowing upward along the Kaiju body
    vec3 pFlow = worldPos * 1.8 + vec3(0.0, -t * speed * 0.35, 0.0);
    float energyCloud = procCloudFbm3D(pFlow, 3);
    vec2  veinCell    = procCellular2D(fragUV * 7.5 + vec2(energyCloud * 1.4, -t * speed * 0.12));
    float subVeins    = (1.0 - smoothstep(0.02, 0.16, veinCell.y)) * smoothstep(0.28, 0.78, energyCloud);

    // 2. Traveling dorsal-to-jaw charge wave + biological double-heartbeat modulation
    float wavePhase = worldPos.y * waveFreq - t * speed * 2.4 + energyCloud * 1.2;
    float chargeWave = pow(0.5 + 0.5 * sin(wavePhase), sharpness);
    float beat1 = pow(0.5 + 0.5 * sin(t * speed * 2.6), 5.0) * 0.55;
    float beat2 = pow(0.5 + 0.5 * sin(t * speed * 2.6 - 0.75), 7.0) * 0.35;
    // Stronger dark-to-bright dynamic range so traveling charge bands clearly sweep upward
    float pulseEnv = clamp(0.14 + 1.05 * max(chargeWave, max(beat1, beat2)), 0.0, 1.25);

    // 3. Combine emission channels:
    //    - Scale crevices glow with traveling energy wave
    //    - Deep fresh battle wounds erupt brightly as inner energy leaks through broken armor!
    //    - Fine subdermal veins pulse subtly beneath thin skin
    float creviceGlow = pow(clamp(hideCreviceMask, 0.0, 1.0), 1.45)
                      * (0.28 + 0.72 * smoothstep(0.22, 0.78, energyCloud)) * pulseEnv;
    float woundGlow   = pow(clamp(freshWoundMask, 0.0, 1.0), 0.90)
                      * (0.55 + 0.65 * pulseEnv) * woundBoost;
    float veinGlow    = subVeins * veinInt * 0.22 * pulseEnv;

    float totalEnergy = (max(creviceGlow, veinGlow) + woundGlow) * lodWeight;

    // Saturated color ramp: rich outer subsurface glow -> incandescent core (no flat white washout)
    float hotCore = smoothstep(0.35, 1.25, totalEnergy);
    vec3 glowCol  = mix(edgeGlowColorBias.rgb, coreGlowColorInt.rgb, hotCore);
    // Incandescent inner core strictly inside open fresh battle wounds at peak pulse
    glowCol = mix(glowCol, coreGlowColorInt.rgb * 1.45 + vec3(0.35, 0.30, 0.22), clamp(woundGlow * 0.35, 0.0, 0.55));

    emissive += glowCol * (totalEnergy * baseInt);

    // Subtle subsurface scatter tint warming adjacent scale bevels during peak charge
    if (sssBleed > 0.001) {
        float bleedMask = clamp((hideCreviceMask * 0.45 + freshWoundMask * 0.65 + subVeins * 0.25) * pulseEnv * sssBleed * lodWeight, 0.0, 0.38);
        albedo = mix(albedo, edgeGlowColorBias.rgb * 0.38, bleedMask);
    }
}

#endif // PICTOR_PROCEDURAL_KAIJU_PULSE_GLSL
