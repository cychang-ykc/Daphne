// A stand-in for a host's stage library (dsp/external.h, the prodsp C ABI 1) for the tests: a broadband gain (the
// sum of the bands' gains), a delay of 64 frames, 64 more with any linear-phase band (taken at a reset or before the
// first sample, as the real one settles a fresh stream), unity while bypassed. "bad" as the IR path is refused.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <type_traits>
#include <vector>

#include "daphne/dsp/prodsp.h"   // the ABI's types, as a real stage library includes it

#if defined(_WIN32)
#define STAGE_API extern "C" __declspec(dllexport)
#else
#define STAGE_API extern "C" __attribute__((visibility("default")))
#endif

namespace {
struct Stage {
    std::mutex m;
    double want_gain = 1, gain = 1; int want_delay = 64, delay = 64; bool pending = false;
    bool bypass = false; double input_gain = 1; long long clock = 0;
    std::vector<double> ring; size_t at = 0;
};
double g_input_gain = 1;
}  // namespace

STAGE_API int prodsp_abi(void) { return PRODSP_ABI_VERSION; }
STAGE_API void* prodsp_create(double, int) { auto* s = new Stage; s->ring.assign(2 * 256, 0.0); return s; }
STAGE_API void prodsp_destroy(void* p) { delete static_cast<Stage*>(p); }
STAGE_API int prodsp_configure(void* p, const prodsp_config* c, char* err, int len) {
    auto* s = static_cast<Stage*>(p);
    if (c->ir_path && std::strcmp(c->ir_path, "bad") == 0) { std::snprintf(err, size_t(len), "%s", "IR file not found"); return -1; }
    double db = 0;
    for (int i = 0; i < c->n_bands; ++i) db += c->bands[i].gain_db;
    std::lock_guard<std::mutex> l(s->m);
    s->want_gain = std::pow(10.0, db / 20.0); s->want_delay = 64 + (c->n_linear > 0 ? 64 : 0); s->pending = true;
    return 0;
}
STAGE_API void prodsp_bypass(void* p, int on) { static_cast<Stage*>(p)->bypass = on != 0; }
STAGE_API void prodsp_input_gain(void* p, double g) { static_cast<Stage*>(p)->input_gain = g; g_input_gain = g; }
STAGE_API double prodsp_test_input_gain() { return g_input_gain; }
static void adopt(Stage* s, bool delay) {
    std::lock_guard<std::mutex> l(s->m);
    if (!s->pending) return;
    s->gain = s->want_gain;
    if (delay) s->delay = s->want_delay;
    s->pending = false;
}
STAGE_API void prodsp_reset(void* p) {
    auto* s = static_cast<Stage*>(p);
    adopt(s, true);
    std::fill(s->ring.begin(), s->ring.end(), 0.0); s->at = 0; s->clock = 0;
}
STAGE_API void prodsp_process(void* p, double* buf, int frames) {
    auto* s = static_cast<Stage*>(p);
    adopt(s, s->clock == 0);
    const size_t n = s->ring.size() / 2;
    for (int i = 0; i < frames; ++i) {
        const double g = s->bypass ? 1.0 : s->gain;
        const size_t w = s->at, r = (s->at + n - size_t(s->delay)) % n;
        s->ring[2 * w] = buf[2 * i] * g; s->ring[2 * w + 1] = buf[2 * i + 1] * g;
        buf[2 * i] = s->ring[2 * r]; buf[2 * i + 1] = s->ring[2 * r + 1];
        s->at = (s->at + 1) % n;
    }
    s->clock += frames;
}
STAGE_API int prodsp_latency(const void* p) { return static_cast<const Stage*>(p)->delay; }
STAGE_API double prodsp_max_gain_db(const void*) { return 0; }

// every function has the type the host calls it through (prodsp.h)
static_assert(std::is_same_v<decltype(&prodsp_abi), prodsp_abi_fn>);
static_assert(std::is_same_v<decltype(&prodsp_create), prodsp_create_fn>);
static_assert(std::is_same_v<decltype(&prodsp_destroy), prodsp_destroy_fn>);
static_assert(std::is_same_v<decltype(&prodsp_configure), prodsp_configure_fn>);
static_assert(std::is_same_v<decltype(&prodsp_bypass), prodsp_bypass_fn>);
static_assert(std::is_same_v<decltype(&prodsp_input_gain), prodsp_input_gain_fn>);
static_assert(std::is_same_v<decltype(&prodsp_process), prodsp_process_fn>);
static_assert(std::is_same_v<decltype(&prodsp_reset), prodsp_reset_fn>);
static_assert(std::is_same_v<decltype(&prodsp_latency), prodsp_latency_fn>);
static_assert(std::is_same_v<decltype(&prodsp_max_gain_db), prodsp_max_gain_db_fn>);
