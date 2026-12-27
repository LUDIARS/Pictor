// Pictor — PBR + GI Fragment Shader (Procedural Anisotropic Brushed Metal + BumpMap, Near-LOD0 GPU)
#version 450
#extension GL_GOOGLE_include_directive : require
#define PICTOR_GI
#define PICTOR_BRUSHED_METAL
#include "pbr_main.glsl"
