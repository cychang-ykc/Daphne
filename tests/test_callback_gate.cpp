// CallbackGate (callback_gate.h): what the ASIO callbacks reach the stream through (#88). Run under ASan / TSan: a
// callback that touched an object after release() would be a use after free / a race there.
#include <catch_amalgamated.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <vector>

#include "daphne/engine/callback_gate.h"

using daphne::CallbackGate;

namespace {

struct Stream {
    std::vector<int> buf = std::vector<int>(64, 0);   // what the callback writes (freed with the stream)
    std::atomic<int> calls{0};
};

}  // namespace

TEST_CASE("CallbackGate: one owner at a time", "[gate]") {
    CallbackGate g;
    int a = 0, b = 0;
    CHECK(g.claim(&a));
    CHECK_FALSE(g.claim(&b));
    g.release(&b);   // not the owner: nothing changes
    CHECK(g.owner() == &a);
    CHECK(g.call(-1, [](void* o) { return *static_cast<int*>(o); }) == 0);
    g.release(&a);
    CHECK(g.owner() == nullptr);
    CHECK(g.call(-1, [](void*) { return 1; }) == -1);   // no owner: the callback does nothing
    CHECK(g.claim(&b));
    g.release(&b);
}

TEST_CASE("CallbackGate: a callback never reaches an object after its release", "[gate]") {
    // a "driver" thread calls back all the time, late ones included; streams are opened and freed under it (one
    // driver thread: two would race each other on the stream's memory, which is not what this is about)
    CallbackGate g;
    std::atomic<bool> quit{false};
    std::atomic<long> reached{0};
    std::vector<std::thread> drivers;
    for (int t = 0; t < 1; ++t)
        drivers.emplace_back([&] {
            while (!quit) {
                g.call([&](void* o) {
                    auto* s = static_cast<Stream*>(o);
                    for (int& x : s->buf) ++x;   // the stream's memory, as on_buffer fills the driver's buffers
                    s->calls++;
                    reached++;
                });
            }
        });
    for (int i = 0; i < 2000; ++i) {
        auto s = std::make_unique<Stream>();
        REQUIRE(g.claim(s.get()));
        while (s->calls.load() == 0 && !quit) std::this_thread::yield();   // the callbacks run on it
        g.release(s.get());
        const int seen = s->calls.load();
        std::this_thread::yield();
        CHECK(s->calls.load() == seen);   // none after release() returned
        s.reset();                        // freed while the driver keeps calling
    }
    quit = true;
    for (auto& t : drivers) t.join();
    CHECK(reached > 0);
}

TEST_CASE("CallbackGate: drain waits for a callback that is inside", "[gate]") {
    // stop() clears what the callback reads, then drains: a callback that read it before is waited for
    CallbackGate g;
    int owner = 0;
    REQUIRE(g.claim(&owner));
    std::atomic<bool> inside{false}, go{false}, left{false}, left_at_drain{false};
    std::thread driver([&] {
        g.call([&](void*) {
            inside = true;
            while (!go) std::this_thread::yield();
            left = true;
        });
    });
    while (!inside) std::this_thread::yield();
    std::thread stopper([&] {
        g.drain();
        left_at_drain = left.load();
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK_FALSE(left.load());
    go = true;
    stopper.join();
    driver.join();
    CHECK(left_at_drain.load());
    g.release(&owner);
}
