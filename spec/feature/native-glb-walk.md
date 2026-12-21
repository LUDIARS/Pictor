# Native static GLB walking demo

Spec ID: `SPEC-PC-GLB-WALK`. Scope: the native Vulkan viewer and its prepared static scene package.

## Camera and collision
WASD moves on floor triangles, Shift changes walking speed, and arrows or a held right mouse button turn the camera. A downward query limits steps and drops. Horizontal clearance queries stop the camera at walls. Home restores the starting camera and Esc closes the viewer.

## Visibility
When a walk visibility table is supplied, its draw count and area references must match the loaded mesh. The CPU visits areas and candidate draws in two passes using distance, heading and stored shadow planes. An eight-degree angular margin and 32 additional scene units retain geometry near the edge. All resident geometry remains available for lighting and collision.

## Walk and inspection lighting
Static diffuse light and visibility may be baked for both sides of each vertex in bounded compute dispatches. Loading the cache checks its size and scene fingerprint before it is consumed by the vertex shader. Compute resources must be released on failure and after completion. Source geometry, authored window flags and textures remain usable in both modes. F1 switches to the supplied inspection shaders at the current camera position.

## Acceptance
Drive the native application from the packaged arguments. Check displacement after W, the resulting floor height, frame time after warm-up, and an unchanged camera pose when inspecting lighting. The packaged host launches the native binary with the bundle as working directory.
