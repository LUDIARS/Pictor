// Pictor — Shared Zero-Texture Procedural GPU Noise & SDF Library
// 全プロシージャルシェーダ (汚れ・サビ・木の劣化・レンズフレア・落書き・バトルダメージデカール)
// で共有する純 GPU ALU ノイズ／SDF 関数群。テクスチャ生成・サンプリングなし。
// SPIR-V 1.0 / モバイル GPU 互換 (64-bit 演算なし)。

#ifndef PICTOR_PROCEDURAL_NOISE_GLSL
#define PICTOR_PROCEDURAL_NOISE_GLSL

// ============================================================
// Pure-ALU Hashes
// ============================================================

float procHash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

vec2 procHash22(vec2 p) {
    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
    p3 += dot(p3, p3.yzx + 33.33);
    return fract((p3.xx + p3.yz) * p3.zy);
}

float procHash31(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.yzx + 33.33);
    return fract((p.x + p.y) * p.z);
}

// ============================================================
// C2-Continuous Value Noise (2D / 3D)
// ============================================================

float procValueNoise2D(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);

    float a = procHash21(i + vec2(0.0, 0.0));
    float b = procHash21(i + vec2(1.0, 0.0));
    float c = procHash21(i + vec2(0.0, 1.0));
    float d = procHash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float procValueNoise3D(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);

    float n000 = procHash31(i + vec3(0.0, 0.0, 0.0));
    float n100 = procHash31(i + vec3(1.0, 0.0, 0.0));
    float n010 = procHash31(i + vec3(0.0, 1.0, 0.0));
    float n110 = procHash31(i + vec3(1.0, 1.0, 0.0));
    float n001 = procHash31(i + vec3(0.0, 0.0, 1.0));
    float n101 = procHash31(i + vec3(1.0, 0.0, 1.0));
    float n011 = procHash31(i + vec3(0.0, 1.0, 1.0));
    float n111 = procHash31(i + vec3(1.0, 1.0, 1.0));

    float nx00 = mix(n000, n100, u.x);
    float nx10 = mix(n010, n110, u.x);
    float nx01 = mix(n001, n101, u.x);
    float nx11 = mix(n011, n111, u.x);
    return mix(mix(nx00, nx10, u.y), mix(nx01, nx11, u.y), u.z);
}

// ============================================================
// Cloud-Like Rotated Multi-Octave FBM (2D / 3D)
// ============================================================

float procCloudFbm2D(vec2 p, int octaves) {
    const mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    float sum = 0.0;
    float amp = 0.5;
    float norm = 0.0;
    for (int i = 0; i < 5; ++i) {
        if (i >= octaves) break;
        sum  += amp * procValueNoise2D(p);
        norm += amp;
        p     = (rot * p) * 2.04 + vec2(17.1, 31.7);
        amp  *= 0.5;
    }
    return (norm > 0.0) ? (sum / norm) : 0.0;
}

float procCloudFbm3D(vec3 p, int octaves) {
    const mat3 rot = mat3(
         0.00,  0.80,  0.60,
        -0.80,  0.36, -0.48,
        -0.60, -0.48,  0.64
    );
    float sum = 0.0;
    float amp = 0.5;
    float norm = 0.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= octaves) break;
        sum  += amp * procValueNoise3D(p);
        norm += amp;
        p     = (rot * p) * 2.03 + vec3(17.1, 31.7, 11.3);
        amp  *= 0.5;
    }
    return (norm > 0.0) ? (sum / norm) : 0.0;
}

// ============================================================
// 2D Cellular / Voronoi (returns vec2(F1, F2 - F1) for cracks & pitting)
// ============================================================

vec2 procCellular2D(vec2 p) {
    vec2 n = floor(p);
    vec2 f = fract(p);
    float md1 = 8.0;
    float md2 = 8.0;
    for (int j = -1; j <= 1; ++j) {
        for (int i = -1; i <= 1; ++i) {
            vec2 g = vec2(float(i), float(j));
            vec2 o = procHash22(n + g);
            vec2 r = g + o - f;
            float d = dot(r, r);
            if (d < md1) {
                md2 = md1;
                md1 = d;
            } else if (d < md2) {
                md2 = d;
            }
        }
    }
    float f1 = sqrt(md1);
    float f2 = sqrt(md2);
    return vec2(f1, f2 - f1);
}

// ============================================================
// 2D Segment SDF & Screen-Space Derivative Normal Bump
// ============================================================

float procSegmentDist(vec2 p, vec2 a, vec2 b) {
    vec2 pa = p - a;
    vec2 ba = b - a;
    float h = clamp(dot(pa, ba) / max(dot(ba, ba), 1e-6), 0.0, 1.0);
    return length(pa - ba * h);
}

vec3 procPerturbNormal(vec3 worldPos, vec3 N, float heightField, float strength) {
    if (strength <= 1e-5) return N;
    vec3 dPosX = dFdx(worldPos);
    vec3 dPosY = dFdy(worldPos);
    float dHx  = dFdx(heightField);
    float dHy  = dFdy(heightField);

    vec3 r1 = cross(dPosY, N);
    vec3 r2 = cross(N, dPosX);
    float det = dot(dPosX, r1);
    if (abs(det) < 1e-8) return N;

    // Convert heightField slope (units/m) to realistic millimeter-scale micro-relief
    vec3 grad = (sign(det) / abs(det)) * (dHx * r1 + dHy * r2);
    float maxSlope = 2.5;
    float gLen = length(grad);
    if (gLen > maxSlope) grad *= (maxSlope / gLen);
    return normalize(N - grad * (strength * 0.06));
}

// Per-pixel tangent-space procedural bump map (zero textures, no 2x2 quad blockiness)
vec3 procBumpTBN(vec3 N, vec3 T, vec3 B, float dHdU, float dHdV, float strength) {
    if (strength <= 1e-5) return N;
    vec2 slope = vec2(dHdU, dHdV) * strength;
    float sLen = length(slope);
    if (sLen > 3.0) slope *= (3.0 / sLen);
    return normalize(N - T * slope.x - B * slope.y);
}

#endif // PICTOR_PROCEDURAL_NOISE_GLSL
