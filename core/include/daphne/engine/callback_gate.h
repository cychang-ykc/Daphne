#pragma once
// A gate for callbacks that carry no context (ASIO): a driver thread reaches the object that owns the stream only
// through it, and the owner leaves only once no callback is inside.
//
// The callback counts itself in, then reads the owner; release() clears the owner, then waits for the count to reach 0.
// Both sides are sequentially consistent, so "the callback read the old owner" and "release() saw nobody inside"
// cannot both hold (the same handshake as the live bus and the kept Core Audio device, N26).
#include <atomic>
#include <thread>

namespace daphne {

class CallbackGate {
public:
    // the stream is this object's from now on; false when another object holds it
    bool claim(void* owner) {
        void* none = nullptr;
        return owner_.compare_exchange_strong(none, owner);
    }
    // the object lets go (nothing when it is not the owner); returns once no callback is inside
    void release(void* owner) {
        void* mine = owner;
        owner_.compare_exchange_strong(mine, nullptr);
        drain();
    }
    // waits until no callback is inside (one that comes in later sees what was stored before)
    void drain() const {
        while (inside_.load() != 0) std::this_thread::yield();
    }
    void* owner() const { return owner_.load(); }

    // the callback: f(owner) when there is one, else `none`
    template <class R, class F>
    R call(R none, F&& f) {
        Inside in(inside_);
        void* o = owner_.load();
        return o ? f(o) : none;
    }
    template <class F>
    void call(F&& f) {
        Inside in(inside_);
        if (void* o = owner_.load()) f(o);
    }

private:
    struct Inside {
        std::atomic<int>& n;
        explicit Inside(std::atomic<int>& c) : n(c) { n.fetch_add(1); }
        ~Inside() { n.fetch_sub(1); }
        Inside(const Inside&) = delete;
        Inside& operator=(const Inside&) = delete;
    };
    std::atomic<void*> owner_{nullptr};
    std::atomic<int> inside_{0};
};

}  // namespace daphne
