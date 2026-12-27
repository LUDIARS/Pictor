// Pictor — Procedural Fur & Plumage Shader + BumpMap (Zero Textures, LOD-Gated)
// Substance Painter アプローチの汎用ファーシェーダー 3 タイプ (テクスチャ 0 枚・パーピクセル BumpMap):
//   furStyle (furParams.x):
//     0 = Plush Toy Fur   (ぬいぐるみのファー: ふわふわパイルボア毛束 + 強い逆光ベルベット)
//     1 = Bird Plumage    (鳥のファー/羽毛: 重なり羽弁 + 中央羽軸 rachis + 左右斜め羽枝 barbs バンプ + 構造色光沢)
//     2 = Cat / Dog Fur   (猫・犬のファー: グルーミング流れのある繊細な毛並み + 艶ハイライト + オプション縞/斑模様)
//
// set = 1, binding = 6 (pbr_fur_coat.frag / pbr_gi_fur_coat.frag)

#ifndef PICTOR_PROCEDURAL_FUR_COAT_GLSL
#define PICTOR_PROCEDURAL_FUR_COAT_GLSL

#include "procedural_noise.glsl"

layout(set = 1, binding = 6) uniform FurCoatParams {
    vec4  tipColorSheen;          // rgb = hair tip / highlight tint,      a = sheenIntensity [0..1]
    vec4  patternColorAmt;        // rgb = stripe/feather-tip accent,      a = markingIntensity [0..1]
    vec4  furParams;              // x = furStyle (0=plush,1=bird,2=cat/dog), y = strandDensity, z = clumpScale, w = groomFlowWarp [0..1]
    vec4  lodParams;              // x = lodFadeStart (m), y = lodFadeEnd (m), z = rimFuzz [0..1], w = bumpStrength
    uvec4 lodControl;             // x = currentLod, y = maxLod (0=Near only), z = maxOctaves (1..4), w = flags (bit0=enable)
};

