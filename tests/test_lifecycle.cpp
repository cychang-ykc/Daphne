// Cancellation and lifecycle paths without a test before (#100, N26 "沒有測試涵蓋的部分"): parallel_for's exceptions
// and cancel, a cancelled design with the cache on.
#include <catch_amalgamated.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "../dsp/src/parallel.h"
#include "daphne/dsp/progress.h"
#include "daphne/engine/filters.h"
#include "test_util.h"

namespace dsp = daphne::dsp;

namespace {
// design threads for one test, then back to automatic
struct Threads {
    explicit Threads(int n) { dsp::set_design_threads(n); }
    ~Threads() { dsp::set_design_threads(0); }
};
}  // namespace

TEST_CASE("parallel_for: an exception on a worker comes out on the caller once every part has ended", "[lifecycle]") {
    Threads t(4);
    if (dsp::design_threads() < 2) SKIP("one core: parallel_for runs on the caller only");
    const int parts = dsp::design_threads();
    std::atomic<int> ended{0};
    std::atomic<bool> thrown_on_caller{false};
    const auto caller = std::this_thread::get_id();
    bool caught = false;
    try {
        dsp::parallel_for(
            int64_t{parts} * 1000,
            [&](int64_t b, int64_t) {
                if (b != 0 && std::this_thread::get_id() != caller) {
                    if (b == int64_t{parts - 1} * 1000) throw std::runtime_error("worker failed");   // the last part
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));   // the others take longer
                }
                ended++;
            },
            1000);
    } catch (const std::runtime_error& e) {
        caught = true;
        thrown_on_caller = std::string(e.what()) == "worker failed";
        CHECK(ended.load() == parts - 1);   // every other part had ended (joined) before it came out
    }
    CHECK(caught);
    CHECK(thrown_on_caller);
}

TEST_CASE("parallel_for: a cancel reaches every worker, which stops at its next check", "[lifecycle]") {
    Threads t(4);
    if (dsp::design_threads() < 2) SKIP("one core: parallel_for runs on the caller only");
    const int parts = dsp::design_threads();
    std::atomic<bool> cancel{false};
    std::atomic<int> started{0}, stopped{0};
    dsp::CancelScope scope(&cancel);
    const auto t0 = std::chrono::steady_clock::now();
    bool cancelled = false;
    try {
        dsp::parallel_for(
            int64_t{parts} * 1000,
            [&](int64_t, int64_t) {
                started++;
                if (started.load() == parts) cancel = true;   // all running: the cancel comes
                for (;;) {   // a long design block: checks the flag as progress() does
                    try {
                        dsp::check_cancel();
                    } catch (...) {
                        stopped++;
                        throw;
                    }
                    if (std::chrono::steady_clock::now() - t0 > std::chrono::seconds(10)) return;
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
            },
            1000);
    } catch (const dsp::DesignCancelled&) {
        cancelled = true;
    }
    CHECK(cancelled);
    CHECK(stopped.load() == parts);   // the workers too, not only the caller's part
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5));
}

TEST_CASE("Filter cache: a cancelled design leaves no file in the cache", "[lifecycle][cache]") {
    const auto dir = test::temp_path("daphne_cache_cancel_test");
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    test::EnvRestore keep("DAPHNE_FILTER_CACHE");
    test::set_env("DAPHNE_FILTER_CACHE", &dir);
    daphne::FilterSettings f;
    f.taps = 1 << 18;   // long enough to be cancelled halfway
    f.phase = daphne::FilterPhase::Minimum;
    std::atomic<bool> cancel{false};
    std::thread canceller([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        cancel = true;
    });
    bool cancelled = false;
    try {
        dsp::CancelScope scope(&cancel);
        std::vector<double> lo;
        daphne::design_filter(f, 44100, 176400, &lo);
    } catch (const dsp::DesignCancelled&) {
        cancelled = true;
    }
    canceller.join();
    if (!cancelled) WARN("the design ended before the cancel (a fast machine): nothing was cancelled");
    if (cancelled) {
        CHECK_FALSE(daphne::filter_cached(f, 44100, 176400));
        size_t files = 0;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            UNSCOPED_INFO("left: " << e.path().filename().string());
            ++files;
        }
        CHECK(files == 0);   // no filter, no low part, no temporary file
    }
    std::filesystem::remove_all(dir, ec);
}
