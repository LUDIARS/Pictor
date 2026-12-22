/// WorldClock (spec/feature/world-clock.md) — 倍率・停止・累積・不正な倍率の無視と、
/// PictorRenderer での PC-WC-1 / PC-WC-3。 実時間には依存せず、 delta を手で渡す。

#include "pictor/core/pictor_renderer.h"
#include "pictor/core/world_clock.h"
#include "pictor/tap/frame_tap.h"
#include "test_common.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace pictor;
using namespace pictor_test;

namespace {

bool same_bits(float a, float b) { return std::memcmp(&a, &b, sizeof(float)) == 0; }

bool near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }

void test_defaults() {
    WorldClock c;
    PT_ASSERT(c.time_scale() == 1.0f, "default scale is 1");
    PT_ASSERT(!c.paused(), "default is running");
    PT_ASSERT(c.world_time() == 0.0 && c.real_time() == 0.0, "starts at zero");

    // 既定の時計では world_delta は real_delta とビット一致 (PC-WC-3 の前提)。
    const float deltas[] = {1.0f / 60.0f, 0.0f, 0.1f, 1.0f / 144.0f, 0.0333333f};
    for (float d : deltas) {
        const FrameTime t = c.advance(d);
        PT_ASSERT(same_bits(t.real_delta, d), "real_delta passes through");
        PT_ASSERT(same_bits(t.world_delta, d), "default world_delta equals real_delta");
        PT_ASSERT(t.time_scale == 1.0f && !t.paused, "frame carries default scale / running");
    }
}

void test_scale() {
    WorldClock c;
    c.set_time_scale(2.0f);
    PT_ASSERT(c.time_scale() == 2.0f, "scale set");
    FrameTime t = c.advance(0.25f);
    PT_ASSERT(t.world_delta == 0.5f && t.real_delta == 0.25f, "world = real x scale");
    PT_ASSERT(t.time_scale == 2.0f, "frame carries scale");

    c.set_time_scale(0.5f);
    t = c.advance(0.25f);
    PT_ASSERT(t.world_delta == 0.125f, "slow motion");

    c.set_time_scale(100.0f);
    PT_ASSERT(c.time_scale() == WorldClock::kMaxTimeScale, "scale clamped to max 8");
    c.set_time_scale(8.0f);
    PT_ASSERT(c.time_scale() == 8.0f, "max itself accepted");
    c.set_time_scale(1e-6f);
    PT_ASSERT(c.time_scale() == 1e-6f, "tiny positive scale accepted");
}

void test_invalid_scale_ignored() {
    WorldClock c;
    c.set_time_scale(3.0f);
    const float bad[] = {0.0f, -0.0f, -1.0f,
                         std::numeric_limits<float>::quiet_NaN(),
                         std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity()};
    for (float s : bad) {
        c.set_time_scale(s);
        PT_ASSERT(c.time_scale() == 3.0f, "non-finite / <= 0 scale ignored, previous kept");
    }
    PT_ASSERT(!c.paused(), "0 scale does not pause");
}

void test_pause() {
    WorldClock c;
    c.set_time_scale(2.0f);
    c.set_paused(true);
    PT_ASSERT(c.paused(), "paused");
    FrameTime t = c.advance(0.5f);
    PT_ASSERT(t.world_delta == 0.0f, "no world time while paused");
    PT_ASSERT(t.real_delta == 0.5f, "real time still flows while paused");
    PT_ASSERT(t.paused && t.time_scale == 2.0f, "frame carries paused + scale");
    PT_ASSERT(c.world_time() == 0.0, "world total frozen");
    PT_ASSERT(c.real_time() == 0.5, "real total advances");

    c.set_paused(false);
    t = c.advance(0.5f);
    PT_ASSERT(t.world_delta == 1.0f && !t.paused, "resumes with scale");
}

void test_accumulation() {
    WorldClock c;
    for (int i = 0; i < 4; ++i) c.advance(0.25f);   // world 1.0
    c.set_time_scale(2.0f);
    for (int i = 0; i < 2; ++i) c.advance(0.25f);   // world +1.0
    c.set_paused(true);
    c.advance(1.0f);                                 // world +0
    PT_ASSERT(near(c.real_time(), 2.5), "real total is the sum of real deltas");
    PT_ASSERT(near(c.world_time(), 2.0), "world total is the sum of world deltas");
}

// ---- PictorRenderer ----

RendererConfig headless_config() {
    RendererConfig cfg;
    cfg.initial_profile  = "Standard";
    cfg.profiler_enabled = true;
    cfg.overlay_mode     = OverlayMode::OFF;
    cfg.screen_width     = 320;
    cfg.screen_height    = 240;
    cfg.frame_tap        = "off";  // 環境変数に左右されない
    return cfg;
}

