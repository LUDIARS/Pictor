# Pictor packet preview v1

Optional ambient-only instance renderer for an existing WebMesh package. The standard
WebMesh factory keeps its full per-mesh material / directional-light API. This module
shares its linear indexed mesh format and compiles the actual WebMesh vertex and
fragment source with an instance lookup inserted in the vertex stage. The second
backend is WGSL with the same ambient-only preset. Neither backend is a drop-in
replacement for arbitrary PBR or the native Vulkan pipeline.

## Build and exercise

Build the existing Emscripten `pictor_web_mesh` target, then from the checkout root:

    python3 web-mesh/packet/build.py <build>/web-mesh
    node tests/web-packet/kernel.mjs <build>/web-mesh
    python3 tests/web-packet/browser.py <build>/web-mesh <output-directory>

The optional build step needs Python 3.10+, clang++ with a wasm32 backend and
wasm-ld (or set WASM_CXX). It only extends the staged package manifest. The core
build and native targets do not require Python, Wasm or a browser. The isolated
software benchmark uses Playwright and Chromium (set CHROMIUM if needed).
Its software GPU flags are test-only. Do not ask end users to enable flags.
Default-browser capability checks are made separately.

## Host entry point

```js
import { createPacketRenderer } from '@ludiars/pictor-web-mesh/packet';

const renderer = await createPacketRenderer(canvas, {
  groups: [{ mesh, count: n }],         // linear indexed WebMeshInput
  transforms: initialXYZScale,         // Float32Array, four floats per instance
  backend: 'auto', kernel: 'auto'
});
renderer.write(firstInstance, changedXYZScale);
renderer.prepare(viewProjection);
const transferred = renderer.submit();
renderer.dispose();
```

The host owns the canvas, camera, scheduling, revisions, source meshes and edits.
Use a fresh canvas for each renderer. The renderer owns its dedicated context, Wasm
instance and staging buffers, creates GPU buffers once and drops them on dispose.
Use an HTTP(S) origin serving the staged JS and both Wasm files or provide a
`load(variant)` callback for local packaged bytes. No per-frame fetch.

Preset `pictor.packet.ambient.v1` requires an opaque indexed triangle mesh, finite
XYZ positions, nonzero normals and linear RGB vertex colours in [0,1]. Ambient
sky and ground are white with intensity π, roughness one, metalness zero, no
directional lights, no MSAA. Each immutable group is one mesh/material batch.
Order by pipeline/material/mesh in the host before assigning stable slots. Up to
64 groups and 131072 total instances. Identity rotation, translation.xyz and
positive uniform scale only. No transparency sorting, skinning, automatic LOD,
Hi-Z, dynamic topology or arbitrary transform matrices. For those inputs keep
the existing runtime path and its supported features.

## Packet and lifetime

* One Wasm memory per renderer, fixed aligned x/y/z/radius columns and packed
  GPU vec4 staging rows. The local origin sphere includes all mesh vertices.
  `write` checks bounds and edits one contiguous window. Adjacent and overlapping
  dirty ranges merge. More than 64 disjoint windows switch to one full refresh.
* `prepare` accepts a finite column-major GL clip matrix (z in [-w,w], six finite
  nondegenerate planes). WebGPU remaps z to [0,w]. Submit exactly once before
  further writes. A failed device/context requires recreation and a fresh snapshot.
* WebGL2 uses scalar or four-sphere SIMD128 Wasm tests and stable ID compaction.
  Draw rows are (first, capacity, visibleCount, idsChanged), four uint32 values.
  A 256-wide RGBA32F texture stores transforms. Only changed ID slices and dirty
  transform rows are sent. One drawElementsInstanced per non-empty group.
* WebGPU stores transforms and static batch membership on device. A compute
  invocation per slot atomically appends visible IDs and increments the indirect
  instance count. A GPU-local reset copies the indirect template each frame.
  Command rows are five 32-bit words (indexCount, instanceCount, firstIndex,
  baseVertex, firstInstance). Each batch binds its own ID slice at offset first*4
  so firstInstance is always zero. Equal-depth overlaps can be order-dependent.
  Normal rendering performs no count readback. GPU visibility is null on the host.
* Auto mode tries a compute-capable WebGPU adapter before claiming the canvas.
  Unsupported devices fall back to WebGL2 with an explicit reason. A forced
  backend fails loudly. Auto SIMD uses WebAssembly.validate then falls back to
  scalar. Post-initialization device loss is not silently retried.
* Submit returns logical per-frame host upload bytes including frame constants,
  transform edits and changed visible IDs. Excludes driver overhead, immutable
  setup, internal GPU copies, benchmark queries and readbacks.

## Project editor integration contract

Keep the session adapter in the consuming project. Its preview snapshot binds
projectId, revision, schemaVersion, the exact runtime commit, the preset ID,
immutable mesh hashes, ordered group counts, camera and a stable object-to-slot
mapping. Validate that project, base revision, group topology, mesh hashes and
supported transform subset still match before applying a revision. Validate the
whole changeset before the first write. Reject a stale or incompatible edit
without partially advancing the revision. Resolve conflicts in the central
repository, not in the renderer. Group contiguous slot changes, write them, call
prepare/submit once, then acknowledge the preview revision. Rebuild from the
latest authorized snapshot on topology changes, context loss or rollback.
Keep the actual game runtime authoritative for logic, audio and unsupported
render features. Record revision, runtime SHA, camera and backend with inspection
results. Preview success is not approval or publication. No upstream project,
editor, Cc queue, authentication or persistence dependency in Pictor.