// Evaluate height, tip mask, self-shadowing AO, and pattern/marking mask for the 3 fur styles
void evalFurStyle(vec2 uv, int style, float strandDens, float clumpScale, float flowWarp,
                  out float outH, out float outTip, out float outShadow, out float outMark) {
    outMark = 0.0;

    float flowX = procCloudFbm2D(uv * clumpScale + vec2(3.1, 7.4), 3) - 0.5;
    float flowY = procCloudFbm2D(uv * clumpScale + vec2(11.3, 2.7), 3) - 0.5;
    vec2  pFlow = uv + vec2(flowX, flowY) * (0.09 * flowWarp);

    if (style == 0) {
        // ---- Type 0: Plush Toy / Teddy Bear Fur (もこもこパイル・ぬいぐるみファー) ----
        // Zero dark Voronoi cracks! Instead: soft pillowy sherpa/boa fleece clouds +
        // multi-directional curly plush micro-fibers + velvety powdery pile surface.
        float swirlA = procCloudFbm2D(uv * (clumpScale * 2.2) + vec2(5.1, 1.9), 3) * 6.2831853;
        float ca = cos(swirlA), sa = sin(swirlA);
        vec2  rotUV = vec2(ca * uv.x - sa * uv.y, sa * uv.x + ca * uv.y);

        // Soft pillowy plush tufts (gentle organic fleece waves, no hard crevices)
        float pillow = procCloudFbm2D(pFlow * (clumpScale * 5.2), 3);
        // Curly boa micro-strands swirling in soft organic directions
        float curl1  = procValueNoise2D(vec2(rotUV.x * strandDens * 1.45, rotUV.y * strandDens * 0.42) + vec2(pillow * 2.2));
        float curl2  = procValueNoise2D(vec2(rotUV.y * strandDens * 1.95, rotUV.x * strandDens * 0.55) + vec2(9.4, 3.7));
        // Ultra-fine fuzzy plush velvet pile tips
        float microPile = procValueNoise2D(uv * (strandDens * 3.1) + vec2(flowX * 3.0, flowY * 3.0));

        float fluff = curl1 * 0.42 + curl2 * 0.33 + microPile * 0.25;
        outH      = pillow * 0.44 + fluff * 0.56;
        outTip    = clamp(smoothstep(0.22, 0.82, pillow * 0.40 + fluff * 0.72), 0.0, 1.0);
        // Very gentle cozy root darkening so plush looks soft & cuddly, never cracked
        outShadow = clamp((1.0 - pillow) * 0.28 + (1.0 - fluff) * 0.24, 0.0, 0.52);
        outMark   = smoothstep(0.40, 0.85, pillow * 0.5 + curl1 * 0.5);
        return;
    }

    if (style == 1) {
        // ---- Type 1: Bird Plumage / Layered Feathers (鳥の羽毛・ファー) ----
        // Overlapping 3-row shingled contour feathers with smooth rounded teardrop tips,
        // slender raised central rachis shaft, and fine crisp V-angled barbs.
        float cols = max(clumpScale * 3.6, 6.0);
        float rows = cols * 1.85;
        vec2 g = vec2(pFlow.x * cols, pFlow.y * rows);

        float bestPriority = -1.0;
        float bestH = 0.0;
        float bestTip = 0.0;
        float bestShadow = 0.7;
        float bestMark = 0.0;

        // Evaluate 3 overlapping vertical rows for lush, seamless roof-tile feather layering
        for (int dr = 0; dr <= 2; ++dr) {
            float rowId = floor(g.y) - float(dr);
            float stagger = mod(rowId, 2.0) * 0.5;
            float colId = floor(g.x + stagger);
            vec2 f = vec2(fract(g.x + stagger), g.y - rowId); // x in [0,1], y in [0,3]

            float fRand = procHash21(vec2(colId * 1.37, rowId * 2.91));
            float cx = (f.x - 0.5) * 2.0;        // [-1..1]
            float cy = f.y * 0.62;               // [0..1.86]
            if (cy < 0.0 || cy > 1.48) continue;

            // Smooth rounded teardrop / lanceolate feather contour (broad mid-vane, round bottom tip)
            float tNorm = clamp(cy / 1.42, 0.0, 1.0);
            float widthAtY = sin(pow(tNorm, 0.72) * 3.14159265) * (0.96 + 0.08 * fRand);
            float edgeDist = widthAtY - abs(cx);
            float inside = smoothstep(-0.04, 0.14, edgeDist);
            if (inside <= 0.001) continue;

            // Central rachis (feather quill shaft) tapering toward the tip
            float shaftW = mix(0.065, 0.018, tNorm);
            float shaft  = (1.0 - smoothstep(shaftW * 0.4, shaftW, abs(cx))) * (1.0 - smoothstep(0.72, 0.96, tNorm));

            // Crisp angled V-barbs fanning gracefully downward & outward from the rachis
            float barbCoord = (cy * 1.35 - abs(cx) * 0.85) * (strandDens * 0.52);
            float barbWave  = 0.5 + 0.5 * sin(barbCoord * 6.2831853 + fRand * 6.28);
            float barbFine  = procValueNoise2D(vec2(abs(cx) * 14.0 + colId * 3.1, barbCoord * 1.1));
            float barbs     = barbWave * 0.55 + barbFine * 0.45;

            float dome = sqrt(max(1.0 - pow(clamp(abs(cx) / max(widthAtY, 0.08), 0.0, 1.0), 2.0), 0.0));
            float hFeather = inside * (dome * 0.55 + barbs * 0.32 + shaft * 0.34) * (0.88 + 0.22 * fRand);

            // Lower rows (smaller dr = lower on screen, or wait: in UV y=0 is top, y=1 is bottom,
            // so upper feathers have smaller rowId => larger dr! Upper feathers overlap lower ones!)
            float priority = float(dr) + inside * 0.5;
            if (inside > 0.45 && priority > bestPriority) {
                bestPriority = priority;
                bestH = hFeather + float(dr) * 0.14;
                bestTip = clamp(smoothstep(0.28, 0.96, tNorm) * (0.72 + 0.28 * barbs), 0.0, 1.0);
                // Crisp cast shadow along outer feather edge & root tuck
                bestShadow = clamp((1.0 - smoothstep(0.0, 0.30, edgeDist)) * 0.55 + (1.0 - smoothstep(0.0, 0.35, tNorm)) * 0.45, 0.0, 0.85);
                bestMark = smoothstep(0.55, 0.95, tNorm) * (0.65 + 0.35 * fRand);
            }
        }
        outH      = clamp(bestH, 0.0, 1.3);
        outTip    = bestTip;
        outShadow = bestShadow;
        outMark   = bestMark;
        return;
    }

    // ---- Type 2: Cat / Dog Pet Coat Fur (猫・犬のファー: 繊細な流れ毛並み + 艶 + 縞/毛色) ----
    // High-density fine silky individual guard hairs + soft undercoat + sleek overlapping fur locks
    float clumpFreq = clumpScale * 2.2;
    float lockFlow  = procCloudFbm2D(vec2(pFlow.x * clumpFreq, pFlow.y * clumpFreq * 0.55) + vec2(flowX * 1.4, 0.0), 3);

    // Three fine anisotropic hair octaves stretched along the grooming direction (V axis)
    vec2 pFine1 = vec2(pFlow.x * strandDens * 2.15 + lockFlow * 2.4, pFlow.y * strandDens * 0.14);
    vec2 pFine2 = vec2(pFlow.x * strandDens * 3.85 - lockFlow * 1.8, pFlow.y * strandDens * 0.24);
    vec2 pFine3 = vec2(pFlow.x * strandDens * 6.40 + flowX * 3.2,    pFlow.y * strandDens * 0.38);

    float h1 = procValueNoise2D(pFine1);
    float h2 = procValueNoise2D(pFine2 + vec2(17.3, 5.1));
    float h3 = procValueNoise2D(pFine3 + vec2(4.9, 23.7));
    float guardHair = smoothstep(0.24, 0.82, h1 * 0.48 + h2 * 0.34 + h3 * 0.18);

    // Soft overlapping combed hair tufts (subtle height layering, no thick pasta ridges)
    float tuftLayer = procCloudFbm2D(vec2(pFlow.x * clumpScale * 6.0 + flowX * 1.2, pFlow.y * clumpScale * 1.8), 2);

    outH      = guardHair * 0.68 + tuftLayer * 0.32;
    outTip    = clamp(guardHair * 0.78 + tuftLayer * 0.30, 0.0, 1.0);
    outShadow = clamp((1.0 - guardHair) * 0.58 + (1.0 - tuftLayer) * 0.30, 0.0, 0.85);

    // Classic tabby mackerel stripes / pet coat markings feathered along individual hairs
    float stripePhase = (pFlow.y * 8.5 + flowX * 2.6 + (h1 - 0.5) * 0.45) * 3.14159;
    float tabbyStripe = 0.5 + 0.5 * sin(stripePhase);
    float coatPatch   = procCloudFbm2D(pFlow * vec2(3.2, 4.4) + vec2(2.3, 8.1), 3);
    outMark = smoothstep(0.36, 0.74, tabbyStripe * 0.62 + coatPatch * 0.55);
}

