#include "daphne/dsp/external.h"

#include <algorithm>
#include <cstddef>
#include <map>

#include "daphne/dsp/prodsp.h"
#include "daphne/platform/platform.h"

namespace daphne::dsp {

namespace {

// ExternalBand is handed to the library as its prodsp_band, as it is
static_assert(sizeof(ExternalBand) == sizeof(prodsp_band), "ExternalBand is a prodsp_band");
static_assert(sizeof(prodsp_band) == 32, "prodsp_band is 32 bytes");
static_assert(offsetof(ExternalBand, type) == offsetof(prodsp_band, type), "ExternalBand::type");
static_assert(offsetof(ExternalBand, ch) == offsetof(prodsp_band, ch), "ExternalBand::ch");
static_assert(offsetof(ExternalBand, freq) == offsetof(prodsp_band, freq), "ExternalBand::freq");
static_assert(offsetof(ExternalBand, gain_db) == offsetof(prodsp_band, gain_db), "ExternalBand::gain_db");
static_assert(offsetof(ExternalBand, q) == offsetof(prodsp_band, q), "ExternalBand::q");
static_assert(PRODSP_ABI_VERSION == 1, "this side is written for the prodsp ABI 1");

// prodsp_config with this side's defaults (size: sizeof(prodsp_config), so a newer library reads only what this side has)
prodsp_config default_config() {
    prodsp_config c{};
    c.size = static_cast<int>(sizeof(prodsp_config));
    c.comp_lo = 200, c.comp_hi = 3000, c.comp_attack_ms = 10, c.comp_release_ms = 150;
    for (int i = 0; i < 3; ++i) c.comp_thr_db[i] = -24, c.comp_ratio[i] = 2, c.comp_makeup_db[i] = 0;
    c.auto_preamp = 1;
    c.space_angle = 30, c.space_room = 0.3, c.space_amount = 0.4, c.space_head = 1;
    return c;
}

const prodsp_band* as_bands(const std::vector<ExternalBand>& v) { return reinterpret_cast<const prodsp_band*>(v.data()); }

}  // namespace

struct External::Api {
    prodsp_abi_fn abi = nullptr;
    prodsp_create_fn create = nullptr;
    prodsp_destroy_fn destroy = nullptr;
    prodsp_configure_fn configure = nullptr;
    prodsp_bypass_fn bypass = nullptr;
    prodsp_input_gain_fn input_gain = nullptr;
    prodsp_process_fn process = nullptr;
    prodsp_reset_fn reset = nullptr;
    prodsp_latency_fn latency = nullptr;
    prodsp_max_gain_db_fn max_gain = nullptr;
};

namespace {

// one per path for the whole run (a stage made by it may outlive any one chain)
const External::Api* load(const std::string& path, std::string& error) {
    static std::mutex m;
    static std::map<std::string, std::pair<std::unique_ptr<External::Api>, std::string>> libs;
    std::lock_guard<std::mutex> l(m);
    auto it = libs.find(path);
    if (it == libs.end()) {
        auto api = std::make_unique<External::Api>();
        std::string err;
        void* h = platform::load_library(platform::path_from_utf8(path), &err);
        auto sym = [&](auto& f, const char* name) {
            f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(platform::library_symbol(h, name));
            return f != nullptr;
        };
        if (h) {
            const bool ok = sym(api->abi, "prodsp_abi") && sym(api->create, "prodsp_create") && sym(api->destroy, "prodsp_destroy") &&
                            sym(api->configure, "prodsp_configure") && sym(api->bypass, "prodsp_bypass") &&
                            sym(api->input_gain, "prodsp_input_gain") && sym(api->process, "prodsp_process") &&
                            sym(api->reset, "prodsp_reset") && sym(api->latency, "prodsp_latency") && sym(api->max_gain, "prodsp_max_gain_db");
            if (!ok) err = path + ": not a stage library (prodsp functions missing)";
            else if (api->abi() != 1) err = path + ": stage ABI " + std::to_string(api->abi()) + ", this build takes 1";
        }
        if (!err.empty()) api.reset();
        it = libs.emplace(path, std::make_pair(std::move(api), err)).first;
    }
    error = it->second.second;
    return it->second.first.get();
}

}  // namespace

External::External(std::string lib) : lib_(std::move(lib)) {
    std::string err;
    api_ = load(lib_, err);
    error_ = err;
}

External::~External() {
    {
        std::lock_guard<std::mutex> l(m_);
        quit_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
    if (stage_) api_->destroy(stage_);
}

void External::prepare(const Format& in) {
    fmt_ = in;
    if (stage_ || !api_ || in.channels != 2 || in.rate <= 0) return;
    stage_ = api_->create(in.rate, std::max(1, in.max_frames));
    if (!stage_) {
        std::lock_guard<std::mutex> l(m_);
        error_ = "the stage library could not make a stage at " + std::to_string(in.rate) + " Hz";
        return;
    }
    // the first settings before the first sample: a fresh stage starts with what they need in place (its full delay
    // at once), instead of growing it through a muted transition once playing
    std::unique_ptr<ExternalParams> first;
    {
        std::lock_guard<std::mutex> l(m_);
        first = std::move(pending_);
    }
    if (first) apply(*first);
    api_->reset(stage_);   // (takes the settings in now: latency_frames() is right before the first process())
    thread_ = std::thread([this] { worker(); });
}

void External::set_params(const ExternalParams& p) {
    idle_.store(p.bypass || (p.bands.empty() && p.linear.empty() && p.ir_path.empty() && !p.comp && !(p.space && !p.hrtf_path.empty())),
                std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> l(m_);
        pending_ = std::make_unique<ExternalParams>(p);
    }
    cv_.notify_all();
}

void External::worker() {
    for (;;) {
        std::unique_ptr<ExternalParams> p;
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return quit_ || pending_; });
            if (quit_) return;
            p = std::move(pending_);
        }
        apply(*p);
    }
}

