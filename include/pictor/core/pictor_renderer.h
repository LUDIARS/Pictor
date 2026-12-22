#pragma once

#include "pictor/core/types.h"
#include "pictor/core/camera.h"
#include "pictor/core/mobile_lifecycle.h"
#include "pictor/core/world_clock.h"
#include "pictor/memory/memory_subsystem.h"
#include "pictor/scene/scene_registry.h"
#include "pictor/update/update_scheduler.h"
#include "pictor/batch/batch_builder.h"
#include "pictor/culling/culling_system.h"
#include "pictor/gpu/gpu_buffer_manager.h"
#include "pictor/gpu/gpu_driven_pipeline.h"
#include "pictor/pipeline/pipeline_profile.h"
#include "pictor/pipeline/render_pass_scheduler.h"
#include "pictor/pipeline/compiled_path_driver.h"
#include "pictor/pipeline/compiled_batch_recorder.h"
#include "pictor/profiler/profiler.h"
#include "pictor/profiler/overlay_renderer.h"
#include "pictor/profiler/stats_overlay.h"
#include "pictor/profiler/data_exporter.h"
#include "pictor/profiler/perf_query_api.h"
#include "pictor/data/data_handler.h"
#include "pictor/data/data_query_api.h"
#include "pictor/gi/gi_lighting_system.h"
#include "pictor/gi/gi_bake.h"
#include "pictor/animation/animation_system.h"
#include "pictor/core/renderer_subsystem_manager.h"
#include "pictor/core/mobile_lifecycle_controller.h"
#include "pictor/core/gi_facade.h"
#include "pictor/tap/frame_tap.h"
#include "pictor/tap/frame_tap_name_table.h"
#include <memory>

namespace pictor {

/// Renderer initialization config
struct RendererConfig {
    std::string       initial_profile = "Standard";
    MemoryConfig      memory_config;
    UpdateConfig      update_config;
    uint32_t          screen_width  = 1920;
    uint32_t          screen_height = 1080;
    bool              profiler_enabled = true;
    OverlayMode       overlay_mode = OverlayMode::STANDARD;

    /// Mobile auto-downgrade policy. Off by default — desktop
    /// hosts leave `enabled = false`. Android / iOS hosts that
    /// want Pictor to swap to `low_profile_name` on thermal
    /// throttling flip `enabled = true`.
    MobileAutoDowngradePolicy mobile_downgrade;

    /// フレームタップ (spec/feature/frame-tap.md)。 `PICTOR_FRAME_TAP` と同じ書式
    /// ("stdout" / "-" / ファイルパス / "off")。 空なら環境変数を読む。 既定は無効。
    std::string       frame_tap;
};

/// Main Pictor renderer — public API entry point (§12).
///
/// Lifecycle:
///   Initialize(config) → [BeginFrame → Render → EndFrame]* → Shutdown
///
/// Manages all subsystems and orchestrates the rendering pipeline.
class PictorRenderer {
public:
    PictorRenderer();
    ~PictorRenderer();

    PictorRenderer(const PictorRenderer&) = delete;
    PictorRenderer& operator=(const PictorRenderer&) = delete;

    // ---- Lifecycle (§12) ----

    /// Initialize backend, memory, profiler, default profile
    void initialize();
    void initialize(const RendererConfig& config);

    /// Shutdown: release all resources, GPU sync
    void shutdown();

    bool is_initialized() const { return initialized_; }

    // ---- Frame Rendering (§12) ----

    /// Begin frame: fence wait + Frame Allocator reset + Profiler frame start
    /// `delta_time` は実時間の経過として受け、 `world_clock()` で FrameTime を作る。
    /// 時計が既定 (倍率 1・停止なし) なら従来と同じ挙動 (spec/feature/world-clock.md PC-WC-3)。
    void begin_frame(float delta_time);

    /// ホストが自分でワールド時間を決めるとき用。 `world_clock()` は掛けず、
    /// 渡された FrameTime をそのまま使う (時計の累積も進めない)。
    void begin_frame(const FrameTime& time);

    /// Render with given camera and scene
    void render(const Camera& camera);

    /// End frame: present
    void end_frame();

