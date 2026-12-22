# ワールド時間 (WorldClock)

> 対象: `include/pictor/core/world_clock.h` / `src/core/world_clock.cpp`、
> `PictorRenderer` / `WebGLRenderer` の `begin_frame`。所属ドメイン: `engine-core`
> (描画コア・更新・ライフサイクル)。
> 上位設計: ライブレビュー設計 (Praeforma `spec/plan/2026-12-22-live-review.md` §4)。
> Actio タスク: `actio:8b57ce89-6139-4f91-82cd-46c5c0a88696`。

## 1. 目的

ゲームのシミュレーションと演出を進める **ワールド時間** を、ホストの時計の経過である
**実時間** から分けて持つ。ワールド時間には倍率を掛けられ、止めることもできる
(ライブレビューの赤入れ中にワールドを止める、スローで確認する、など)。
計測・UI は実時間で動き続ける。

Pictor は最下層なので Ergo の時間型を使わない。同じ考え方の小さな時計を Pictor 自身が持つ。

## 2. 用語

| 用語 | 意味 |
|---|---|
| 実時間 (`real_delta`) | ホストの時計の経過 (秒)。計測・UI はこちら |
| ワールド時間 (`world_delta`) | 実時間 × 倍率。停止中は 0 |
| 倍率 (`time_scale`) | (0, 8]。既定 1 |
| 停止 (`paused`) | ワールド時間を進めない状態。既定は停止なし |

## 3. API

```cpp
// include/pictor/core/world_clock.h
struct FrameTime { float real_delta; float world_delta; float time_scale; bool paused; };

class WorldClock {
public:
    void  set_time_scale(float);   // (0, 8] に丸める。非有限と 0 以下は無視 (止めるのは set_paused)
    float time_scale() const;
    void  set_paused(bool);
    bool  paused() const;
    FrameTime advance(float real_delta);   // world = paused ? 0 : real × scale
    double world_time() const;             // advance で積んだワールド時間の合計
    double real_time() const;              // advance で積んだ実時間の合計
};
```

- `advance` は `real_delta` を加工しない (負や非有限も素通し)。既定の時計で従来と同じ値を
  下流へ渡すため (PC-WC-3)。不正な delta を弾くのはホストの責務とする。
- 倍率の上限 8 を超える値は 8 に丸める。0 以下と非有限は無視して前の値を保つ。
  「倍率 0」で止める使い方はしない。止めるときは `set_paused(true)` を使う。

### 3.1 レンダラへの組み込み

`PictorRenderer` と `WebGLRenderer` は次を持つ。

| API | 意味 |
|---|---|
| `world_clock()` | `begin_frame(float)` が通す時計。倍率・停止はここに設定する |
| `begin_frame(float delta_time)` | `delta_time` を実時間として受け、`world_clock().advance()` で `FrameTime` を作る |
| `begin_frame(const FrameTime&)` | ホストが決めた時間をそのまま使う。内部の時計は掛けず、時計の累積も進めない |
| `frame_time()` | 直近の `begin_frame` で決まった `FrameTime` |

- ホストが自分でワールド時間を決めるとき (例: `ergo_world_time` の結果を持つホスト) は
  `begin_frame(const FrameTime&)` を使う。Ergo の中には `begin_frame` を呼ぶ箇所が無く、
  呼ぶのはホストである。
- `PictorRenderer` は lifecycle で抑制中 (ACTIVE 以外) のフレームでは従来どおり何もしない。
  時計も進めない。

## 4. 不変条件

- **PC-WC-1**: `world_delta` で進む状態は停止中に進まない。対象は `AnimationSystem::update`、
  `UpdateScheduler::update`、フレームタップの `t` (ホストが `set_game_time` を与えないときの既定値)。
  フレーム番号で進む時間的な蓄積は止めない。対象は `frame_number_`、TAA のジッター、
  SHaRC の `frame_index` など。停止中も収束が進むのが正しい。
- **PC-WC-2**: 計測は `real_delta` を使う。`WebGLRenderer` の `fps` / `frame_time_ms` は
  `real_delta` から計算し、停止中も 0 にならない。`PictorRenderer` の Profiler は
  CPU タイマーで自分で測るので、時間を受け取らない。
- **PC-WC-3**: 既定の時計 (倍率 1・停止なし) では、`begin_frame(float)` の結果は変更前と同じ。
  `real_delta × 1.0f` は `real_delta` とビット一致するので、下流へ渡る値は変わらない。

## 5. 対象外

- `c_api` の `pictor_render_frame`: 今は時間を捨てているので、今回は触らない。
- ブラウザの JS パッケージ (`browser/`): 時間を受け取らないので対象外。
- Rive / Lottie / vector アニメーション: ホストが自分で `advance(dt)` を呼ぶ。Pictor は手を入れない。
  ワールド時間に合わせて止めたい・倍率を掛けたいホストは、`dt` の代わりに
  `renderer.frame_time().world_delta` (または自前の `WorldClock::advance()` の `world_delta`)
  を渡すこと。

## 6. 受け入れ条件 (契約書式)

- `C-1 WorldClock::set_time_scale(float): (0, 8] に丸め、非有限と 0 以下は無視して前の値を保つ`
- `C-2 WorldClock::advance(float): world_delta は停止中 0、それ以外は real_delta × time_scale。既定の時計では real_delta とビット一致する`
- `C-3 WorldClock::advance(float): world_time / real_time は各 delta の累積になる`
- `C-4 PictorRenderer::begin_frame(float): 停止中はアニメーション・データ更新・フレームタップの t が進まず、フレーム番号は進む (PC-WC-1)`
- `C-5 WebGLRenderer::end_frame(): fps / frame_time_ms は real_delta から計算し、停止中も 0 にならない (PC-WC-2)`
- `C-6 PictorRenderer::begin_frame(float): 既定の時計で、下流へ渡る delta とタップの t は変更前と同じ (PC-WC-3)`
- `C-7 PictorRenderer::begin_frame(const FrameTime&): 渡された時間をそのまま使い、内部の時計を掛けない`

テスト: `tests/unit_world_clock_test.cpp` (C-1〜C-4, C-6, C-7)。C-5 は WebGL2 コンテキストが要るため
headless テストでは確認せず、コードの読み合わせで確認する。