void External::apply(const ExternalParams& prm) {
    const ExternalParams* p = &prm;
    {
        prodsp_config c = default_config();
        c.n_bands = static_cast<int>(p->bands.size()), c.bands = as_bands(p->bands);
        c.n_linear = static_cast<int>(p->linear.size()), c.linear = as_bands(p->linear);
        c.ir_path = p->ir_path.empty() ? nullptr : p->ir_path.c_str(), c.ir_gain_db = p->ir_gain_db;
        c.comp = p->comp ? 1 : 0, c.comp_lo = p->comp_lo, c.comp_hi = p->comp_hi;
        c.comp_attack_ms = p->comp_attack_ms, c.comp_release_ms = p->comp_release_ms;
        for (int i = 0; i < 3; ++i) c.comp_thr_db[i] = p->comp_thr_db[i], c.comp_ratio[i] = p->comp_ratio[i], c.comp_makeup_db[i] = p->comp_makeup_db[i];
        c.auto_preamp = p->auto_preamp ? 1 : 0;
        c.space = p->space && !p->hrtf_path.empty() ? 1 : 0, c.space_timbre = p->space_speakers ? 1 : 0;
        c.hrtf_path = c.space ? p->hrtf_path.c_str() : nullptr;
        c.space_angle = p->space_angle, c.space_room = p->space_room, c.space_amount = p->space_amount, c.space_head = p->space_head;
        char err[256] = {0};
        const int r = api_->configure(stage_, &c, err, static_cast<int>(sizeof err));
        api_->bypass(stage_, p->bypass ? 1 : 0);
        api_->input_gain(stage_, p->input_gain > 0 ? p->input_gain : 1.0);
        std::lock_guard<std::mutex> l(m_);
        error_ = r == 0 ? std::string() : std::string(err[0] ? err : "the stage refused its settings");
    }
}

int External::process(const double* in, int frames, double* out) {
    const size_t n = static_cast<size_t>(frames) * static_cast<size_t>(std::max(1, fmt_.channels));
    if (in != out) std::copy(in, in + n, out);
    if (stage_) api_->process(stage_, out, frames);
    return frames;
}

int External::latency_frames() const { return stage_ ? api_->latency(stage_) : 0; }

void External::reset() {
    if (stage_) api_->reset(stage_);
}

std::string External::error() const {
    std::lock_guard<std::mutex> l(m_);
    return error_;
}

double External::max_gain_db() const { return stage_ ? api_->max_gain(stage_) : 0.0; }

}  // namespace daphne::dsp