    // ---- Object Operations (§12) ----

    ObjectId register_object(const ObjectDescriptor& desc);
    void     unregister_object(ObjectId id);
    void     update_transform(ObjectId id, const float4x4& transform);

    // ---- Compute Update (§12) ----

    void set_compute_update_shader(ShaderHandle shader);

    // ---- Profile Operations (§12) ----

    bool set_profile(const std::string& name);
    void register_custom_profile(const PipelineProfileDef& def);
    const std::string& current_profile_name() const;

    /// Load a pipeline profile from an external JSON file (系統A external
    /// config, see pipeline_profile_serializer.h), register it, and make it
    /// the active profile — re-running apply_profile() so the RenderPassScheduler,
    /// GI system, GPU-driven pipeline and update scheduler all reconfigure.
    /// This is the runtime-reload seam for tooling (e.g. the Ergo-web editor).
    /// partial JSON の基底は現在 active な profile。ただし同じ path を読み
    /// 直したときは最初の読込時の基底を再利用するので、`reload_profile_from_source()`
    /// と同じく「JSON から消した override は基底値へ戻る」。
    /// Returns false on I/O or parse error; `error` (optional) carries why.
    bool load_profile_from_file(const std::string& path,
                                std::string*       error = nullptr);

    /// Re-apply the currently active profile after it has been mutated in
    /// place (e.g. re-registered via register_custom_profile with the same
    /// name). Reconfigures all downstream subsystems. No-op if uninitialized.
    void reload_active_profile();

    /// 現在の profile を `load_profile_from_file()` で読んだファイルパス。
    /// 別 profile への `set_profile()` / 同名 profile の
    /// `register_custom_profile()` / `shutdown()` の後は空になる
    /// (現在の profile を選び直すだけの `set_profile()` では解除しない)。
    /// ホットリロード (`pipeline_hot_reload.h`) が監視対象にする。
    const std::string& profile_source_path() const { return profile_source_path_; }

    /// `profile_source_path()` をディスクから読み直して再適用する。
    /// 現在の profile がファイル由来でなければ false。
    /// partial JSON の基底は最初の file load 時点に固定されるため、削除した
    /// override は前回の file-derived 値を残さず、その基底値へ戻る。
    /// パイプライン設定 (構造) のホットリロード用 seam — 値の変更は
    /// リロードではなく register_custom_profile + reload_active_profile で
    /// プログラム的に流し込む (`pipeline-hot-reload.md`)。
    bool reload_profile_from_source(std::string* error = nullptr);

    // ---- Mobile Lifecycle ----
    //
    // Platform hosts (Android JNI / iOS) forward OS-level
    // lifecycle events here. `begin_frame` / `render` / `end_frame`
    // become no-ops while `lifecycle()` is not `ACTIVE`; the
    // scene graph, handles, and GPU resources are otherwise
    // preserved so resume is cheap.

    void on_pause();             // → LifecycleState::PAUSED
    void on_resume();            // → LifecycleState::ACTIVE
    void on_suspend();           // → LifecycleState::SUSPENDED (stricter than pause)
    void on_surface_lost();      // swap-chain invalid; host will recreate
    void on_surface_regained();  // clears SURFACE_LOST; state restored
    void on_low_memory(MemoryPressure level);
    void on_thermal_state(ThermalState state);

    MobileLifecycleSnapshot lifecycle_snapshot() const;

    /// Install an observer that receives lifecycle transitions.
    /// Ownership stays with the caller; pass nullptr to detach.
    void set_lifecycle_observer(IMobileLifecycleObserver* observer);

    /// Configure / mutate the auto-downgrade policy at runtime.
    void set_mobile_downgrade_policy(const MobileAutoDowngradePolicy& policy);

    // ---- Profiler (§12) ----

    void set_profiler_enabled(bool enabled);
    void set_overlay_mode(OverlayMode mode);
    const FrameStats& get_frame_stats() const;

    // ---- Stats Overlay (S key toggle) ----

    /// Toggle stats overlay visibility
    void toggle_stats_overlay();

    /// Set stats overlay visibility explicitly
    void set_stats_overlay_visible(bool visible);

