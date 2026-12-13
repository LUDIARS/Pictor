# Culling — 視錐台/空間分割によるカリング

> 実装: `include/pictor/culling/`, `src/culling/`

frustum を入力に可視オブジェクト集合を求める多段カリング。CPU 側 (WorldPartition 広域 → FlatBVH 詳細) と GPU 側 (Hi-Z occlusion) に分かれる。

## CullingSystem (culling_system.h)

オーケストレータ。`SceneRegistry` の各 `ObjectPool` を視錐台でふるい、`uint8_t* visibility_flags` (1=可視/0=cull) を設定する。

```cpp
explicit CullingSystem(SceneRegistry& registry);
void configure_partition(const WorldPartitionConfig&);     // grid 広域分割を有効化
void rebuild_partition(PoolType);                          // static/dynamic の grid 再構築
void build_static_bvh(PoolAllocator&);                     // static は SAH で flat BVH 構築
void refit_dynamic_bvh();                                  // dynamic は bound を bottom-up 更新
void cull(const Frustum&, FrameAllocator&);                // 全段を 1 回で実行
Stats get_stats() const;                                   // total/visible/culled/cells_*/cull_ratio
void set_culling_provider(ICullingProvider*);              // カスタムカリング差替
```

- 入力 `Frustum` は view-projection から `frustum_utils::extract_frustum()` で 6 平面抽出
- 対象プール: `static_pool` (partition+BVH) / `dynamic_pool` (partition+linear) / `gpu_driven_pool` (GPU で cull、CPU flag は全 1)

## FlatBVH (flat_bvh.h)

flat 配列 (DoD) の加速構造。

```cpp
struct alignas(32) BVHNode {           // 32B = 2/cache line
  float3 aabb_min; uint32_t child_or_object_index;   // 内部=左child / leaf=object 開始
  float3 aabb_max; uint32_t flags;                   // bit0=isLeaf, bit1-7=objectCount(≤127)
};
void build(const AABB*, const uint32_t* indices, uint32_t count, PoolAllocator&);  // binned SAH(12bin) + vEB レイアウト
void refit(const AABB*);                                                            // leaf→root bound 更新
bool needs_rebuild(float quality_threshold = 2.0f);
uint32_t query_frustum(const Frustum&, uint32_t* out_visible, uint32_t max) const;  // stack 走査 (64要素)
uint32_t query_aabb(const AABB&, uint32_t* out, uint32_t max) const;
```

- 構築: iterative stack + per-axis binned SAH、leaf ≤4 obj、max node = 2N-1。構築後に BFS 順の **van Emde Boas レイアウト**へ並べ替えて cache 最適化
- refit は構造を保ったまま dynamic 用に bound のみ更新

## WorldPartition (world_partition.h)

一様 3D グリッドの広域分割。

```cpp
struct WorldPartitionConfig { float3 origin; float world_size=10000; float cell_size=100; };
struct PartitionCell { AABB bounds; std::vector<uint32_t> object_indices; };
void configure(const WorldPartitionConfig&);
void rebuild(const AABB*, uint32_t count);
void assign_object(uint32_t index, const AABB&);   // 旧 cell から移動 (incremental)
void remove_object(uint32_t index);
uint32_t query_frustum(const Frustum&, const PartitionCell** out, uint32_t max) const;  // cell の AABB が frustum と交差するものを返す
```

- `CellKey` = 64bit (軸 21bit ずつ、負 index 対応)。cell は object AABB の **中心**で決定
- `cells_` (`unordered_map<CellKey, PartitionCell>`) + `object_cell_map_` (object→cell 逆引き)

### 距離クエリ

```cpp
uint32_t query_radius(const float3& center, float radius, const PartitionCell** out, uint32_t max) const;
uint32_t query_frustum_radius(const Frustum&, const float3& center, float radius,
                              const PartitionCell** out, uint32_t max) const;
float point_aabb_distance_sq(const float3& p, const AABB& b);   // 自由関数、内側は 0
```

- 点から cell AABB への最短距離の二乗が `radius * radius` 以下の cell を返す (境界は含む)
- `query_frustum_radius` はさらに `Frustum::test_aabb` で交差する cell に絞る
- `radius < 0`・非有限の `radius` / `center`・`out == nullptr` は 0 件

## WorldPartitionStream (world_partition_stream.h)

32m などのセルに分割した GLB パッケージを、注視点の周囲だけ読み込むための計画器。
`pictor` に属する (ModelImporter を使うため)。外部依存は追加しない (`visus_json` と
`FileSystemResourceLoader` で読む)。GPU 資源・スレッドを持たず、ロードの実行と
完了の報告はホストが行う。ゲーム固有の型は持たない。

パッケージ構成:

```
<pack_root>/<manifest>.json   pack_root = マニフェストの親ディレクトリ
<pack_root>/cells/<cell>.glb
<pack_root>/shared/...        セル内の画像 URI "../shared/<rel>" の解決先
```

マニフェスト (snake_case、`WorldPartitionManifest` と同じ構造):

```json
{"version":1,"cell_size":32,"origin":[0,0,0],"bounds":{"min":[..],"max":[..]},
 "cells":[{"id":"c_0_0_0","coord":[0,0,0],"file":"c_0_0_0.glb",
           "bounds":{"min":[..],"max":[..]},"triangle_count":1200,"always_resident":false}]}
```

- 必須: `version == 1`、有限正の `cell_size`、非空の `cells` (上限 `kMaxCells = 65536`)、各セルの
  `id` (1〜256 byte)、`file`、`bounds`
- `file` は `ModelImporter::is_safe_cell_filename` を満たす単一の `.glb` 名 (区切り文字・`:`・
  先頭 `.`・制御文字を拒否)
- AABB は有限値かつ `min <= max`。`bounds` 省略時は全セルの和集合
- `coord` は int32、`triangle_count` は uint32、`always_resident` は bool
- 読込失敗時は直前の状態を保持し、`error` に理由を返す。成功時は全セルが未ロードに戻り、
  セル AABB を内部 `WorldPartition` に object index = cell index で登録する

```cpp
struct WorldPartitionStreamConfig { float load_radius=160; float unload_radius=200;
                                    uint32_t max_loaded_cells=128; uint32_t max_loads_per_update=4; };  // 0 = 無制限
bool load_manifest(const std::filesystem::path&, std::string* error = nullptr);
void configure(const WorldPartitionStreamConfig&);   // unload < load は load へ、負・非有限の load は 0
WorldPartitionUpdate update(const float3& focus, const Frustum* frustum = nullptr) const;
ModelImportResult load_cell(uint32_t cell_index) const;   // ModelImporter::import_cell(pack_root, file)
void mark_cell_loaded(uint32_t) / mark_cell_unloaded(uint32_t); bool is_cell_loaded(uint32_t) const;
```

`update()` は状態を変えない。距離はすべて注視点からセル AABB までの最短距離。

- `cells_to_unload`: ロード済みで `!always_resident` かつ距離が `unload_radius` を超えるセル
- `visible_cells`: 残るロード済みセル (`unload_radius` 内または `always_resident`)。`frustum`
  指定時は視錐台と交差するものだけ
- `cells_to_load`: 未ロードの `always_resident` セルと `load_radius` 内の未ロードセル。
  `always_resident` を先頭に、距離の近い順 (同距離は index 順)。件数は
  `max_loads_per_update` と、今回のアンロード後の空き (`max_loaded_cells`) で切る
- `load_radius < unload_radius` の差がヒステリシスになり、境界付近での読込・破棄の往復を防ぐ
- 非有限の注視点では空の計画を返す

## ModelImporter::import_cell (data/model_importer.h)

`import_cell(pack_root, filename)` は `pack_root/cells/<filename>` の GLB を読む。セル内の外部画像は
`../shared/<rel>` なら `pack_root/shared/<rel>`、それ以外は `pack_root/cells/<rel>` として
境界付きで `encoded_bytes` まで読み込む (`..` を含むパスは拒否、byte 予算はセル全体で共有)。
埋め込み `bufferView` / `data:` URI は `import_file` と同じ。`import_file` は従来どおり外部画像を
参照文字列だけで返す。

## フレーム位置

`pictor_renderer.cpp` のメインループ:

```
DataUpdate (transform/bound 更新)
  → CullingSystem::cull(camera.frustum, frame_alloc)   ← 本サブシステム
      Level0: WorldPartition  frustum × cell AABB (cell 単位スキップ)
      Level1: FlatBVH or linear  frustum × 個別 AABB (iterative 走査)
      Level3: gpu_driven_pool は GPU へ委譲
  → BatchBuilder が visibility_flags を読んで draw batch 構築
  → RenderPassScheduler → GPUDrivenPipeline (Hi-Z compute cull)
profiler に visible/culled を record
```

## GPU カリング

`gpu_driven_pool` は compute で 2 段カリング:

- `shaders/compute_cull.comp` (local_size 256): `gpu_bounds`(SSBO) + frustumPlanes + viewProj + `hiZTexture` → `gpu_visibility`。frustum test → Hi-Z occlusion test
- `shaders/hiz_build.comp` (16×16): max-depth の mip ピラミッド生成
- `GPUDrivenConfig { two_phase_culling, compute_update }`

## 依存

`pictor/core/types.h` (AABB/Frustum/float3)、`scene/scene_registry.h`、`memory/{frame,pool}_allocator.h`、標準ライブラリのみ。CPU 側は外部数学ライブラリ非依存。