std::unique_ptr<IFrameTapSink> collecting_sink(std::vector<std::string>& lines) {
    return std::make_unique<CallbackFrameTapSink>(
        [&lines](std::string_view line) { lines.emplace_back(line); });
}

/// 1 行の `"t":<number>` を読む。 無ければ NaN。
double tap_time(const std::string& line) {
    const std::string key = "\"t\":";
    const size_t at = line.find(key);
    if (at == std::string::npos) return std::numeric_limits<double>::quiet_NaN();
    return std::strtod(line.c_str() + at + key.size(), nullptr);
}

void run_frame(PictorRenderer& r, float dt) {
    Camera camera;
    r.begin_frame(dt);
    r.render(camera);
    r.end_frame();
}

void test_renderer_default_clock_unchanged() {
    // PC-WC-3: 既定の時計なら begin_frame(float) は従来どおり delta をそのまま使う。
    PictorRenderer r;
    r.initialize(headless_config());
    std::vector<std::string> lines;
    r.frame_tap().set_sink(collecting_sink(lines));

    const float deltas[] = {1.0f / 60.0f, 1.0f / 30.0f, 0.0f};
    double expected_t = 0.0;
    for (float d : deltas) {
        run_frame(r, d);
        PT_ASSERT(same_bits(r.frame_time().real_delta, d), "real_delta is the passed delta");
        PT_ASSERT(same_bits(r.frame_time().world_delta, d), "world_delta is the passed delta");
        expected_t += d;
    }
    PT_ASSERT(!lines.empty(), "tap emitted frames");
    if (!lines.empty()) {
        // フレームタップの t は従来どおり delta の累積 (タップは 6 桁程度に丸めて書く)。
        PT_ASSERT(near(tap_time(lines.back()), expected_t, 1e-4), "tap t = sum of deltas");
    }
    r.shutdown();
}

void test_renderer_pause_freezes_world_state() {
    // PC-WC-1: 停止中は world_delta で進む状態 (タップの t) が進まない。
    PictorRenderer r;
    r.initialize(headless_config());
    std::vector<std::string> lines;
    r.frame_tap().set_sink(collecting_sink(lines));

    run_frame(r, 0.5f);
    const size_t before = lines.size();
    const double t_before = before ? tap_time(lines.back()) : 0.0;

    r.world_clock().set_paused(true);
    run_frame(r, 0.5f);
    run_frame(r, 0.5f);
    PT_ASSERT(r.frame_time().paused && r.frame_time().world_delta == 0.0f, "renderer frame paused");
    PT_ASSERT(r.frame_time().real_delta == 0.5f, "real delta still reported while paused");
    PT_ASSERT(lines.size() > before, "frames still emitted while paused");
    if (lines.size() > before) {
        PT_ASSERT(near(tap_time(lines.back()), t_before, 1e-6), "tap t frozen while paused");
    }

    r.world_clock().set_paused(false);
    r.world_clock().set_time_scale(2.0f);
    run_frame(r, 0.25f);
    PT_ASSERT(r.frame_time().world_delta == 0.5f, "scaled world delta after resume");
    if (!lines.empty()) {
        PT_ASSERT(near(tap_time(lines.back()), t_before + 0.5, 1e-4), "tap t advances by world delta");
    }
    PT_ASSERT(near(r.world_clock().world_time(), 1.0), "renderer clock world total");
    PT_ASSERT(near(r.world_clock().real_time(), 1.75), "renderer clock real total");
    r.shutdown();
}

void test_renderer_host_frame_time() {
    // begin_frame(const FrameTime&) は内部の時計を掛けない。
    PictorRenderer r;
    r.initialize(headless_config());
    r.world_clock().set_paused(true);   // 掛かっていれば world_delta は 0 になる

    FrameTime host;
    host.real_delta  = 0.02f;
    host.world_delta = 0.07f;
    host.time_scale  = 3.5f;
    r.begin_frame(host);
    Camera camera;
    r.render(camera);
    r.end_frame();

    PT_ASSERT(r.frame_time().world_delta == 0.07f, "host world_delta used as-is");
    PT_ASSERT(r.frame_time().real_delta == 0.02f, "host real_delta used as-is");
    PT_ASSERT(r.world_clock().world_time() == 0.0 && r.world_clock().real_time() == 0.0,
              "internal clock untouched by host frame time");
    r.shutdown();
}

} // namespace

int main() {
    test_defaults();
    test_scale();
    test_invalid_scale_ignored();
    test_pause();
    test_accumulation();
    test_renderer_default_clock_unchanged();
    test_renderer_pause_freezes_world_state();
    test_renderer_host_frame_time();
    return report("unit_world_clock_test");
}
