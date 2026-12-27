cmake_minimum_required(VERSION 3.20)
project(Pictor VERSION 2.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(PICTOR_BUILD_DEMO          "Build all demo applications"      ON)
option(PICTOR_BUILD_TOOLS         "Build developer tool targets (feature selector etc.)" OFF)
option(PICTOR_BUILD_POLYNOMIAL_SDK "Build/install the native polynomial demo adapter" OFF)
option(PICTOR_BUILD_TESTS         "Build the headless test suite (CTest)"   ON)
option(PICTOR_OBSERVE_MODEL_IMPORT_CONTRACTS "Observe model import contracts in test builds" OFF)
option(PICTOR_ENABLE_PROFILER     "Enable built-in profiler"        ON)
option(PICTOR_USE_LARGE_PAGES     "Enable large page support"       OFF)
option(PICTOR_BUILD_WEBGL         "Build WebGL2 backend (Emscripten)" OFF)
option(PICTOR_ENABLE_RIVE         "Enable Rive Renderer integration (requires prebuilt rive-runtime; see cmake/FindRive.cmake)" OFF)
option(PICTOR_ENABLE_HW_COUNTERS  "Enable Intel PCM hardware counters (perf C 層, requires PICTOR_PCM_DIR)" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# ---------------------------------------------------------------------------
# モバイル (Android NDK / iOS) クロスビルドの早期分岐 — Issue #47
#
#   Android: NDK 同梱 Vulkan を直接指す。 GLFW は Android ターゲットを持たない
#            ので FetchContent を止める。
#   iOS    : Metal を直接使用する。GLFW / Vulkan discovery は行わない。
# Android は PICTOR_HAS_VULKAN を明示的に立てる。デスクトップ
# (WIN32/UNIX/APPLE-macOS) は従来の Vulkan discovery を維持する。
# ---------------------------------------------------------------------------
set(PICTOR_MOBILE OFF)
if(ANDROID)
    set(PICTOR_MOBILE ON)
    set(PICTOR_PLATFORM_ANDROID ON)
    # NDK 同梱 Vulkan (libvulkan.so + ヘッダ)。 find_package では拾えない。
    set(Vulkan_FOUND TRUE)
    set(Vulkan_LIBRARIES vulkan)
    message(STATUS "Pictor: Android NDK build (ABI=${ANDROID_ABI}, API=${ANDROID_PLATFORM})")
elseif(IOS OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(PICTOR_MOBILE ON)
    set(PICTOR_PLATFORM_IOS ON)
    enable_language(OBJCXX)
    message(STATUS "Pictor: iOS build (native Metal)")
endif()

# --- pictor_core — 方式非依存部 (scene / update / batch / culling / CPU memory / gfx 公開面) ---
# Emscripten を含む全 toolchain でビルドできる。本体 `pictor` が PUBLIC リンクする
# (spec/architecture/multi-rhi.md §6 S0)。
include(cmake/PictorCore.cmake)

# --- Web (Emscripten) — pictor_core と WebGL2 backend / Web mesh module だけを構成する ---
# 本体 `pictor` は Vulkan を無条件に読むため wasm にできない (spec/feature/portability/web.md)。
# Emscripten toolchain では Vulkan / GLFW の探索・本体・demo・test を行わず、pictor_core と
# web targets だけを作る。
if(EMSCRIPTEN)
    include(cmake/PictorWebGL.cmake)
    return()
endif()

# --- Vulkan (requires Vulkan SDK to be installed) — デスクトップのみ ---
if(NOT PICTOR_MOBILE)
    find_package(Vulkan QUIET)
endif()

# --- GLFW (auto-download via FetchContent if not found) — デスクトップのみ ---
include(FetchContent)
if(NOT PICTOR_MOBILE)
    find_package(glfw3 QUIET)
    if(NOT glfw3_FOUND)
        message(STATUS "Pictor: glfw3 not found on system — fetching via FetchContent")
        set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            glfw
            GIT_REPOSITORY https://github.com/glfw/glfw.git
            GIT_TAG        3.4
            GIT_SHALLOW    TRUE
        )
        FetchContent_MakeAvailable(glfw)
        set(glfw3_FOUND TRUE)
    endif()
else()
    set(glfw3_FOUND FALSE)
endif()

add_library(pictor STATIC
    # Core / memory / scene / update / batch / culling live in pictor_core
    # (cmake/PictorCore.cmake), linked PUBLIC below.

    # GPU Driven
    src/gpu/gpu_buffer_manager.cpp
    src/gpu/gpu_driven_pipeline.cpp

    # Global Illumination
    src/gi/gi_lighting_system.cpp
    src/gi/gi_bake.cpp
    src/gi/gi_scene_proxy.cpp
    src/gi/gi_probe_field.cpp
    src/gi/gi_gpu_executor.cpp
    src/gi/gi_shadow_atlas.cpp
    src/gi/gi_ssao_compute.cpp
    src/gi/gi_reflection_probe.cpp

    # Host-driven postprocess and decals are optional leaf targets below.

    # Material
    src/material/base_material_builder.cpp
    src/material/material_serializer.cpp

    # Shader (custom shader registry — Visus CUSTOM kind)
    src/shader/shader_registry.cpp

    # Visus (render-object definition layer)
    src/visus/visus_metadata.cpp
    src/visus/visus_types.cpp
    src/visus/visus_json.cpp
    src/visus/visus_serializer.cpp
    src/visus/visus_v1_compat.cpp
    src/visus/visus_catalog.cpp
    src/visus/visus_shader_package.cpp
    src/visus/visus_package_serializer.cpp
    src/visus/visus_package_catalog.cpp
    src/visus/visus_runtime.cpp
    src/visus/visus_instantiator.cpp
    src/visus/visus_migrate.cpp
    src/visus/resource_loader.cpp

    # Pipeline
    src/pipeline/pipeline_profile.cpp
    src/pipeline/pipeline_builder.cpp
    src/pipeline/pipeline_profile_serializer.cpp
    src/pipeline/pipeline_hot_reload.cpp
    src/pipeline/pipeline_profile_loader.cpp
    src/pipeline/render_pass_scheduler.cpp
    src/pipeline/attachment_def.cpp
    src/pipeline/attachment_registry.cpp
    src/pipeline/render_pass_registry.cpp
    src/pipeline/framebuffer_registry.cpp
    src/pipeline/pipeline_compiler.cpp
    src/pipeline/compiled_path_driver.cpp
    src/pipeline/compiled_batch_recorder.cpp

    # Profiler
    src/profiler/cpu_timer.cpp
    src/profiler/gpu_timer.cpp
    src/profiler/profiler.cpp
    src/profiler/overlay_renderer.cpp
    src/profiler/stats_overlay.cpp
    src/profiler/data_exporter.cpp
    src/profiler/bitmap_text_renderer.cpp

    # Perf Introspection (per-object/batch 性能 & DoD キャッシュ可視化)
    src/profiler/perf_query_api.cpp
    src/profiler/batch_gpu_timer.cpp
    src/profiler/hardware_counters.cpp

    # Frame Tap (フレームごとの描画リストを JSON Lines で外へ出す, spec/feature/frame-tap.md)
    src/tap/frame_tap_vocabulary.cpp
    src/tap/frame_tap_sink.cpp
    src/tap/frame_tap_config.cpp
    src/tap/frame_tap_name_table.cpp
    src/tap/frame_tap_asset_ids.cpp
    src/tap/frame_tap_projection.cpp
    src/tap/frame_tap_json_line.cpp
    src/tap/frame_tap_clock.cpp
    src/tap/frame_tap_generations.cpp
    src/tap/frame_tap.cpp
    src/tap/scene_frame_tap_collector.cpp

    # Surface Abstraction
    # (glfw / android / ios の各プロバイダはプラットフォーム別に
    #  add_library 直後の target_sources で条件付き追加する)
    src/surface/vulkan_context.cpp
    src/surface/vulkan_capability_check.cpp
    src/surface/vulkan_portability_probe.cpp
    src/surface/simple_renderer.cpp

    # Data Handler
    src/data/texture_registry.cpp
    src/data/vertex_data_uploader.cpp
    src/data/model_data_handler.cpp
    src/data/data_handler.cpp
    src/data/data_query_api.cpp

    # Text Rendering
    src/text/font_loader.cpp
    src/text/text_image_renderer.cpp
    src/text/text_svg_renderer.cpp
    src/text/truetype_outline.cpp
    src/text/sfnt_directory.cpp
    src/text/glyph_vector_rasterizer.cpp
    src/text/font_glyph_raster.cpp
    src/text/text_rasterizer.cpp
    src/text/text_effects.cpp
    src/text/glyph_path_effects.cpp

    # Animation System
    src/animation/animation_clip.cpp
    src/animation/skeleton.cpp
    src/animation/ik_solver.cpp
    src/animation/motion_estimator.cpp
    src/animation/fbx_importer.cpp
    src/data/model_import/model_importer.cpp
    src/data/model_import/model_source.cpp
    src/data/model_import/obj_import.cpp
    src/data/model_import/mtl_import.cpp
    src/data/model_import/gltf_import.cpp
    src/data/model_import/gltf_data.cpp
    src/data/model_import/gltf_geometry.cpp
    src/data/model_import/gltf_materials.cpp
    src/data/model_import/gltf_transform.cpp
    # World Partition cell streaming (uses ModelImporter, so it lives in pictor)
    src/culling/world_partition_manifest.cpp
    src/culling/world_partition_stream.cpp
    src/animation/fbx_document.cpp
    src/animation/fbx_scene.cpp
    src/animation/bvh_importer.cpp
    src/animation/animation_2d.cpp
    src/animation/rive_animation.cpp
    src/animation/lottie_animation.cpp
    src/animation/vector_animation.cpp
    src/animation/animation_system.cpp
    src/animation/montage.cpp

    # Vector (Rive Renderer integration)
    src/vector/rive_renderer.cpp

    # UI Overlay
    src/ui/screen_overlay_group.cpp
    src/ui/ui_overlay_pipeline.cpp
    src/ui/ui_renderer.cpp

    # Public API
    src/c_api/c_api.cpp
    src/core/pictor_renderer.cpp
    src/core/renderer_subsystem_manager.cpp
    src/core/mobile_lifecycle_controller.cpp
    src/core/gi_facade.cpp
)

include(cmake/PictorOptionalEffects.cmake)
include(cmake/PictorXr.cmake)

# サーフェスプロバイダ — プラットフォーム別に条件付きで追加。
# デスクトップ: GLFW プロバイダ。 Android/iOS: 各ネイティブプロバイダ。
if(PICTOR_PLATFORM_ANDROID)
    target_sources(pictor PRIVATE src/surface/android_surface_provider.cpp)
elseif(PICTOR_PLATFORM_IOS)
    target_sources(pictor PRIVATE
        src/surface/ios_surface_provider.cpp
        src/surface/metal_context.mm)
else()
    target_sources(pictor PRIVATE src/surface/glfw_surface_provider.cpp)
endif()

if(WIN32)
    target_sources(pictor PRIVATE src/surface/dx12_context.cpp)
    target_link_libraries(pictor PUBLIC d3d12 dxgi d3dcompiler)
    target_compile_definitions(pictor PUBLIC PICTOR_HAS_DX12=1)
endif()

target_include_directories(pictor PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

# 方式非依存部。PICTOR_HAS_RHI もここから伝播する。
target_link_libraries(pictor PUBLIC pictor_core)

# Contract-wrapped text sources include the Augur fallback/runtime header by
# its bare name, which lives beside the model import sources.
set_property(SOURCE src/text/sfnt_directory.cpp src/text/truetype_outline.cpp
    APPEND PROPERTY INCLUDE_DIRECTORIES ${CMAKE_CURRENT_SOURCE_DIR}/src/data/model_import)

if(PICTOR_OBSERVE_MODEL_IMPORT_CONTRACTS)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.build/augur-model-import-runtime.hpp")
        message(FATAL_ERROR "Run augur contracts runtime sync --project . before building with model import contract observation")
    endif()
    set_source_files_properties(
        src/data/model_import/obj_import.cpp
        src/data/model_import/gltf_import.cpp
        src/text/sfnt_directory.cpp
        src/text/truetype_outline.cpp
        PROPERTIES COMPILE_DEFINITIONS PICTOR_OBSERVE_MODEL_IMPORT_CONTRACTS=1)
endif()

if(Vulkan_FOUND)
    target_compile_definitions(pictor PUBLIC PICTOR_HAS_VULKAN=1)
    if(PICTOR_PLATFORM_ANDROID)
        # NDK 同梱の libvulkan / android / log を直接リンク。
        target_link_libraries(pictor PUBLIC vulkan android log)
        target_compile_definitions(pictor PUBLIC VK_USE_PLATFORM_ANDROID_KHR=1)
    else()
        target_link_libraries(pictor PUBLIC Vulkan::Vulkan)
        if(WIN32)
            target_compile_definitions(pictor PUBLIC VK_USE_PLATFORM_WIN32_KHR=1 NOMINMAX)
        elseif(UNIX AND NOT APPLE)
            target_compile_definitions(pictor PUBLIC VK_USE_PLATFORM_XLIB_KHR=1)
        elseif(APPLE)
            target_compile_definitions(pictor PUBLIC VK_USE_PLATFORM_MACOS_MVK=1)
        endif()
    endif()
endif()

if(PICTOR_PLATFORM_IOS)
    target_link_libraries(pictor PUBLIC "-framework Metal" "-framework QuartzCore")
    target_compile_definitions(pictor PUBLIC PICTOR_HAS_METAL=1)
    target_compile_options(pictor PRIVATE $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
endif()

if(PICTOR_ENABLE_PROFILER)
    target_compile_definitions(pictor PUBLIC PICTOR_PROFILER_ENABLED=1)
endif()

if(PICTOR_USE_LARGE_PAGES)
    target_compile_definitions(pictor PRIVATE PICTOR_LARGE_PAGES=1)
endif()

# ─── Hardware perf counters (perf C 層, optional) ─────────────
# Intel PCM をプロセス内から呼んで L2/L3 ミス・DRAM 帯域・IPC を読む。
#   git clone https://github.com/intel/pcm
#   cmake -DPICTOR_ENABLE_HW_COUNTERS=ON -DPICTOR_PCM_DIR=/path/to/pcm ...
# 要求されたのに PCM が見つからない場合は黙って無効化せず FATAL_ERROR で落とす
# (無言フォールバック禁止)。OFF のときは NullHardwareCounterProvider が理由付きで
# available=false を返す。
if(PICTOR_ENABLE_HW_COUNTERS)
    target_compile_definitions(pictor PUBLIC PICTOR_ENABLE_HW_COUNTERS=1)
    if(NOT DEFINED PICTOR_PCM_DIR)
        message(FATAL_ERROR "PICTOR_ENABLE_HW_COUNTERS=ON には PICTOR_PCM_DIR (Intel PCM のパス) が必要")
    endif()
    target_include_directories(pictor PRIVATE ${PICTOR_PCM_DIR}/src ${PICTOR_PCM_DIR})
    find_library(PCM_LIB
        NAMES pcm PCM libpcm
        HINTS ${PICTOR_PCM_DIR} ${PICTOR_PCM_DIR}/build/lib ${PICTOR_PCM_DIR}/lib)
    if(NOT PCM_LIB)
        message(FATAL_ERROR "PICTOR_ENABLE_HW_COUNTERS=ON だが PCM ライブラリが見つからない (PICTOR_PCM_DIR=${PICTOR_PCM_DIR})")
    endif()
    target_link_libraries(pictor PUBLIC ${PCM_LIB})
endif()

# ─── Rive Renderer (optional) ────────────────────────────────
# Rive's own build is premake5-based; we consume it as a prebuilt static
# library. User workflow:
#   git clone https://github.com/rive-app/rive-runtime
#   cd rive-runtime && ./build.sh release
#   cmake -DPICTOR_ENABLE_RIVE=ON -DPICTOR_RIVE_DIR=/path/to/rive-runtime ...
if(PICTOR_ENABLE_RIVE)
    find_package(Rive REQUIRED)
    target_link_libraries(pictor PUBLIC Rive::Rive)
    target_compile_definitions(pictor PUBLIC PICTOR_HAS_RIVE=1)
    message(STATUS "Pictor: Rive Renderer enabled (dir=${PICTOR_RIVE_DIR}, config=${PICTOR_RIVE_CONFIG})")
endif()

# Platform-specific flags
# AVX2 は x86/x64 専用命令。 ARM64 (Android arm64-v8a / iOS) では clang が
# `-mavx2` でエラーになるため、 x86 系のみに限定する。 AVX2 を使うコード
# (update_scheduler.cpp) は `#ifdef __AVX2__` でスカラ fallback 済み。
set(PICTOR_IS_X86 FALSE)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86|x64|X86|X64|AMD64|amd64|i[3-6]86")
    set(PICTOR_IS_X86 TRUE)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(pictor PRIVATE -Wall -Wextra)
    if(PICTOR_IS_X86 AND NOT PICTOR_MOBILE)
        target_compile_options(pictor PRIVATE -mavx2)
    endif()
elseif(MSVC)
    target_compile_options(pictor PRIVATE /W4 /utf-8)
    if(PICTOR_IS_X86)
        target_compile_options(pictor PRIVATE /arch:AVX2)
    endif()
endif()

if(glfw3_FOUND)
    target_link_libraries(pictor PUBLIC glfw)
endif()

# Optional SHaRC targets depend on core; core never links them back.
include(cmake/PictorSharc.cmake)

# デモ群は GLFW / Vulkan SDK 前提。 モバイル (Android/iOS) ではビルドしない
# (Phase 2 以降で headless demo を .so 化する場合は別途ゲートする)。
if(PICTOR_BUILD_DEMO AND PICTOR_MOBILE)
    message(STATUS "Pictor: モバイルビルドのためデモ群をスキップ (PICTOR_BUILD_DEMO=OFF 相当)")
endif()
if(PICTOR_BUILD_DEMO AND NOT PICTOR_MOBILE)
    # Benchmark (headless capable, no Vulkan/GLFW required)
    add_executable(pictor_benchmark demo/benchmark/main.cpp)
    target_link_libraries(pictor_benchmark PRIVATE pictor)

    # FBX loading + animation demo (headless, console output)
    add_executable(pictor_fbx_demo demo/fbx/main.cpp)
    target_link_libraries(pictor_fbx_demo PRIVATE pictor)

    # Text effects smoke test (headless). Exercises every text_effects
    # and glyph_path_effects entry point on a synthetic alpha/path pair
    # and reports pass/fail via exit code — handy for CI.
    add_executable(pictor_text_effects_demo demo/text_effects/main.cpp)
    target_link_libraries(pictor_text_effects_demo PRIVATE pictor)

    # Material JSON serializer round-trip smoke test (headless).
    # Constructs a non-default MaterialDesc, emits canonical JSON, parses
    # back, asserts field-for-field equality. Non-zero exit on divergence.
    add_executable(pictor_material_serializer_demo demo/material_serializer/main.cpp)
    target_link_libraries(pictor_material_serializer_demo PRIVATE pictor)

    # FBX viewer demo (Vulkan + skinning, textured lit shader)
    if(Vulkan_FOUND AND glfw3_FOUND)
        add_executable(pictor_fbx_viewer
            demo/fbx_viewer/main.cpp
            demo/fbx_viewer/gltf_mesh.cpp
            demo/fbx_viewer/ray_scene.cpp
            demo/fbx_viewer/walk_camera.cpp
            demo/fbx_viewer/walk_visibility.cpp
            demo/fbx_viewer/walk_lighting.cpp
            tools/partition_capture/query_native.cpp
            demo/fbx_viewer/fur_shell_pass.cpp
            demo/fbx_viewer/frame_capture.cpp
            demo/fbx_viewer/nawa_binding.cpp
            demo/fbx_viewer/rope_pass.cpp
            demo/fbx_viewer/eye_locator.cpp
            demo/fbx_viewer/tear_pass.cpp
            demo/fbx_viewer/swapchain_readback.cpp
            demo/fbx_viewer/raw_frame_writer.cpp
            demo/fbx_viewer/stdout_divert.cpp
            demo/fbx_viewer/track_options.cpp
            demo/fbx_viewer/track_csv.cpp
            demo/fbx_viewer/track_player.cpp
            demo/fbx_viewer/morph_targets.cpp
            demo/fbx_viewer/morph_loader.cpp
            demo/fbx_viewer/channel_list.cpp
            third_party/stb/stb_image_impl.cpp
        )
        target_include_directories(pictor_fbx_viewer PRIVATE third_party/stb)
        target_link_libraries(pictor_fbx_viewer PRIVATE pictor)
        target_sources(pictor_fbx_viewer PRIVATE demo/pn_surface/pn_patch.cpp demo/pn_surface/pn_model.cpp demo/pn_surface/reconstruction.cpp)
        target_sources(pictor_fbx_viewer PRIVATE demo/pn_surface/pn_gpu_data.cpp demo/pn_surface/raymarch_pass.cpp demo/pn_surface/debug_hud.cpp)
        target_sources(pictor_fbx_viewer PRIVATE demo/pn_surface/motion_bridge.cpp demo/pn_surface/motion_layout.cpp)
        target_sources(pictor_fbx_viewer PRIVATE demo/pn_surface/frame_recording.cpp)
        get_target_property(_fbx_viewer_sources pictor_fbx_viewer SOURCES)
        add_executable(pictor_pn_demo ${_fbx_viewer_sources})
        target_include_directories(pictor_pn_demo PRIVATE third_party/stb)
        target_link_libraries(pictor_pn_demo PRIVATE pictor)
        target_compile_definitions(pictor_pn_demo PRIVATE PICTOR_PN_DEMO=1)
        if(PICTOR_BUILD_POLYNOMIAL_SDK)
            include(cmake/PolynomialDemo.cmake)
        endif()
        if(MSVC)
            # Both targets compile the same demo/fbx_viewer/main.cpp, which
            # contains non-ASCII comments: /utf-8 must match on each or MSVC
            # decodes those bytes with the local ANSI codepage.
            target_compile_options(pictor_fbx_viewer PRIVATE /utf-8 /EHsc)
            target_compile_options(pictor_pn_demo PRIVATE /utf-8 /EHsc)
        endif()
    endif()

    if(Vulkan_FOUND AND glfw3_FOUND)
        # Vulkan window demo
        add_executable(pictor_demo demo/main.cpp)
        target_link_libraries(pictor_demo PRIVATE pictor)

        # シェーダー / パイプラインプリセットのデモ (PBR・海面・影絵・ポストエフェクト・
        # 2D テクスチャ・モバイルプロファイル) は LUDIARS/Pinacotheca へ移した。
        # Ergo (ergo_bind) でパラメータを調整しながら見るデモ集はそちらに置く。

        # Text rendering demo
        add_executable(pictor_text_demo demo/text/main.cpp)
        target_link_libraries(pictor_text_demo PRIVATE pictor)

        # VR demo (OpenXR)。 OpenXR backend を外したビルドでは target 自体を作らない。
        if(PICTOR_ENABLE_OPENXR)
            add_executable(pictor_vr_openxr_demo
                demo/vr_openxr/main.cpp
                demo/vr_openxr/vr_scene_renderer.cpp
                demo/vr_openxr/vr_eye_targets.cpp
                demo/vr_openxr/vr_vulkan_util.cpp)
            target_link_libraries(pictor_vr_openxr_demo PRIVATE Pictor::xr)
            pictor_effect_shaders(pictor_vr_openxr_demo
                "${CMAKE_CURRENT_SOURCE_DIR}/demo/vr_openxr/shaders/vr_scene.vert;${CMAKE_CURRENT_SOURCE_DIR}/demo/vr_openxr/shaders/vr_scene_multiview.vert;${CMAKE_CURRENT_SOURCE_DIR}/demo/vr_openxr/shaders/vr_scene.frag"
                "${CMAKE_CURRENT_BINARY_DIR}/shaders/vr_demo")
            if(MSVC)
                target_compile_options(pictor_vr_openxr_demo PRIVATE /utf-8)
            endif()
        endif()

        # Rive Renderer demo (plays an official .riv file through pictor::RiveRenderer).
        # Always builds so Pictor's CI catches compile-time regressions in the
        # demo — when PICTOR_ENABLE_RIVE is OFF, `rive.initialize()` returns
        # false and the demo exits cleanly at startup.
        add_executable(pictor_rive_demo demo/rive/main.cpp)
        target_link_libraries(pictor_rive_demo PRIVATE pictor)

        if(TARGET pictor_sharc_vulkan)
            # SHaRC 拡張デモ (D1 roughness ladder / D2 逆光透過、 4 パス compute)
            add_executable(pictor_sharc_demo
                demo/sharc/main.cpp
                demo/sharc/ply_mesh.cpp
                demo/sharc/obj_mesh.cpp
                demo/sharc/mesh_bvh.cpp
                demo/sharc/present_renderer.cpp
                demo/sharc/gbuffer_renderer.cpp
                demo/sharc/bloom_pipeline.cpp
                demo/sharc/texture_atlas.cpp
                third_party/stb/stb_image_impl.cpp
            )
            target_include_directories(pictor_sharc_demo PRIVATE third_party/stb)
            target_link_libraries(pictor_sharc_demo PRIVATE Pictor::sharc_vulkan)
        endif()

        # Iter relation-graph demo (instanced/DoD graph view + cull/hit-test + dock)
        add_executable(pictor_graph_demo
            demo/graph/main.cpp
            demo/graph/graph_store.cpp
            demo/graph/camera2d.cpp
            demo/graph/graph_generator.cpp
            demo/graph/layout_engine.cpp
            demo/graph/snippet_cache.cpp
            demo/graph/vk_util.cpp
            demo/graph/spatial_grid.cpp
            demo/graph/graph_renderer.cpp
            demo/graph/graph_view.cpp
            demo/graph/ui_rect_renderer.cpp
            demo/graph/dock_layout.cpp
            demo/graph/synthetic_data_channel.cpp
            demo/graph/clangd_data_channel.cpp
        )
        target_include_directories(pictor_graph_demo PRIVATE demo/graph)
        target_link_libraries(pictor_graph_demo PRIVATE pictor)
        if(MSVC)
            # /utf-8 does not propagate from the pictor lib to demo targets.
            target_compile_options(pictor_graph_demo PRIVATE /utf-8)
        endif()

        message(STATUS "Pictor: All demos enabled (benchmark, window, text, graph)")
    else()
        message(STATUS "Pictor: Only benchmark demo enabled (Vulkan + GLFW3 required for other demos)")
    endif()

    # SHaRC 拡張 D3D12 移植 headless テスト (Windows のみ、 Vulkan/GLFW 非依存)。
    # HLSL は D3DCompile (d3dcompiler_47) でランタイムコンパイルするため dxc /
    # pictor_shaders (SPIR-V) には依存しない。 Bistro OBJ を読み込み固定カメラで
    # 60 フレーム実行し、 出力を sharc_dx12_out.ppm へ書き出す。
    if(TARGET pictor_sharc_dx12)
        add_executable(pictor_sharc_dx12_test
            demo/sharc/dx12_test_main.cpp
            demo/sharc/ply_mesh.cpp
            demo/sharc/obj_mesh.cpp
            demo/sharc/mesh_bvh.cpp
            demo/sharc/texture_atlas.cpp
            third_party/stb/stb_image_impl.cpp
        )
        target_include_directories(pictor_sharc_dx12_test PRIVATE include third_party/stb)
        target_link_libraries(pictor_sharc_dx12_test PRIVATE Pictor::sharc_dx12)
        target_compile_definitions(pictor_sharc_dx12_test PRIVATE
            NOMINMAX=1
            PICTOR_SHARC_HLSL_DIR="${PICTOR_SHARC_HLSL_DIR}")
        if(MSVC)
            # /utf-8 does not propagate from the pictor lib to demo targets
            # ([[feedback_msvc_utf8_test_targets]]). 公開ヘッダ/ソースは日本語
            # コメント込み UTF-8 のため必須。
            target_compile_options(pictor_sharc_dx12_test PRIVATE /utf-8)
        endif()
        message(STATUS "Pictor: pictor_sharc_dx12_test enabled (D3D12 SHaRC headless test)")
    endif()

    # MSVC: /utf-8 は pictor lib から demo target へ伝播しない
    # ([[feedback_msvc_utf8_test_targets]] と同じ理由)。 公開ヘッダは日本語
    # コメントを含む UTF-8 ソースなので、 CP932 解釈だと C4819 → 構文崩壊で
    # コンパイルエラーになる。 全 demo target に個別指定する。
    if(MSVC)
        foreach(_demo
            pictor_benchmark pictor_fbx_demo
            pictor_text_effects_demo pictor_material_serializer_demo
            pictor_fbx_viewer pictor_demo pictor_text_demo
            pictor_rive_demo pictor_sharc_demo)
            if(TARGET ${_demo})
                target_compile_options(${_demo} PRIVATE /utf-8)
            endif()
        endforeach()
    endif()
endif()

# ============================================================
# WebGL2 backend (Emscripten) — see cmake/PictorWebGL.cmake
# ============================================================
include(cmake/PictorWebGL.cmake)

# Shader compilation (demo shaders only)
if(PICTOR_BUILD_DEMO AND Vulkan_FOUND AND Vulkan_GLSLC_EXECUTABLE)
    set(PICTOR_SHADER_SOURCES
        ${CMAKE_SOURCE_DIR}/demo/shaders/simple_inst.vert
        ${CMAKE_SOURCE_DIR}/demo/shaders/simple_inst.frag
        ${CMAKE_SOURCE_DIR}/shaders/lit.vert
        ${CMAKE_SOURCE_DIR}/shaders/lit.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr.vert
        ${CMAKE_SOURCE_DIR}/shaders/pbr.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_weathering.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_weathering.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_wood_aging.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_wood_aging.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_concrete_aging.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_concrete_aging.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_paint_peel.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_paint_peel.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_moss_mildew.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_moss_mildew.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_wetness.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_wetness.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_asphalt_wear.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_asphalt_wear.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_glass_weathering.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_glass_weathering.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_kaiju_skin.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_kaiju_skin.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_led_glass.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_led_glass.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_brushed_metal.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_brushed_metal.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_diamond_plate.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_diamond_plate.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_carbon_fiber.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_carbon_fiber.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_hammered_metal.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_hammered_metal.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_pebbled_leather.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_pebbled_leather.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_tile_masonry.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_tile_masonry.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_kaiju_layered.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_kaiju_layered.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_stitched_leather.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_stitched_leather.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_woven_fabric.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_woven_fabric.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_knit_fabric.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_knit_fabric.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_twisted_rope.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_twisted_rope.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_fur_coat.frag
        ${CMAKE_SOURCE_DIR}/shaders/pbr_gi_fur_coat.frag
        ${CMAKE_SOURCE_DIR}/shaders/gi_probe_sample.comp
        ${CMAKE_SOURCE_DIR}/shaders/ssao_gen.comp
        ${CMAKE_SOURCE_DIR}/shaders/shadow_depth.vert
        ${CMAKE_SOURCE_DIR}/shaders/shadow_depth.frag
        ${CMAKE_SOURCE_DIR}/shaders/hologram.vert
        ${CMAKE_SOURCE_DIR}/shaders/hologram.frag
        ${CMAKE_SOURCE_DIR}/demo/text/shaders/text_quad.vert
        ${CMAKE_SOURCE_DIR}/demo/text/shaders/text_quad.frag
        ${CMAKE_SOURCE_DIR}/demo/shaders/text_overlay.vert
        ${CMAKE_SOURCE_DIR}/demo/shaders/text_overlay.frag
        ${CMAKE_SOURCE_DIR}/demo/graph/shaders/graph_node.vert
        ${CMAKE_SOURCE_DIR}/demo/graph/shaders/graph_edge.vert
        ${CMAKE_SOURCE_DIR}/demo/graph/shaders/graph_flat.frag
        ${CMAKE_SOURCE_DIR}/demo/graph/shaders/ui_rect.vert
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/model.vert
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/model.frag
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/world.vert
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/gltf.frag
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/reconstruction.frag
        ${CMAKE_SOURCE_DIR}/demo/pn_surface/shaders/pn_ray.vert
        ${CMAKE_SOURCE_DIR}/demo/pn_surface/shaders/pn_ray.frag
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/bone.vert
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/bone.frag
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/fur_shell.vert
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/fur_shell.frag
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/rope.vert
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/rope.frag
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/tear.vert
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/tear.frag
        ${CMAKE_SOURCE_DIR}/shaders/ui/ui_overlay.vert
        ${CMAKE_SOURCE_DIR}/shaders/ui/ui_overlay.frag
    )
    # include される共通 GLSL — 変更時に consumer SPIR-V を再生成させる
    # (DEPENDS がトップレベル shader のみだと古い SPIR-V が残る)
    set(PICTOR_GLSL_INCLUDES
        ${CMAKE_SOURCE_DIR}/shaders/common.glsl
        ${CMAKE_SOURCE_DIR}/shaders/gi.glsl
        ${CMAKE_SOURCE_DIR}/shaders/pbr_main.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_noise.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_weathering.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_wood_aging.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_concrete_aging.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_paint_peel.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_moss_mildew.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_wetness.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_asphalt_wear.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_glass_weathering.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_kaiju_skin.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_kaiju_pulse.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_kaiju_scars.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_led_glass.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_brushed_metal.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_diamond_plate.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_carbon_fiber.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_hammered_metal.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_pebbled_leather.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_tile_masonry.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_stitched_leather.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_woven_fabric.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_knit_fabric.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_twisted_rope.glsl
        ${CMAKE_SOURCE_DIR}/shaders/procedural_fur_coat.glsl
        ${CMAKE_SOURCE_DIR}/shaders/shadow.glsl
        ${CMAKE_SOURCE_DIR}/shaders/velocity.glsl
    )
    set(PICTOR_FBX_VIEWER_GLSL_INCLUDES
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/fur_shell_common.glsl
        ${CMAKE_SOURCE_DIR}/demo/fbx_viewer/shaders/nawa_binding_common.glsl
    )
    set(PICTOR_SPIRV_FILES)
    foreach(SHADER ${PICTOR_SHADER_SOURCES})
        get_filename_component(SHADER_NAME ${SHADER} NAME)
        set(SPIRV_OUT ${CMAKE_BINARY_DIR}/shaders/${SHADER_NAME}.spv)
        set(SHADER_DEPENDS ${SHADER} ${PICTOR_GLSL_INCLUDES})
        set(SHADER_OPTIONS)
        if(SHADER MATCHES "/demo/fbx_viewer/shaders/")
            list(APPEND SHADER_DEPENDS ${PICTOR_FBX_VIEWER_GLSL_INCLUDES})
        endif()
        if(SHADER MATCHES "/demo/pn_surface/shaders/")
            list(APPEND SHADER_OPTIONS -O)
            list(APPEND SHADER_DEPENDS
                ${CMAKE_SOURCE_DIR}/demo/pn_surface/shaders/pn_ray_common.glsl
                ${CMAKE_SOURCE_DIR}/demo/pn_surface/shaders/pn_ray_distance.glsl
                ${CMAKE_SOURCE_DIR}/demo/pn_surface/shaders/pn_stage.glsl)
        endif()
        add_custom_command(
            OUTPUT ${SPIRV_OUT}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders
            COMMAND ${Vulkan_GLSLC_EXECUTABLE} ${SHADER_OPTIONS} ${SHADER} -o ${SPIRV_OUT}
            DEPENDS ${SHADER_DEPENDS}
            COMMENT "Compiling ${SHADER_NAME} -> SPIR-V"
        )
        list(APPEND PICTOR_SPIRV_FILES ${SPIRV_OUT})
    endforeach()
    add_custom_target(pictor_shaders ALL DEPENDS ${PICTOR_SPIRV_FILES})
    if(TARGET pictor_demo)
        add_dependencies(pictor_demo pictor_shaders)
    endif()
    if(TARGET pictor_benchmark)
        add_dependencies(pictor_benchmark pictor_shaders)
    endif()
    if(TARGET pictor_text_demo)
        add_dependencies(pictor_text_demo pictor_shaders)
    endif()
    if(TARGET pictor_graph_demo)
        add_dependencies(pictor_graph_demo pictor_shaders)
    endif()
    if(TARGET pictor_fbx_viewer)
        add_dependencies(pictor_fbx_viewer pictor_shaders)
    endif()
    if(TARGET pictor_pn_demo)
        add_dependencies(pictor_pn_demo pictor_shaders)
    endif()
    if(TARGET pictor_sharc_demo)
        add_dependencies(pictor_sharc_demo pictor_shaders)
    endif()
endif()

# Copy fonts directory to build output
if(EXISTS ${CMAKE_SOURCE_DIR}/fonts)
    add_custom_target(pictor_fonts ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/fonts
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/fonts ${CMAKE_BINARY_DIR}/fonts
        COMMENT "Copying fonts to build directory"
    )
    foreach(_target pictor_demo pictor_text_demo)
        if(TARGET ${_target})
            add_dependencies(${_target} pictor_fonts)
        endif()
    endforeach()
endif()

# Copy fbx_viewer test assets (UnityChan under UCL — see fbx/model1/LICENSE.md).
if(EXISTS ${CMAKE_SOURCE_DIR}/fbx)
    add_custom_target(pictor_fbx_assets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/fbx
            ${CMAKE_BINARY_DIR}/fbx
        COMMENT "Copying fbx test assets to build directory"
    )
    if(TARGET pictor_fbx_viewer)
        add_dependencies(pictor_fbx_viewer pictor_fbx_assets)
    endif()
endif()

# ─── Consumer-face checks (multi-rhi.md §6 C2; C1 / C4 are tools/consumer_face/*.py) ─
include(cmake/PictorConsumerFaceChecks.cmake)

# ─── Tests (opt-in via CTest) ────────────────────────────────────────
if(PICTOR_BUILD_TESTS AND NOT PICTOR_MOBILE)
    enable_testing()
    add_subdirectory(tests)
endif()

# ─── Developer tools (opt-in) ────────────────────────────────────────
# Exposes developer conveniences under tools/. The feature-selector targets
# do not add code to libpictor; visus_migrate is a separate small executable.
# When PICTOR_BUILD_TOOLS=ON the available targets include:
#
#   pictor_feature_selector  — open tools/feature-selector/index.html
#   pictor_measure_sizes     — rebuild libpictor once per toggle and
#                              write measurements.json for the selector
#   visus_migrate            — migrate v1 *.visus.json to canonical v2
#
# The feature selector is a static HTML tool so it runs anywhere with a
# browser (including file://). The measure target needs Python 3 on PATH.
# visus_migrate — v1 *.visus.json → v2 の headless CLI (tools/visus_migrate)。
# developer tool として PICTOR_BUILD_TOOLS に従う。既定 CI は
# PICTOR_BUILD_TESTS=ON なので CLI の薄い main も継続してコンパイルされる一方、
# library-only consumer が tests/tools を両方無効にした場合は余計な executable を作らない。
if((PICTOR_BUILD_TOOLS OR PICTOR_BUILD_TESTS) AND
   NOT PICTOR_MOBILE AND NOT PICTOR_BUILD_WEBGL)
    add_executable(visus_migrate tools/visus_migrate/main.cpp)
    target_link_libraries(visus_migrate PRIVATE pictor)
    if(MSVC)
        target_compile_options(visus_migrate PRIVATE /utf-8)
    endif()
endif()

if(PICTOR_BUILD_TOOLS AND NOT PICTOR_MOBILE)
    set(_pictor_tools_selector "${CMAKE_SOURCE_DIR}/tools/feature-selector/index.html")
    if(EXISTS "${_pictor_tools_selector}")
        if(WIN32)
            add_custom_target(pictor_feature_selector
                COMMAND cmd /c start "" "${_pictor_tools_selector}"
                COMMENT "Opening feature-selector in the default browser")
        elseif(APPLE)
            add_custom_target(pictor_feature_selector
                COMMAND open "${_pictor_tools_selector}"
                COMMENT "Opening feature-selector in the default browser")
        else()
            add_custom_target(pictor_feature_selector
                COMMAND xdg-open "${_pictor_tools_selector}"
                COMMENT "Opening feature-selector in the default browser")
        endif()

        find_package(Python3 QUIET COMPONENTS Interpreter)
        if(Python3_Interpreter_FOUND)
            add_custom_target(pictor_measure_sizes
                COMMAND ${Python3_EXECUTABLE}
                    "${CMAKE_SOURCE_DIR}/tools/feature-selector/scripts/measure_sizes.py"
                    --src-dir   "${CMAKE_SOURCE_DIR}"
                    --build-dir "${CMAKE_BINARY_DIR}/_measure"
                    --config    "$<CONFIG>"
                    --out       "${CMAKE_SOURCE_DIR}/tools/feature-selector/measurements.json"
                COMMENT "Measuring per-feature libpictor size — this rebuilds multiple times, be patient")
        endif()

        message(STATUS "Pictor: developer tools enabled (tools/feature-selector)")
    else()
        message(WARNING "Pictor: PICTOR_BUILD_TOOLS=ON but tools/feature-selector not found")
    endif()
endif()
