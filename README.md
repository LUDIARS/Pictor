# Pictor

**Data-Driven Rendering Pipeline Module v2.1**

Pictorは、描画オブジェクトの一元管理と最適な描画パイプラインの自動選択を行うレンダリングパイプラインモジュールです。特定のインタフェースを通じてオブジェクト記述子(ObjectDescriptor)を受け付け、データ駆動設計(DOD)に基づく高効率なレンダリングを実行します。

> 📘 **ドキュメントサイト** (GitHub Pages): [https://ludiars.github.io/pictor/](https://ludiars.github.io/pictor/)
> — サービスの役割・特徴・設計の概要、ドメイン/機能の[グラフビュー](https://ludiars.github.io/pictor/graph.html)、
> トグル展開できる[API リファレンス](https://ludiars.github.io/pictor/api.html)、[spec↔code レビュー](https://ludiars.github.io/pictor/review.html)。
> ソースは [`/docs`](docs/) 配下。Pages は Settings → Pages → Source: **GitHub Actions** で有効化。

---

## セットアップ

> 用途別のビルド設定は [`spec/setup/`](spec/setup/) にまとめてある:
> [ビルド手順](spec/setup/build.md) / [ビルドオプション](spec/setup/build-options.md) / [consumer への組み込み](spec/setup/integration.md)。

### 必要要件

| 項目 | 要件 |
|------|------|
| CMake | 3.20 以上 |
| C++ | C++20 対応コンパイラ (GCC / Clang / MSVC) |
| CPU | AVX2 対応 |
| Vulkan SDK | 推奨（GPU機能の有効化に必要） |
| GLFW3 | 自動取得（システム未検出時に FetchContent で取得） |

### 依存関係

| ライブラリ | 取得方法 |
|-----------|---------|
| **Vulkan SDK** | システムインストールが必要（[LunarG](https://vulkan.lunarg.com/) からダウンロード） |
| **GLFW 3.4** | システムにあればそれを使用、なければ CMake の FetchContent で自動ダウンロード |

### ビルド

```bash
git clone <repository-url>
cd Pictor
cmake -B build
cmake --build build
```

#### デモ付きビルド（Vulkan + GLFW）

`PICTOR_BUILD_DEMO`（デフォルト `ON`）が有効なら、デモとベンチマークがビルドされます。
ベンチマークや一部の headless デモは Vulkan/GLFW 無しでもビルド・実行できますが、
ウィンドウを開くデモは Vulkan SDK + GLFW が必要です。GLFW はシステムになくても
FetchContent で自動取得されます。

```bash
# デモ + ベンチマーク付きフルビルド（PICTOR_BUILD_DEMO はデフォルト ON）
cmake -B build -DPICTOR_ENABLE_PROFILER=ON
cmake --build build

# ベンチマーク実行（GPU Compute モード）
./build/pictor_benchmark

# ベンチマーク実行（CPU モード）
./build/pictor_benchmark --cpu

# Vulkan ウィンドウデモ実行（Vulkan + GLFW が揃っている場合のみビルドされる）
./build/pictor_demo
```

#### ライブラリのみビルド（デモなし）

```bash
cmake -B build -DPICTOR_BUILD_DEMO=OFF
cmake --build build
```

**ビルドオプション:**

| オプション | デフォルト | 説明 |
|-----------|-----------|------|
| `PICTOR_BUILD_DEMO` | `ON` | デモアプリ群（ベンチマーク含む）をビルド。ウィンドウデモは Vulkan + GLFW が必要 |
| `PICTOR_BUILD_TOOLS` | `OFF` | 開発者ツール target（feature-selector 等）を有効化 |
| `PICTOR_BUILD_TESTS` | `ON` | headless テストスイート（CTest）をビルド |
| `PICTOR_ENABLE_PROFILER` | `ON` | 組込みプロファイラを有効化 |
| `PICTOR_USE_LARGE_PAGES` | `OFF` | 2MB ラージページによるメモリ確保を有効化 |
| `PICTOR_BUILD_WEBGL` | `OFF` | WebGL2 バックエンド（Emscripten、別ライブラリ `pictor_webgl`）をビルド |
| `PICTOR_BUILD_C_API` | `OFF` | C ABI エクスポート（WASM / Capacitor / N-API 等の上位向け、 `pictor_c_api` 静的ライブラリ + `include/pictor/c_api.h`） |
| `PICTOR_ENABLE_RIVE` | `OFF` | Rive Renderer 統合を有効化（prebuilt rive-runtime が必要、`cmake/FindRive.cmake` 参照） |

**出力:**

- `libpictor.a` — 静的ライブラリ
- `pictor_demo` — Vulkan ウィンドウデモ（`PICTOR_BUILD_DEMO=ON` かつ Vulkan + GLFW 必要）
- `pictor_benchmark` — 1M Spheres ベンチマーク実行ファイル（`PICTOR_BUILD_DEMO=ON`、headless 可）
- その他 `pictor_fbx_demo` / `pictor_text_demo` / `pictor_rive_demo` 等のデモ実行ファイル
- シェーダー / パイプラインプリセットのデモ (PBR・海面・影絵・ポストエフェクト・2D テクスチャ・モバイルプロファイル) と、Ergo でパラメータを調整するデモ集は [LUDIARS/Pinacotheca](https://github.com/LUDIARS/Pinacotheca) にある

### プロジェクトへの組み込み

```cmake
add_subdirectory(Pictor)
target_link_libraries(your_app PRIVATE pictor)
```

ヘッダのインクルード:

```cpp
#include <pictor/pictor.h>
```

---

## インプットフォーマット

Pictorはすべての描画対象を **ObjectDescriptor** として受け付けます。

### ObjectDescriptor

```cpp
struct ObjectDescriptor {
    MeshHandle     mesh;       // メッシュID
    MaterialHandle material;   // マテリアルID
    float4x4       transform;  // ワールド変換行列 (64B, キャッシュライン整列)
    AABB           bounds;     // バウンディングボックス (min + max, 24B)
    uint16_t       flags;      // 分類・属性フラグ (下記参照)
    uint64_t       shaderKey;  // レンダーステート識別子
    uint32_t       materialKey;// マテリアル・テクスチャ識別子
    uint8_t        lodLevel;   // LOD レベル (0-255)
};
```

### 属性フラグ

| Bit | 名称 | 説明 |
|-----|------|------|
| 0 | `STATIC` | 静的オブジェクト（トランスフォーム不変） |
| 1 | `DYNAMIC` | 動的オブジェクト（毎フレーム更新） |
| 2 | `GPU_DRIVEN` | GPU Compute Shader で更新・カリング |
| 3 | `CAST_SHADOW` | シャドウマップ書込対象 |
| 4 | `RECEIVE_SHADOW` | シャドウ受け対象 |
| 5 | `TRANSPARENT` | 半透明描画 |
| 6 | `TWO_SIDED` | 両面描画 |
| 7 | `INSTANCED` | インスタンシング描画対象 |
| 8-9 | `LAYER` | レンダリングレイヤー (0-3) |

### 登録 API

```cpp
ObjectId register_object(const ObjectDescriptor& desc);
void     unregister_object(ObjectId id);
void     update_transform(ObjectId id, const float4x4& transform);
```

### Camera

```cpp
struct Camera {
    float4x4 view;
    float4x4 projection;
    float3   position;
    Frustum  frustum;   // 6平面
};
```

---

## パイプライン設計

Pictorのパイプラインは3層構造で構成されます。レイヤー間のデータ受け渡しはSoAストリームの参照（ポインタ + count）で行い、コピーを最小化します。

```
┌─────────────────────────────────────────────────────────┐
│  Front-End Layer (オブジェクト管理)                      │
│  ObjectClassifier → 分類 → Pool配置 (Static/Dynamic/GPU)│
└───────────────────────┬─────────────────────────────────┘
                        │ SoA ストリーム参照
                        ▼
┌─────────────────────────────────────────────────────────┐
│  Middle Layer (バッチング・ソーティング)                  │
│  shaderKey読取 → Radix Sort O(n) → RenderBatch生成      │
│  ※ 実データ移動なし。key-indexペアのみソート             │
└───────────────────────┬─────────────────────────────────┘
                        │ RenderBatch
                        ▼
┌─────────────────────────────────────────────────────────┐
│  Back-End Layer (コマンド発行)                           │
│  PipelineProfile → RenderPass実行順決定 → DrawCommand発行│
└─────────────────────────────────────────────────────────┘
```

### フレーム実行フロー

1. **BeginFrame** — GPU Fence待機、Frame Allocator リセット
2. **UpdateScheduler.update()** — プール種別に応じた更新戦略を選択
   - Static Pool: 更新なし
   - Dynamic Pool (≤10K): CPU 並列ジョブ
   - Dynamic Pool (>10K): CPU 並列 + Non-Temporal Store
   - GPU Driven Pool: Compute Shader 更新
3. **CullingSystem.cull()** — 多段カリング
   - Level 1: CPU Frustum Culling (Flat BVH)
   - Level 2: CPU Occlusion (オプション)
   - Level 3: GPU Hi-Z Culling (Compute Shader)
4. **BatchBuilder.build()** — sortKey生成 → Radix Sort → RenderBatch構築
5. **RenderPassScheduler.execute()** — プロファイルに基づくパス実行とDrawCommand発行
6. **EndFrame** — GPU submit + present、プロファイラ統計集約

---

## レンダリングエンジンの責務

### PictorRenderer

`PictorRenderer` はパイプライン全体を統括するエントリポイントです。

```cpp
RendererConfig config;
config.initial_profile = "Standard";
config.profiler_enabled = true;

PictorRenderer renderer;
renderer.initialize(config);

// オブジェクト登録
ObjectId id = renderer.register_object(desc);

// 毎フレーム
renderer.begin_frame(delta_time);
renderer.render(camera);
renderer.end_frame();
```

### サブシステム一覧

| サブシステム | 責務 |
|-------------|------|
| **MemorySubsystem** | Frame Allocator (バンプ), Pool Allocator, GPU Memory Allocator |
| **SceneRegistry** | Object Pool管理、SoAストリーム確保・拡張 |
| **ObjectClassifier** | 登録時のStatic/Dynamic/GPU Driven判定とPool振り分け |
| **UpdateScheduler** | データ更新戦略選択 (CPU並列 / Compute Update) |
| **BatchBuilder** | shaderKeyストリームからRenderBatch生成 (間接インデックス参照) |
| **CullingSystem** | Flat BVH走査、Frustum Culling、Hi-Z GPU Culling |
| **GPUBufferManager** | メッシュプール、SoA SSBO、インスタンスバッファのサブアロケーション |
| **GPUDrivenPipeline** | Compute Update → Cull → LOD Select → Compact Draw |
| **RenderPassScheduler** | PipelineProfileに基づくパス順序決定と実行 |
| **CommandEncoder** | DrawCommand生成とVkCommandBuffer記録 |
| **Profiler** | FPS, パス別GPU/CPU時間, メモリ統計, オーバーレイUI |
| **DataHandler** | テクスチャ・頂点データの統合管理ファサード |
| **DataQueryAPI** | 外部ツール向け読み取り専用クエリAPI |
| **TextureRegistry** | テクスチャ登録・GPUメモリ管理 |
| **VertexDataUploader** | 柔軟な頂点レイアウトによるメッシュ登録・GPU転送 |
| **BaseMaterialBuilder** | Fluent APIによるPBRマテリアル構築・パス別バリアント生成 |
| **MaterialRegistry** | BuiltMaterial の一元管理・O(1)ルックアップ |
| **GILightingSystem** | シャドウマップ(CSM)・SSAO・Light Probe による GI プリパス |
| **GIBakeSystem** | 静的オブジェクトのオフライン GI ベイク (Shadow/AO/Irradiance/Lightmap) |
| **VulkanContext** | Vulkan インスタンス・デバイス・スワップチェーン管理 |

### SoAデータモデル

全オブジェクトデータは構造体ではなく、同一インデックスで紐付けられた並列配列(SoAストリーム)として管理されます。

| グループ | ストリーム | 用途 |
|---------|-----------|------|
| **A (Hot - カリング)** | `bounds[]`, `visibilityFlags[]` | 毎フレーム読取。Frustum Culling, BVH走査 |
| **B (Hot - ソート)** | `shaderKeys[]`, `sortKeys[]`, `materialKeys[]` | 毎フレーム読取。バッチキー生成、Radix Sort |
| **C (Hot - Transform)** | `transforms[]`, `prevTransforms[]` | Dynamic Poolのみ毎フレーム書込 |
| **D (Cold - メタデータ)** | `meshHandles[]`, `materialHandles[]`, `lodLevels[]`, `flags[]` | 登録・変更時のみアクセス |

### バッチ戦略

| Pool | 描画方式 |
|------|---------|
| Static | Multi Draw Indirect (Base Vertex Offset) |
| Dynamic | Instanced Draw (SSBO Transform Upload) |
| GPU Driven | Indirect Draw Count (GPU がコマンド生成) |

### レンダリングパス

PipelineProfileにより以下のパスを切り替え可能です:

- **Forward** — シンプルなパーオブジェクトシェーディング
- **Forward+** — ライトカリング付きフォワード
- **Deferred** — GBuffer + ライティングパス
- **Hybrid** — Deferred + Forward (半透明)

---

## データハンドラ

`DataHandler` はテクスチャと頂点データの登録・アップロードを統合管理するファサードです。レンダラ内部と外部ツールの双方から利用できます。

### テクスチャ管理

```cpp
// テクスチャ登録（即時アップロードまたは遅延アップロード）
TextureDescriptor tex_desc;
tex_desc.name   = "brick_albedo";
tex_desc.width  = 1024;
tex_desc.height = 1024;
tex_desc.format = TextureFormat::RGBA8_SRGB;

TextureHandle tex = renderer.register_texture(tex_desc);

// 後からデータをアップロード（ミップレベル指定可）
renderer.data_handler().textures().upload_texture_data(tex, pixels, size, /*mip=*/0);
```

### メッシュ管理

```cpp
// 柔軟な頂点レイアウトでメッシュを登録
MeshDataDescriptor mesh_desc;
mesh_desc.name = "cube";
mesh_desc.layout.attributes = {
    {VertexSemantic::POSITION, VertexAttributeType::FLOAT3, 0},
    {VertexSemantic::NORMAL,   VertexAttributeType::FLOAT3, 12},
    {VertexSemantic::TEXCOORD0,VertexAttributeType::FLOAT2, 24},
};
mesh_desc.vertex_data      = vertices;
mesh_desc.vertex_data_size = sizeof(vertices);
mesh_desc.vertex_count     = 24;

MeshHandle mesh = renderer.register_mesh_data(mesh_desc);
```

### 外部クエリAPI

レベルエディタやアセットブラウザ等の外部ツール向けに、読み取り専用のクエリAPIを提供します。

```cpp
DataQueryAPI query = renderer.create_query_api();

// サマリー取得
DataSummary summary = query.get_summary();

// テクスチャ一覧をイテレーション
query.for_each_texture([](const TextureInfo& info) {
    printf("Texture: %s (%dx%d)\n", info.name.c_str(), info.width, info.height);
});

// JSON エクスポート（ツール連携用）
std::string json = query.export_json();
```

### フレームタップ（描画リストの JSON Lines 出力）

フレームごとに「どのメッシュ / マテリアルが、どの変換で、画面のどこに、どの順で、どんな可視性の根拠で」
描画へ出したかを、Commentarii の描画タップ契約 **render-tap/1** の 1 行 JSON で外へ出します。画素や GPU
バッファの読み戻しはしません。既定は OFF で、OFF の間は `render()` / `end_frame()` の分岐 1 つずつだけが
残ります。詳細は [spec/feature/frame-tap.md](spec/feature/frame-tap.md)、出力形式の正本は Commentarii の
`spec/feature/render-tap-contract.md` / `schema/render-frame.schema.json` です。

```bash
PICTOR_FRAME_TAP=stdout        ./your_host   # 標準出力へ JSON Lines
PICTOR_FRAME_TAP=frames.jsonl  ./your_host   # ファイルへ追記 (LF 固定)
```

```cpp
RendererConfig cfg;
cfg.frame_tap = "frames.jsonl";                 // 起動オプション (環境変数より優先、"off" で無効)
renderer.initialize(cfg);

// または API でコールバックへ (disable() / shutdown() で end 行を出して閉じる)
renderer.frame_tap().set_sink(std::make_unique<pictor::CallbackFrameTapSink>(
    [](std::string_view line) { /* 1 フレーム 1 行 */ }));

// ID はアセット名由来。メッシュ名は register_mesh_data() から自動で入る。
renderer.frame_tap_names().set_material_name(material, "wood");
ui_renderer.set_frame_tap(&renderer.frame_tap());  // UI pass も同じ行へ

// ホストが与える値 (毎フレーム)
renderer.frame_tap().clock().set_game_time(game_seconds);  // 無ければ delta_time の累積
renderer.frame_tap().clock().set_game_tick(game_tick);     // 任意
ui_renderer.set_frame_tap_annotations(notes.data(), notes.size());  // HP バーの fill / 数字の glyph
```

1 行の形: `{"contract":"render-tap/1","seq":0,"frame":12,"t":0.2,"observer":{"id":"player-camera","viewport":[w,h]},
"camera":{"view":[..16],"projection":[..16]},"passes":[{"name":"scene","kind":"scene","draws":[{"mesh":"crate",
"material":["wood"],"identity":"asset-name","instance":3,"generation":0,"world":[..16],"screen_bbox":[x,y,w,h],
"depth_order":0,"visibility":"frustum-only","tags":[]}]},{"name":"ui","kind":"ui","draws":[...]}]}`、
終了時は `{"contract":"render-tap/1","seq":N,"end":"shutdown"}`。
名前の取れないメッシュは内容ハッシュ `ch:` (`content-hash`)、無ければ `fp:<頂点数+インデックス数の FNV-1a>`
(`count-hash`、識別には使われない) で代用し `tags` に `unnamed` が付きます。
出力は `tools/frame_tap/validate-render-tap.mjs` で Commentarii の schema に照らして検証できます。

---

## マテリアルシステム

`BaseMaterialBuilder` は Fluent API でPBRマテリアルを構築し、レンダーパスごとに最適化されたバリアントを自動生成します。

### マテリアル構築

```cpp
auto mat = BaseMaterialBuilder()
    .albedo(tex_albedo)
    .normal_map(tex_normal)
    .metallic_value(0.0f)
    .roughness_value(0.8f)
    .build(registry.allocate_handle());
```

### パス別バリアント

各マテリアルは登録時にパスごとのバリアントを自動生成します。不要なテクスチャバインディングやフィーチャーフラグが自動的にストリップされ、シェーダーパーミュテーションが最小化されます。

| パスタイプ | 使用されるフィーチャー |
|-----------|---------------------|
| Shadow / Depth-Only | ALPHA_TEST, TWO_SIDED のみ |
| GI | ALBEDO_MAP, EMISSIVE_MAP, ALPHA_TEST, TWO_SIDED, VERTEX_COLOR |
| Opaque / Transparent | 全フィーチャー |

---

## グローバルイルミネーション

### GILightingSystem

マテリアルシェーダから独立したGIプリパスを実行し、結果を読み取り専用テクスチャ/SSBOとして後続パスに提供します。

```
ShadowMapGen → SSAO → GI Probes → (既存シェーダが結果を読み取り)
```

```cpp
// ディレクショナルライト設定
DirectionalLight sun;
sun.direction = {0.5f, -1.0f, 0.3f};
sun.intensity = 1.0f;
renderer.set_directional_light(sun);

// GI設定
GIConfig gi_config;
gi_config.shadow.cascade_count = 3;
gi_config.shadow.resolution    = 2048;
gi_config.ssao.sample_count    = 32;
gi_config.ssao_enabled         = true;
gi_config.gi_probes_enabled    = false; // オプトイン
renderer.set_gi_config(gi_config);
```

### GIBakeSystem

静的オブジェクトに対して高品質なオフラインGIベイクを実行し、ランタイムのGIパスをスキップできます。

```cpp
// ブロッキングベイク
GIBakeResult result = renderer.bake_static_gi();

// プログレス付きベイク
GIBakeResult result = renderer.bake_static_gi([](float progress, const char* stage) {
    printf("[%.0f%%] %s\n", progress * 100, stage);
    return true; // false でキャンセル
});

// 結果をGPUに適用
renderer.apply_bake(result);

// ファイルへの保存/読み込み
renderer.save_bake("scene_gi.bin", result);
GIBakeResult loaded = renderer.load_bake("scene_gi.bin");
```

**ベイクターゲット:**

| ターゲット | 説明 |
|-----------|------|
| SHADOW_MAP | 静的シャドウ深度 + カスケードフラグ |
| AMBIENT_OCCLUSION | オブジェクト空間AO（SSAOより高品質） |
| PROBE_IRRADIANCE | Light Probeグリッドからの放射照度(SH L2) |
| LIGHTMAP | 直接光 + 間接光の統合ライトマップ |

---

## サーフェスプロバイダ

`ISurfaceProvider` インタフェースにより、Pictorをウィンドウシステムから分離しています。

### 組み込みモード（外部ウィンドウ）

ホストアプリケーションが `ISurfaceProvider` を実装し、Pictorに渡します。

```cpp
class MyWindowProvider : public pictor::ISurfaceProvider {
public:
    NativeWindowHandle get_native_handle() const override { /* ... */ }
    SwapchainConfig get_swapchain_config() const override { /* ... */ }
};
```

### スタンドアロンモード（GLFW）

デモ・ツール向けにGLFWベースの実装 `GlfwSurfaceProvider` を同梱しています。

```cpp
GlfwSurfaceProvider surface;
surface.create({.width = 1280, .height = 720, .title = "Pictor Demo"});
```

**対応プラットフォーム:** Win32, Xlib, XCB, Wayland, macOS (Metal), Android

---

## ディレクトリ構成

```
Pictor/
├── include/pictor/
│   ├── pictor.h                  # パブリックAPI (全ヘッダ集約)
│   ├── core/                     # PictorRenderer, 型定義, mobile_lifecycle
│   ├── scene/                    # SceneRegistry, ObjectPool, SoAStream
│   ├── memory/                   # アロケータ群
│   ├── update/                   # UpdateScheduler, JobDispatcher
│   ├── batch/                    # BatchBuilder, RadixSort
│   ├── culling/                  # CullingSystem, FlatBVH
│   ├── gpu/                      # GPUDrivenPipeline, GPUBufferManager
│   ├── pipeline/                 # PipelineProfile, PipelineBuilder, RenderPassScheduler, CommandEncoder
│   ├── profiler/                 # Profiler, Overlay, DataExporter
│   ├── tap/                      # FrameTap (フレームごとの描画リストを JSON Lines で出す)
│   ├── data/                     # DataHandler, TextureRegistry, VertexDataUploader, ModelDataHandler, DataQueryAPI
│   ├── material/                 # BaseMaterialBuilder, MaterialProperty
│   ├── gi/                       # GILightingSystem, GIBakeSystem
│   ├── postprocess/              # PostProcessPipeline, Bloom/DoF/ToneMapping/GaussianBlur
│   ├── text/                     # FontLoader, TextRasterizer, TextImageRenderer, TextSvgRenderer
│   ├── animation/                # AnimationSystem, Skeleton, IKSolver, FBX/BVH importer, 2D/Rive/Lottie/Vector
│   ├── vector/                   # RiveRenderer (Rive Renderer 統合ラッパー)
│   ├── surface/                  # ISurfaceProvider, VulkanContext, GlfwSurfaceProvider
│   └── webgl/                    # WebGL2 バックエンドヘッダ (PICTOR_BUILD_WEBGL 時)
├── src/                          # 実装 (include に対応, ui/ を含む)
├── shaders/                      # Compute Shader (.comp), サンプルシェーダ, postprocess/ui/webgl
├── fonts/                        # デフォルトフォント (default.ttf)
├── demo/                         # デモ群 (benchmark, fbx, fbx_viewer, graphics, mobile, ocean,
│                                 #          postprocess, rive, rive_cube, text, texture2d, webgl 等)
├── tests/                        # headless ユニットテスト (CTest)
├── tools/                        # 開発者向けツール (feature-selector, material-editor)
├── cmake/                        # FindRive.cmake
├── fbx/                          # fbx_viewer デモ用テストアセット (UnityChan, UCL)
├── rive/                         # rive デモ用サンプル .riv アセット
├── third_party/stb/              # stb_image
├── docs/
│   ├── api/                      # クラス定義・インタフェースドキュメント
│   ├── design/                   # 設計ドキュメント (WebGL バックエンド等)
│   └── android-build.md          # Android NDK ビルドセットアップ計画
└── plan.md                       # 技術設計書 (設計の正本)
```

## フォント

デモで使用するデフォルトフォントは `fonts/default.ttf` に配置されています。ビルド時に自動的にビルドディレクトリへコピーされます。

- **使用フォント:** [WDXL Lubrifont JP N](https://fonts.google.com/specimen/WDXL+Lubrifont+TC+N) (Google Fonts)
- **ライセンス:** SIL Open Font License 1.1

カスタムフォントを使用する場合は、`fonts/default.ttf` または `fonts/default.otf` を置き換えてください。

TrueType コレクション（`.ttc`、例: Windows の `YuGothM.ttc` / `meiryo.ttc`）も読み込めます。使うのは先頭の書体で、寸法・文字幅とベクタ文字の輪郭は同じ書体から取ります。CFF 輪郭の書体はベクタ文字に使えません。

---

## ライセンス

See [LICENSE](LICENSE) for details.