void applyProceduralFurCoat(
    vec3  worldPos,
    vec2  fragUV,
    vec3  camPos,
    vec3  T,
    vec3  B,
    inout vec3  albedo,
    inout float metallic,
    inout float roughness,
    inout float ao,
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

    int   style      = clamp(int(floor(furParams.x + 0.5)), 0, 2);
    float strandDens = max(furParams.y > 0.0 ? furParams.y : 72.0, 12.0);
    float clumpScale = max(furParams.z > 0.0 ? furParams.z : 3.2, 0.8);
    float flowWarp   = clamp(furParams.w, 0.0, 1.5);

    float eps = (style == 2) ? 0.0014 : 0.0018;
    float hC, tip, shad, mark, hU, hV, t1, t2, t3;
    evalFurStyle(fragUV, style, strandDens, clumpScale, flowWarp, hC, tip, shad, mark);
    evalFurStyle(fragUV + vec2(eps, 0.0), style, strandDens, clumpScale, flowWarp, hU, t1, t2, t3);
    evalFurStyle(fragUV + vec2(0.0, eps), style, strandDens, clumpScale, flowWarp, hV, t1, t2, t3);

    // Base root-to-tip fur shading + style-specific accent (plush pile, feather rim, tabby coat)
    vec3 rootCol = albedo * ((style == 0) ? 0.72 : 0.42);
    vec3 furCol  = mix(rootCol, mix(albedo, tipColorSheen.rgb, (style == 0) ? 0.52 : 0.58), tip);
    if (patternColorAmt.a > 0.001) {
        furCol = mix(furCol, patternColorAmt.rgb * (0.68 + 0.42 * tip), clamp(mark * patternColorAmt.a, 0.0, 1.0));
    }

    // View-dependent sheen:
    //   style 0 (plush): lush velvety powdery grazing rim scatter
    //   style 1 (bird):  iridescent structural feather sheen
    //   style 2 (cat/dog): silky Kajiya-Kay directional pet coat highlight
    vec3 V = normalize(camPos - worldPos);
    float NdotV = max(dot(N, V), 0.0);
    float rimPow = (style == 0) ? 1.55 : ((style == 1) ? 2.5 : 2.2);
    float rimFuzz = pow(1.0 - NdotV, rimPow) * clamp(lodParams.z, 0.0, 1.0);

    vec3 bitan = normalize(B);
    float TdotV = dot(bitan, V);
    float sinTH = sqrt(max(1.0 - TdotV * TdotV, 0.0));
    float silkySheen = pow(sinTH, (style == 2) ? 7.5 : 4.0) * tip * clamp(tipColorSheen.a, 0.0, 1.0);

    if (style == 1) {
        // Bird-plumage structural iridescence shift along feather barbs
        vec3 irid = 0.5 + 0.5 * cos(vec3(0.0, 2.094, 4.188) + (1.0 - NdotV) * 3.8 + tip * 1.4);
        furCol += mix(tipColorSheen.rgb, irid, 0.46) * (silkySheen * 0.48 + rimFuzz * 0.50);
    } else if (style == 0) {
        // Soft powdery plush-toy velvet rim halo
        furCol = mix(furCol, tipColorSheen.rgb * 1.05, clamp(rimFuzz * 0.72, 0.0, 0.75));
        furCol += tipColorSheen.rgb * (silkySheen * 0.22);
    } else {
        furCol += tipColorSheen.rgb * (silkySheen * 0.52 + rimFuzz * 0.42);
    }

    float baseR = (style == 0) ? 0.96 : ((style == 1) ? 0.62 : 0.68);
    albedo    = mix(albedo, furCol, lodWeight);
    roughness = mix(roughness, clamp(mix(baseR, baseR - 0.24, clamp(tipColorSheen.a * tip, 0.0, 1.0)), 0.28, 0.99), lodWeight);
    metallic  = mix(metallic, (style == 1) ? 0.10 : 0.0, lodWeight);
    ao        = mix(ao, ao * (1.0 - ((style == 0) ? 0.34 : 0.56) * shad), lodWeight);

    float bumpScale = (style == 0) ? 0.022 : ((style == 1) ? 0.044 : 0.024);
    float dHdU = ((hU - hC) / eps) * bumpScale;
    float dHdV = ((hV - hC) / eps) * bumpScale;
    N = procBumpTBN(N, normalize(T), normalize(B), dHdU, dHdV, max(lodParams.w, 0.0) * lodWeight);
}

#endif // PICTOR_PROCEDURAL_FUR_COAT_GLSL
