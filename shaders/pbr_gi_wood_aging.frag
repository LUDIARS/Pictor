// Pictor — PBR Fragment Shader + GI + LOD-Gated Procedural Wood Aging (opt-in)
#version 450
#extension GL_GOOGLE_include_directive : require

#define PICTOR_GI 1
#define PICTOR_WOOD_AGING 1
#include "pbr_main.glsl"
