#pragma once

namespace pictor {

// ============================================================
// WorldClock — ワールド時間 (倍率・停止) を実時間から作る小さな時計
// ============================================================
// `spec/feature/world-clock.md`。 Pictor は最下層なので Ergo の時間型を使わず、
// 同じ考え方の時計を自前で持つ。
//
// - 実時間 (real) = ホストの時計の経過。 計測・UI はこちらで動く。
// - ワールド時間 (world) = real × time_scale。 停止中は 0。 アニメーション・
//   データ更新・フレームタップの `t` はこちらで進む。
// - 既定 (倍率 1・停止なし) では world_delta == real_delta (ビット一致)。

/// 1 フレーム分の時間。 `PictorRenderer::begin_frame(const FrameTime&)` で
/// ホストが直接渡すこともできる (その場合内部の時計は掛けない)。
struct FrameTime {
    float real_delta  = 0.0f;  ///< 実時間の経過 (秒)。 計測用
    float world_delta = 0.0f;  ///< ワールド時間の経過 (秒)。 停止中は 0
    float time_scale  = 1.0f;  ///< このフレームに掛けた倍率
    bool  paused      = false; ///< このフレームが停止中だったか
};

class WorldClock {
public:
    static constexpr float kDefaultTimeScale = 1.0f;
    static constexpr float kMaxTimeScale     = 8.0f;

    /// 倍率を (0, kMaxTimeScale] に丸めて設定する。 非有限と 0 以下は無視して
    /// 前の値を保つ (止めるのは `set_paused`)。
    void set_time_scale(float scale);
    float time_scale() const { return time_scale_; }

    void set_paused(bool paused) { paused_ = paused; }
    bool paused() const { return paused_; }

    /// 実時間の経過 `real_delta` を受けて 1 フレーム進める。
    /// world_delta = paused ? 0 : real_delta × time_scale。
    /// `real_delta` は加工しない (既定の時計で従来の begin_frame(float) と
    /// 同じ値を下流へ渡すため。 PC-WC-3)。
    FrameTime advance(float real_delta);

    /// `advance` で積んだワールド時間 / 実時間の合計 (秒)。
    double world_time() const { return world_time_; }
    double real_time() const { return real_time_; }

private:
    float  time_scale_ = kDefaultTimeScale;
    bool   paused_     = false;
    double world_time_ = 0.0;
    double real_time_  = 0.0;
};

} // namespace pictor
