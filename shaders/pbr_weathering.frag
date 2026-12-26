// Pictor — PBR Fragment Shader + LOD-Gated Procedural Weathering (GI 無し、opt-in)
// テクスチャを生成せず GPU 雲状ノイズで近景 LOD のみ汚れ・サビを評価する経路。
// 追加バインディング:
//   set 1, binding 6 = WeatheringParams UBO (pictor::ProceduralWeatheringParams)

#version 450
#extension GL_GOOGLE_include_directive : require

#define PICTOR_WEATHERING 1
#include "pbr_main.glsl"
