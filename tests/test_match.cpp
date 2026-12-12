#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "daphne/dsp/match.h"
#include "daphne/engine/settings.h"

using namespace daphne::dsp;

namespace {

constexpr double kPi = 3.14159265358979323846;   // M_PI is not standard (MSVC needs _USE_MATH_DEFINES)
// a block of music-like stereo (a low tone and a high one), at a running phase
void music(std::vector<double>& v, int frames, long& t) {
    v.resize(2 * static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i, ++t) {
        const double x = 0.2 * std::sin(2 * kPi * 80 * t / 48000.0) + 0.05 * std::sin(2 * kPi * 3000 * t / 48000.0);
        v[2 * i] = x;
        v[2 * i + 1] = 0.8 * x;
    }
}
double rms(const std::vector<double>& v) {
    double e = 0;
    for (double x : v) e += x * x;
    return std::sqrt(e / v.size());
}
}  // namespace

TEST_CASE("match: held, the original plays at the processed loudness") {
    auto s = std::make_shared<MatchState>();
    MatchIn in(s);
    MatchOut out(s);
    in.prepare({48000, 2, 512});
    out.prepare({48000, 2, 512});
    std::vector<double> b;
    long t = 0;
    // 5 s of "processing" that doubles the level (+6 dB)
    s->set_mode(true, false);
    for (int k = 0; k < 480; ++k) {
        music(b, 500, t);
        in.process(b.data(), 500, b.data());
        for (double& x : b) x *= 2;
        out.process(b.data(), 500, b.data());
    }
    CHECK(out.is_identity());
    // held: the processing off, the original in
    s->set_mode(false, true);
    for (int k = 0; k < 20; ++k) {
        music(b, 500, t);
        in.process(b.data(), 500, b.data());
        out.process(b.data(), 500, b.data());
    }
    music(b, 4800, t);
    const double dry = rms(b);
    in.process(b.data(), 4800, b.data());
    out.process(b.data(), 4800, b.data());
    CHECK(rms(b) / dry == Catch::Approx(2.0).epsilon(0.02));
    CHECK_FALSE(out.is_identity());
    // released: back to unity, smoothly: the gain only falls (a ~25 ms ramp) and is at unity ~200 ms later
    s->set_mode(true, false);
    music(b, 9600, t);
    std::vector<double> ref = b;
    out.process(b.data(), 9600, b.data());
    double last = 2.01;
    bool smooth = true;
    for (size_t i = 0; i < b.size(); i += 2)
        if (std::abs(ref[i]) > 0.05) {
            const double g = b[i] / ref[i];
            smooth = smooth && g <= last + 1e-9;
            last = g;
        }
    CHECK(smooth);
    CHECK(b.back() == Catch::Approx(ref.back()).margin(1e-4));
}

TEST_CASE("match: nothing measured yet, comparing changes nothing") {
    auto s = std::make_shared<MatchState>();
    MatchOut out(s);
    out.prepare({48000, 2, 256});
    s->set_mode(false, true);
    std::vector<double> b;
    long t = 0;
    music(b, 256, t);
    std::vector<double> ref = b;
    out.process(b.data(), 256, b.data());
    CHECK(b == ref);
}

TEST_CASE("match: settings round trip") {
    auto r = daphne::settings_from_string(R"({"match":{"measure":true,"compare":true}})");
    REQUIRE(r.ok());
    CHECK(r.settings.match.measure);
    CHECK(r.settings.match.compare);
    auto back = daphne::settings_from_json(daphne::settings_to_json(r.settings));
    CHECK(back.settings.match.compare);
}

namespace {
// a stereo sine of peak 0.99 (1 kHz), at a running phase
void loud_sine(std::vector<double>& v, int frames, long& t) {
    v.resize(2 * static_cast<size_t>(frames));
    for (int i = 0; i < frames; ++i, ++t) v[2 * i] = v[2 * i + 1] = 0.99 * std::sin(2 * kPi * 1000 * t / 48000.0);
}
double peak(const std::vector<double>& v) {
    double m = 0;
    for (double x : v) m = std::max(m, std::abs(x));
    return m;
}
constexpr double kMinus1dB = 0.8912509381337456;
}  // namespace

TEST_CASE("match: the processing 12 dB louder, the raised original is limited at -1 dBFS") {
    auto s = std::make_shared<MatchState>();
    MatchOut out(s);
    out.prepare({48000, 2, 480});
    s->ein = 1e-3;
    s->eout = 1e-3 * std::pow(10.0, 24.0 / 20.0);   // the energy ratio of +12 dB in level
    s->set_mode(false, true);
    std::vector<double> b;
    long t = 0;
    double worst = 0;
    for (int k = 0; k < 200; ++k) {   // 2 s: the ramp to x3.98 and beyond
        loud_sine(b, 480, t);
        out.process(b.data(), 480, b.data());
        worst = std::max(worst, peak(b));
    }
    CHECK(worst <= kMinus1dB + 1e-9);
    CHECK(worst > kMinus1dB - 1e-3);   // limited, not silenced
}

TEST_CASE("match: the processing quieter, the original is the input times the ratio (the limiter stays out)") {
    auto s = std::make_shared<MatchState>();
    MatchOut out(s);
    out.prepare({48000, 2, 480});
    s->ein = 1e-3;
    s->eout = 1e-3 * std::pow(10.0, -1.0 / 20.0);   // -0.5 dB: the output's peaks (0.93) stay above -1 dBFS
    s->set_mode(false, true);
    const double to = std::sqrt(s->eout / s->ein);
    const double ramp = 1.0 - std::exp(-1.0 / (0.025 * 48000));
    double g = 1.0;   // the ratio's ramp as MatchOut computes it
    std::vector<double> b, ref;
    long t = 0;
    bool same = true;
    for (int k = 0; k < 200; ++k) {
        loud_sine(b, 480, t);
        ref = b;
        out.process(b.data(), 480, b.data());
        for (int f = 0; f < 480; ++f) {
            if (g != to) {
                g += (to - g) * ramp;
                if (std::abs(g - to) < 1e-7) g = to;
            }
            same = same && b[2 * f] == ref[2 * f] * g && b[2 * f + 1] == ref[2 * f + 1] * g;
        }
    }
    CHECK(g == to);
    CHECK(same);
    CHECK(peak(b) > kMinus1dB);
}

TEST_CASE("match: not comparing, the samples pass unchanged") {
    auto s = std::make_shared<MatchState>();
    MatchOut out(s);
    out.prepare({48000, 2, 480});
    s->ein = 1e-3;
    s->eout = 1e-3 * std::pow(10.0, 24.0 / 20.0);
    s->set_mode(true, false);
    std::vector<double> b, ref;
    long t = 0;
    bool same = true;
    for (int k = 0; k < 100; ++k) {
        loud_sine(b, 480, t);
        ref = b;
        out.process(b.data(), 480, b.data());
        same = same && b == ref;
    }
    CHECK(same);
    CHECK(out.is_identity());
}
