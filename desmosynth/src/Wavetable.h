// Renders a formula into band-limited wavetables (off the audio thread).
#pragma once
#include "Formula.h"
#include <array>
#include <complex>
#include <memory>

namespace desmo {

constexpr int kSize = 2048, kLevels = 11, kTimeFrames = 24, kModLayers = 5;
constexpr double kTimeSpan = 4.0;          // seconds of "t" covered; then it swings back
constexpr double kTau = 6.28318530717958647692;

struct Macro { double a = 0.5, b = 0.5, c = 0.5, d = 0.5; std::array<double, 4> env{{0, 0, 0, 0}}; };

inline void fft(std::vector<std::complex<double>>& v, bool inverse) {
    const size_t n = v.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j |= bit;
        if (i < j) std::swap(v[i], v[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const auto w = std::polar(1.0, (inverse ? kTau : -kTau) / double(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> cur(1, 0);
            for (size_t k = 0; k < len / 2; ++k, cur *= w) {
                const auto u = v[i + k], t = v[i + k + len / 2] * cur;
                v[i + k] = u + t; v[i + k + len / 2] = u - t;
            }
        }
    }
}

struct Wavetable {
    int times = 1, mods = 1;
    std::vector<float> data;               // [mod][time][level][sample]
    const float* frame(int m, int t, int level) const { return data.data() + size_t(((m * times + t) * kLevels + level)) * kSize; }

    float read(double phase, int level, double time, double mod) const {
        const double span = std::fmod(std::max(0.0, time), 2 * kTimeSpan);
        const double tp = (span > kTimeSpan ? 2 * kTimeSpan - span : span) / kTimeSpan * (times - 1);
        const double mp = std::clamp(mod, 0.0, 1.0) * (mods - 1);
        const int t0 = std::min(int(tp), times - 1), m0 = std::min(int(mp), mods - 1);
        const int t1 = std::min(t0 + 1, times - 1), m1 = std::min(m0 + 1, mods - 1);
        const double p = (phase - std::floor(phase)) * kSize;
        const int i = int(p) & (kSize - 1), j = (i + 1) & (kSize - 1); const float f = float(p - std::floor(p));
        auto at = [&](int m, int t) { const float* w = frame(m, t, level); return w[i] + f * (w[j] - w[i]); };
        const float ft = float(tp - t0), fm = float(mp - m0);
        float v = at(m0, t0); if (t1 != t0) v += ft * (at(m0, t1) - v);
        if (m1 != m0) { float u = at(m1, t0); if (t1 != t0) u += ft * (at(m1, t1) - u); v += fm * (u - v); }
        return v;
    }
};

inline double chaosAt(int i, double t) { return 0.6 * std::sin(i * kTau * 7 / kSize + 2.1 * t) * std::sin(i * kTau * 13 / kSize - 1.3 * t) + 0.4 * std::sin(i * kTau * 29 / kSize + 5.0 * t); }

// Returns nullptr and fills `error` if the formula is wrong or produces NaN/Inf.
inline std::shared_ptr<Wavetable> buildWavetable(const std::string& text, const Macro& k, std::string& error) {
    Formula f;
    if (!f.compile(text)) { error = f.error(); return nullptr; }
    auto w = std::make_shared<Wavetable>();
    const bool modded = std::any_of(k.env.begin(), k.env.end(), [](double e) { return e != 0; });
    w->times = kTimeFrames; w->mods = modded ? kModLayers : 1;
    w->data.assign(size_t(w->mods * w->times * kLevels) * kSize, 0.0f);
    std::vector<std::complex<double>> spec(kSize), tmp(kSize);
    std::vector<double> raw(kSize);
    for (int m = 0; m < w->mods; ++m) {
        const double e = modded ? double(m) / (kModLayers - 1) : 0.0;
        for (int t = 0; t < w->times; ++t) {
            Vars v; v.t = kTimeSpan * t / (w->times - 1);
            v.a = k.a + k.env[0] * e; v.b = k.b + k.env[1] * e; v.c = k.c + k.env[2] * e; v.d = k.d + k.env[3] * e;
            for (int i = 0; i < kSize; ++i) {
                v.x = kTau * i / kSize; v.chaos = chaosAt(i, v.t);
                const double y = f.eval(v);
                if (!std::isfinite(y)) { error = "NaN or Inf (division by zero, sqrt/log of a negative?)"; return nullptr; }
                raw[i] = std::clamp(y, -8.0, 8.0);
            }
            constexpr int fade = 24;                                 // soften the loop seam
            for (int i = 0; i < fade; ++i) { const double g = double(i + 1) / (fade + 1); raw[kSize - fade + i] += g * (raw[0] - raw[kSize - fade + i]); }
            for (int i = 0; i < kSize; ++i) spec[i] = raw[i];
            fft(spec, false);
            spec[0] = 0;                                             // no DC
            double peak = 0;
            for (int level = 0; level < kLevels; ++level) {
                const int keep = std::max(1, (kSize / 2 - 1) >> level);
                for (int i = 0; i < kSize; ++i) { const int h = i <= kSize / 2 ? i : kSize - i; tmp[i] = h <= keep ? spec[i] : 0; }
                fft(tmp, true);
                float* out = w->data.data() + size_t((m * w->times + t) * kLevels + level) * kSize;
                for (int i = 0; i < kSize; ++i) out[i] = float(tmp[i].real() / kSize);
                if (level == 0) for (int i = 0; i < kSize; ++i) peak = std::max(peak, std::fabs(double(out[i])));
            }
            const float norm = peak > 1e-6 ? float(1.0 / peak) : 0.0f;
            float* out = w->data.data() + size_t((m * w->times + t) * kLevels) * kSize;
            for (int i = 0; i < kLevels * kSize; ++i) out[i] *= norm;
        }
    }
    error.clear();
    return w;
}
}