    /// Check if stats overlay is visible
    bool is_stats_overlay_visible() const;

    /// Build current scene summary for external queries
    SceneSummary get_scene_summary() const;

    // ---- World Time (spec/feature/world-clock.md) ----

    /// `begin_frame(float)` が通す時計。 倍率 (`set_time_scale`) と停止 (`set_paused`)。
    WorldClock&       world_clock()       { return world_clock_; }
    const WorldClock& world_clock() const { return world_clock_; }

    /// 直近の begin_frame で決まった時間。 world_delta でアニメーション・データ更新・
    /// フレームタップの `t` が進み、 real_delta は計測用。
    const FrameTime& frame_time() const { return frame_time_; }

    // ---- Frame Tap (spec/feature/frame-tap.md) ----

    /// フレームごとの描画リストを 1 行の JSON (render-tap/1) で外へ出すタップ。 既定は無効。
    /// `set_sink()` で有効化 / `disable()` で無効化 (end 行を出して閉じる)。 UI は host が
    /// `UIRenderer::set_frame_tap(&renderer.frame_tap())` で同じタップへ流す。
    /// 観測者 ID は `frame_tap().set_observer_id()`、 ゲーム時刻 / tick は
    /// `frame_tap().clock().set_game_time()` / `set_game_tick()` (与えなければ
    /// `begin_frame()` の world_delta の累積が `t` になり、 tick は出ない)。
    FrameTap&       frame_tap()       { return frame_tap_; }
    const FrameTap& frame_tap() const { return frame_tap_; }

    /// タップの ID に使うアセット名表。 `register_mesh_data()` のメッシュ名は自動で入る。
    /// マテリアル名・UI テクスチャ名は host が入れる (無ければ unnamed)。
    FrameTapNameTable&       frame_tap_names()       { return frame_tap_names_; }
    const FrameTapNameTable& frame_tap_names() const { return frame_tap_names_; }

    // ---- Animation System ----

    /// Access the animation system
    AnimationSystem&       animation()       { return *animation_system_; }
    const AnimationSystem& animation() const { return *animation_system_; }

    // ---- Extension Points (§12.2) ----

    void set_update_callback(IUpdateCallback* callback);
    void set_culling_provider(ICullingProvider* provider);
    void set_batch_policy(IBatchPolicy* policy);
    void set_job_dispatcher(IJobDispatcher* dispatcher);
    void register_custom_pass(ICustomRenderPass* pass);

    // ---- Data Handler ----

    /// Register a texture via the data handler
    TextureHandle register_texture(const TextureDescriptor& desc);
    void unregister_texture(TextureHandle handle);

    /// Register a mesh with flexible vertex data via the data handler
    MeshHandle register_mesh_data(const MeshDataDescriptor& desc);
    void unregister_mesh_data(MeshHandle handle);

    /// Register a 3D model (skin meshes, rig, animations) via the data handler
    ModelHandle register_model(const ModelDescriptor& desc);
    void unregister_model(ModelHandle handle);

    /// Access the data handler directly
    DataHandler&       data_handler()       { return *data_handler_; }
    const DataHandler& data_handler() const { return *data_handler_; }

    /// Create a read-only query API for external tools/editors
    DataQueryAPI create_query_api() const { return DataQueryAPI(*data_handler_); }

    /// Create a read-only performance / DoD-cache introspection API for external
    /// tools (Ergo の pictor_perf プラグイン)。レンダーループには触れず、既存
    /// サブシステムの状態を読むだけ (spec/subsystem/perf_introspection.md)。
    PerfQueryAPI create_perf_query_api() const {
        return PerfQueryAPI(*scene_, *memory_, *batch_builder_, *profiler_);
    }

    /// Read-only access to the batch builder (per-batch 計測 / 適格性照合用)。
    const BatchBuilder& batch_builder() const { return *batch_builder_; }

    // ---- GI Lighting ----

    /// Set the primary directional light for shadow mapping
    void set_directional_light(const DirectionalLight& light);

    /// Upload light probe irradiance data for GI
    void upload_gi_probe_data(const float* sh_data, uint32_t probe_count);

