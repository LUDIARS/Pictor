// Pictor — PBR Fragment Shader (Layered Kaiju: Hide + Battle Scars + Bio-Light Pulse, Near-LOD0 GPU)
// set=1 binding=6: KaijuSkinParams  (80 B, Layer 1: Armored Scales + Micro-Wrinkle BumpMap)
// set=1 binding=7: KaijuPulseParams (80 B, Layer 3: Pulsing Bio-Luminescence & Charge Wave)
// set=1 binding=8: KaijuScarsParams (80 B, Layer 2: Battle Scars & Chipped Armor BumpMap)
#version 450
#extension GL_GOOGLE_include_directive : require
#define PICTOR_KAIJU_LAYERED
#include "pbr_main.glsl"
