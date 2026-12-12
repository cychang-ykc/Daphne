#pragma once
// Portable helpers for the tests: temporary files, environment variables, WAV files by path.

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

#include <dr_libs/dr_wav.h>

#include "daphne/platform/platform.h"

namespace test {

// A live-ring producer publishing its write index (release), as the host's producer does. std::atomic_ref where
// the library has it (not Apple's libc++ yet).
inline void store_release(uint32_t* p, uint32_t v) {
#ifdef __cpp_lib_atomic_ref
    std::atomic_ref<uint32_t>(*p).store(v, std::memory_order_release);
#else
    __atomic_store_n(p, v, __ATOMIC_RELEASE);
#endif
}

inline std::filesystem::path temp_path(const std::string& name) { return std::filesystem::temp_directory_path() / name; }

// value nullptr removes the variable
inline void set_env(const char* name, const std::filesystem::path* value) {
#ifdef _WIN32
    _wputenv_s(std::filesystem::path(name).c_str(), value ? value->c_str() : L"");
#else
    if (value) setenv(name, value->c_str(), 1);
    else unsetenv(name);
#endif
}

// Puts a variable back as it was when the scope began (set or not). The tests share the process's environment: a test
// that set a variable and then removed it left the tests after it with something they did not ask for (test_player's
// DAPHNE_FILTER_CACHE=off became the user's filter cache once test_capi had run).
class EnvRestore {
public:
    explicit EnvRestore(const char* name) : name_(name), was_(daphne::platform::get_env(name)) {}
    ~EnvRestore() {
        if (was_) {
            const auto v = daphne::platform::path_from_utf8(*was_);
            set_env(name_, &v);
        } else {
            set_env(name_, nullptr);
        }
    }
    EnvRestore(const EnvRestore&) = delete;
    EnvRestore& operator=(const EnvRestore&) = delete;

private:
    const char* name_;
    std::optional<std::string> was_;
};

#ifdef _WIN32
// An absolute path with \\?\ in front, made here, not by platform::long_path: the long-path tests set their files up
// with it, so that only the code under test decides whether a long path opens.
inline std::filesystem::path win_prefixed(const std::filesystem::path& p) {
    return std::filesystem::path(L"\\\\?\\" + std::filesystem::absolute(p).lexically_normal().native());
}
#endif

inline bool wav_write_open(drwav* w, const std::filesystem::path& p, const drwav_data_format* fmt) {
#ifdef _WIN32
    return drwav_init_file_write_w(w, p.c_str(), fmt, nullptr);
#else
    return drwav_init_file_write(w, p.c_str(), fmt, nullptr);
#endif
}

}  // namespace test