    /// Access GI system configuration
    void set_gi_config(const GIConfig& config);
    GILightingSystem* gi_system() { return gi_system_; }

    // ---- GI Bake (static objects) ----

    /// Bake GI data for all static-pool objects (blocking)
    GIBakeResult bake_static_gi();

    /// Bake with progress callback (return false to cancel)
    GIBakeResult bake_static_gi(BakeProgressCallback progress);

    /// Apply baked result to GPU for runtime use
    void apply_bake(const GIBakeResult& result);

    /// Mark bake as stale (call after modifying static objects)
    void invalidate_bake();

    /// Save / load bake data
    bool save_bake(const std::string& path, const GIBakeResult& result);
    GIBakeResult load_bake(const std::string& path);

    /// Set a data provider for bake (extra lights, emissive surfaces, etc.)
    void set_bake_data_provider(IBakeDataProvider* provider);

    /// Access bake system
    GIBakeSystem* bake_system() { return bake_system_; }

    // ---- Compiled Render Graph (系統B host-driven 経路の配線, §3.5) ----
    //
    // 実描画コマンドの発行は host-driven: host が VulkanContext / 3 registry
    // を構築した上で `compile_render_graph()` を 1 回呼び、 フレームループの
    // コマンドバッファ記録中に `render_compiled()` を呼ぶ。 プロファイル切替
    // (set_profile / load_profile_from_file / reload_active_profile) 時は
    // 自動で再 compile される。 swapchain resize 時は registries を再構築後、
    // `compile_render_graph()` を呼び直すこと。
    //
    // Managed の `render()` (culling / batch build / custom pass) と併用する:
    // render() がフレームの CPU 側データを組み、 render_compiled() がそれを
    // GPU コマンドへ落とす。 draw call / triangle 統計は recorder 経由の
    // オーバーロードが実測値を profiler へ集計する (虚偽統計の是正, D-2)。

#ifdef PICTOR_HAS_VULKAN
    /// Compile the active profile into a CompiledGraph and install it on the
    /// scheduler. Registries / device は借用 (host 所有、 呼び出し以降も生存
    /// 必須)。 失敗時 false (詳細は stderr)。
    bool compile_render_graph(VkDevice                   device,
                              const AttachmentRegistry&  attachments,
                              const RenderPassRegistry&  render_passes,
                              const FramebufferRegistry& framebuffers,
                              uint32_t                   flight_count,
                              uint32_t                   swapchain_image_count);

    /// CompiledGraph の GPU リソースを解放して compiled 経路を解除する。
    /// VkDevice 破棄前に呼ぶこと (shutdown() からも安全に呼ばれる)。
    void release_render_graph();

    /// True if a compiled graph is installed on the scheduler.
    bool has_compiled_render_graph() const;

    /// Iterate the compiled graph and record GPU commands. Host のコマンド
    /// バッファ記録中 (begin_frame → render → ここ → end_frame) に呼ぶ。
    /// `record` 版: pass 記録は完全に host 責務 (統計は host が profiler へ)。
    void render_compiled(VkCommandBuffer cmd, uint32_t flight_index,
                         uint32_t image_index,
                         const RenderPassScheduler::PassRecordFn& record);

    /// `recorder` 版: BatchBuilder のバッチを CompiledBatchRecorder で記録し、
    /// 実測 draw call / triangle 数を profiler へ集計する。
    void render_compiled(VkCommandBuffer cmd, uint32_t flight_index,
                         uint32_t image_index, CompiledBatchRecorder& recorder);
#endif // PICTOR_HAS_VULKAN

    // ---- Post-Process ----
    // host-driven の `pictor::PostProcessPipeline` を使う。 ホストがシーンを
    // HDR ターゲットへ描き、 自前で initialize_vulkan / record する
    // (PrivateGame WorldRenderer 参照)。 PictorRenderer は関与しない。

    // ---- Data Export (§13.7) ----

    void begin_profiler_recording(const std::string& path);
    void end_profiler_recording();
    bool export_profiler_json(const std::string& path);
    bool export_profiler_chrome_tracing(const std::string& path);
    bool export_profiler_csv(const std::string& path);

    // ---- Subsystem Access ----

