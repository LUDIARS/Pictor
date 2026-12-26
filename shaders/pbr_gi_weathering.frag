// Pictor — PBR Fragment Shader + GI + LOD-Gated Procedural Weathering (opt-in)
// pbr_gi.frag に近景 LOD 限定の GPU 汚れ・サビ (procedural_weathering.glsl) を合成。
// 追加バインディング:
//   set 1, binding 6 = WeatheringParams UBO (pictor::ProceduralWeatheringParams)
//   set 2, binding 2 = GIProbeParams UBO
//   set 2, binding 3 = ProbeIrradiance SSBO
//   set 2, binding 4 = giEnvMap samplerCube

#version 450
#extension GL_GOOGLE_include_directive : require

#define PICTOR_GI 1
#define PICTOR_WEATHERING 1
#include "pbr_main.glsl"
