// Pictor — PBR + GI Fragment Shader (Procedural Paint Chalking & Peeling, Near-LOD0 GPU)
#version 450
#extension GL_GOOGLE_include_directive : require
#define PICTOR_GI
#define PICTOR_PAINT_PEEL
#include "pbr_main.glsl"