    MemorySubsystem&        memory()          { return *memory_; }
    SceneRegistry&          scene()           { return *scene_; }
    Profiler&               profiler()        { return *profiler_; }
    PipelineProfileManager& profile_manager() { return *profile_manager_; }

private:
    /// `base` を既定値として profile file を読み、登録・適用する。
    /// source tracking は呼び出し側が成功後に更新する。
    bool apply_profile_file_(const std::string&        path,
                             const PipelineProfileDef& base,
                             std::string*              error);

    void clear_profile_source_();

    /// Profile switch procedure (§8.4)。 subsystems_.apply_profile に委譲した後、
    /// 動的に生成/破棄される alias (gpu_pipeline_ / gi_system_ / bake_system_) を再同期。
    void apply_profile(const PipelineProfileDef& profile);

    /// subsystems_ が所有する実体から非所有 alias を取り直す。
    void sync_subsystem_aliases_();

    bool is_frame_work_suppressed_() const;

    /// `config_.frame_tap` (空なら `PICTOR_FRAME_TAP`) に従って配送先を付ける。
    /// 開けなければ stderr に理由を出して無効のまま (無言で別経路へ逃げない)。
    void configure_frame_tap_();

    /// begin_frame の共通部 (初期化・lifecycle 判定は呼び出し側で済ませる)。
    void begin_frame_impl_(const FrameTime& time);

    /// カリング後のフレームをタップへ記録する (タップ有効時だけ呼ばれる)。
    void record_frame_tap_(const Camera& camera);

    bool initialized_ = false;

    // サブシステムの所有・構築順序・プロファイル再構成は manager に集約 (D-1)。
    RendererSubsystemManager subsystems_;

    // 非所有 alias (subsystems_ が所有)。 本体 hot path / API 実装の簡潔さのために
    // 保持し、 initialize() / apply_profile() 後に sync_subsystem_aliases_() で更新。
    MemorySubsystem*        memory_             = nullptr;
    SceneRegistry*          scene_              = nullptr;
    UpdateScheduler*        update_scheduler_   = nullptr;
    BatchBuilder*           batch_builder_      = nullptr;
    CullingSystem*          culling_            = nullptr;
    GPUBufferManager*       gpu_buffer_manager_ = nullptr;
    GPUDrivenPipeline*      gpu_pipeline_       = nullptr;
    PipelineProfileManager* profile_manager_    = nullptr;
    /// 現在の file-backed profile の読込元 (それ以外なら空)。
    std::string             profile_source_path_;
    /// file profile の初回読込時に使った基底。reload でも同じ基底を使い、
    /// JSON から削除された override が前回値として残らないようにする。
    PipelineProfileDef      profile_source_base_;
    bool                    has_profile_source_base_ = false;
    RenderPassScheduler*    pass_scheduler_     = nullptr;
    Profiler*               profiler_           = nullptr;
    OverlayRenderer*        overlay_            = nullptr;
    StatsOverlay*           stats_overlay_      = nullptr;
    DataExporter*           data_exporter_      = nullptr;
    DataHandler*            data_handler_       = nullptr;
    GILightingSystem*       gi_system_          = nullptr;
    GIBakeSystem*           bake_system_        = nullptr;
    AnimationSystem*        animation_system_   = nullptr;

    // 切り出したコントローラ / ファサード (initialize で生成)。
    std::unique_ptr<MobileLifecycleController> mobile_;
    std::unique_ptr<GIFacade>                  gi_facade_;

    // 系統B compiled 経路: profile → CompiledGraph のライフサイクル管理
    // (compile / プロファイル切替時の再 compile / 解放)。 headless ビルド
    // では常に disengaged のスタブ。
    CompiledPathDriver compiled_driver_;

    // フレームタップ。 OFF の間は render() / end_frame() の分岐 1 つずつだけが残る。
    FrameTap          frame_tap_;
    FrameTapNameTable frame_tap_names_;
    double            frame_tap_time_ = 0.0;

    RendererConfig config_;
    WorldClock     world_clock_;
    FrameTime      frame_time_;
    uint64_t       frame_number_   = 0;
};

} // namespace pictor
