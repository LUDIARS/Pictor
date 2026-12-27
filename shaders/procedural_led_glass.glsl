// Pictor — Procedural LED Pebbled / Micro-Lens Diffuser Glass + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter 風の LED ガラスのボコボコ (半球/Voronoi マイクロレンズ凸凹バンプマップ・
// ガラス凸凹による屈折ディストーションを受けた RGB サブピクセル LED 発光・すりガラス拡散) を
// テクスチャ 0 枚・純 GPU ALU で近景 LOD0 限定描画。
//
// set = 1, binding = 6 (pbr_led_glass.frag / pbr_gi_led_glass.frag)

#ifndef PICTOR_PROCEDURAL_LED_GLASS_GLSL
#define PICTOR_PROCEDURAL_LED_GLASS_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform LedGlassParams {
    vec4  ledColorEmission;       // rgb = LED panel base tint,    a = emissionIntensity [0..6]
    vec4  glassParams;            // x = pebbleScale (bumps/tile), y = ledGridDensity, z = pebbleType (0=organic Voronoi, 1=hex/round lens), w = frostBlur [0..1]
    vec4  subpixelParams;         // x = rgbSubpixelSplit [0..1],  y = refractWarp [0..1], z = bezelDarkness [0..1], w = animSpeed
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = glassRoughness [0.04..0.5], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Evaluate bumpy glass surface height & analytic/cell slope (supports organic pebbled glass & regular micro-lens dome grid)
void evalLedGlassBump(vec2 uv, float pebbleScale, float pebbleType,
                      out float outH, out vec2 outSlope) {
    // Mode A: Organic frosted pebbled / hammered privacy diffuser glass (Voronoi domes)
    vec2 pOrg = uv * pebbleScale;
    vec2 n = floor(pOrg);
    vec2 f = fract(pOrg);
    float md1 = 8.0;
    vec2 bestR = vec2(0.0);
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 o = procHash22(n + g) * 0.70 + 0.15;
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < md1) { md1 = d; bestR = r; }
        }
    }
    // Smooth hemisphere dome height: h = sqrt(max(1 - r^2, 0)) -> dh/dp = bestR
    float orgH = clamp(1.0 - md1 * 1.45, 0.0, 1.0);
    orgH = sqrt(orgH);
    vec2 orgSlope = bestR * 2.4;

    // Mode B: Regular optical micro-lens array (square/pillowed LED diffuser bumps)
    vec2 pReg = uv * pebbleScale;
    vec2 cReg = fract(pReg) - 0.5;
    float r2Reg = dot(cReg, cReg) * 4.0;
    float regH = sqrt(clamp(1.0 - r2Reg * 0.85, 0.0, 1.0));
    vec2 regSlope = -cReg * 3.2;

    float t = clamp(pebbleType, 0.0, 1.0);
    outH     = mix(orgH, regH, t);
    outSlope = mix(orgSlope, regSlope, t);
}

void applyProceduralLedGlass(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    float sceneTime,
    vec3  T,
    vec3  B,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
    inout vec3  emissive,
    inout vec3  N
) {
    if ((lodControl.w & 1u) == 0u) return;
    if (lodControl.x > lodControl.y) return;

    float camDist   = length(camPos - worldPos);
    float fadeStart = max(lodParams.x, 0.0);
    float fadeEnd   = max(lodParams.y, fadeStart + 0.001);
    if (camDist >= fadeEnd) return;

    float lodWeight = 1.0 - smoothstep(fadeStart, fadeEnd, camDist);
    if (lodWeight <= 0.001) return;

    float pebbleScale = max(glassParams.x > 0.0 ? glassParams.x : 22.0, 4.0);
    float ledGrid     = max(glassParams.y > 0.0 ? glassParams.y : 28.0, 4.0);
    float pebbleType  = clamp(glassParams.z, 0.0, 1.0);
    float frostBlur   = clamp(glassParams.w, 0.0, 1.0);

    float hBump;
    vec2  bumpSlope;
    evalLedGlassBump(fragUV, pebbleScale, pebbleType, hBump, bumpSlope);

    // Fine frosted micro-grain layered on top of the big glass bumps
    float frostGrain = procValueNoise2D(fragUV * (pebbleScale * 4.5));
    vec2  microSlope = vec2(
        procValueNoise2D(fragUV * (pebbleScale * 4.5) + vec2(0.08, 0.0)) - frostGrain,
        procValueNoise2D(fragUV * (pebbleScale * 4.5) + vec2(0.0, 0.08)) - frostGrain
    ) * (frostBlur * 4.0);

    vec2 totalSlope = bumpSlope + microSlope;

    // Refracted LED matrix coordinates behind the bumpy glass (optical lens warp!)
    float refractAmt = clamp(subpixelParams.y > 0.0 ? subpixelParams.y : 0.45, 0.0, 1.5);
    vec2 refrUV = fragUV + bumpSlope * (0.014 * refractAmt);

    // RGB LED subpixel grid behind the glass
    vec2 cellCoord = refrUV * ledGrid;
    vec2 cellId    = floor(cellCoord);
    vec2 cellF     = fract(cellCoord);

    // Procedural animated neon/display signal across LED pixels
    float anim = subpixelParams.w * sceneTime;
    float sig  = procCloudFbm2D(cellId * 0.14 + vec2(anim * 0.25, -anim * 0.12), 2);
    float band = 0.55 + 0.45 * sin(cellId.y * 0.35 - anim * 2.0 + sig * 4.5);

    // Crisp RGB vertical phosphor subpixels inside each LED cell (blurred softly by frost)
    float softness = mix(0.08, 0.34, frostBlur);
    float vMask = smoothstep(0.08, 0.08 + softness, cellF.y) * (1.0 - smoothstep(0.92 - softness, 0.92, cellF.y));
    float rDot  = (1.0 - smoothstep(0.10, 0.10 + softness, abs(cellF.x - 0.22))) * vMask;
    float gDot  = (1.0 - smoothstep(0.10, 0.10 + softness, abs(cellF.x - 0.50))) * vMask;
    float bDot  = (1.0 - smoothstep(0.10, 0.10 + softness, abs(cellF.x - 0.78))) * vMask;

    // Combine pure white/tinted panel LED with RGB subpixel separation
    float rgbSplit = clamp(subpixelParams.x, 0.0, 1.0);
    vec3 subCol = mix(vec3(max(rDot, max(gDot, bDot))), vec3(rDot, gDot, bDot) * 1.45, rgbSplit);
    // Frosted glass diffuses LED energy into a glowing halo around each bump dome
    vec3 diffusedHalo = vec3(0.35 + 0.65 * hBump) * frostBlur * 0.55;
    vec3 panelTint = ledColorEmission.rgb * (0.65 + 0.65 * band)
                   + vec3(0.15, 0.45, 0.85) * smoothstep(0.52, 0.82, sig) * 0.45;
    vec3 ledLight = (subCol + diffusedHalo) * panelTint;

    // Dark LED housing matrix between domes & bezel shadow
    float bezel = clamp(subpixelParams.z, 0.0, 1.0);
    vec3 glassBase = mix(albedo * 0.18, vec3(0.04, 0.05, 0.07), bezel) + vec3(0.06, 0.08, 0.10) * hBump;
    albedo = mix(albedo, glassBase, lodWeight);

    // Glossy optical glass domes (slightly frosted where frostBlur is high)
    float baseRough = clamp(lodParams.z > 0.0 ? lodParams.z : 0.12, 0.04, 0.65);
    float targetRough = clamp(baseRough + frostBlur * 0.24 * (1.0 - 0.4 * hBump) + 0.05 * frostGrain, 0.04, 0.85);
    roughness = mix(roughness, targetRough, lodWeight);
    metallic  = mix(metallic, 0.08, lodWeight);
    ao        = mix(ao, mix(0.65, 1.0, hBump), lodWeight);

    // Emissive LED output glowing through bumpy glass
    float emInt = max(ledColorEmission.a, 0.0);
    emissive += ledLight * (emInt * lodWeight);

    // Per-pixel tangent-space glass dome BumpMap
    N = procBumpTBN(N, normalize(T), normalize(B), totalSlope.x, totalSlope.y, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_LED_GLASS_GLSL
