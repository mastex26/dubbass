// Building blocks for PolyChrome 2000. Plain C++17.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace pc {
constexpr double kPi = 3.14159265358979323846;
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
struct St { float l = 0, r = 0; };
struct Rng { uint32_t s = 0x2545F491; float uni() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s) * 2.3283064e-10f; } float bi() { return uni() * 2 - 1; } };

// Six morphable frames, each band-limited per octave (additive synthesis, no aliasing from harmonics).
struct Tables {
    static constexpr int kSize = 2048, kFrames = 6, kMips = 10;
    std::vector<float> d;
    Tables() : d(size_t(kSize + 1) * kFrames * kMips, 0.0f) {
        std::array<float, kSize> sine{};
        for (int i = 0; i < kSize; ++i) sine[size_t(i)] = float(std::sin(2 * kPi * i / kSize));
        for (int f = 0; f < kFrames; ++f) {
            float norm = 1;
            for (int m = 0; m < kMips; ++m) {
                float* t = d.data() + index(f, m);
                for (int h = 1; h <= (512 >> m); ++h) {
                    const float a = harmonic(f, h);
                    if (a != 0) for (int i = 0; i < kSize; ++i) t[i] += a * sine[size_t((i * h) & (kSize - 1))];
                }
                if (m == 0) { float p = 0; for (int i = 0; i < kSize; ++i) p = std::max(p, std::fabs(t[i])); norm = 0.9f / std::max(p, 1.0e-3f); }
                for (int i = 0; i < kSize; ++i) t[i] *= norm;
                t[kSize] = t[0];
            }
        }
    }
    static float harmonic(int frame, int h) {
        const float n = float(h);
        switch (frame) {
            case 0: return h == 1 ? 1.0f : h == 2 ? 0.12f : 0.0f;                                  // liquid sine
            case 1: return (h & 1) ? (((h / 2) & 1) ? -1.0f : 1.0f) / (n * n) : 0.05f / (n * n);   // soft triangle
            case 2: return (h & 1) ? 1.0f / std::pow(n, 1.6f) : 0.0f;                              // hollow plastic
            case 3: return 1.0f / n;                                                              // saw
            case 4: return float(std::sin(kPi * n * 0.28)) / n;                                    // pulse
            default: return (h == 1 ? 1.0f : h == 5 || h == 7 || h == 11 || h == 16 || h == 23 ? 0.45f : 0.0f) + (h > 24 ? 0.0f : 0.06f / n); // glass digital
        }
    }
    static size_t index(int f, int m) { return size_t(f * kMips + m) * (kSize + 1); }
    static const Tables& get() { static const Tables t; return t; }
    // phase 0..1, frame 0..5
    float read(float frame, int mip, double phase) const {
        const int f = std::clamp(int(frame), 0, kFrames - 2); const float ft = clamp01(frame - f);
        const float p = float(phase) * kSize; const int i = std::min(int(p), kSize - 1); const float t = p - i;
        const float* a = d.data() + index(f, mip); const float* b = d.data() + index(f + 1, mip);
        return lerp(lerp(a[i], a[i + 1], t), lerp(b[i], b[i + 1], t), ft);
    }
    static int mipFor(double increment) { int m = 0; double h = 512; while (m < kMips - 1 && h * increment > 0.5) { h *= 0.5; ++m; } return m; }
};

struct Line {
    std::vector<float> b; int w = 0;
    void size(int n) { b.assign(size_t(std::max(8, n)), 0.0f); w = 0; }
    void clear() { std::fill(b.begin(), b.end(), 0.0f); }
    void push(float x) { b[size_t(w)] = x; if (++w == int(b.size())) w = 0; }
    float at(int back) const { int i = w - back; if (i < 0) i += int(b.size()); return b[size_t(i)]; }
    float tap(double back) const { back = std::clamp(back, 1.0, double(b.size()) - 2); const int i = int(back); return lerp(at(i), at(i + 1), float(back - i)); }
};

struct Svf {
    float a = 0, b = 0, g = 0.1f, k = 1;
    void set(double hz, double q, double sr) { g = float(std::tan(kPi * std::clamp(hz, 10.0, sr * 0.45) / sr)); k = float(1 / q); }
    float low(float x) {
        const float a1 = 1 / (1 + g * (g + k)), v3 = x - b, v1 = a1 * a + g * a1 * v3, v2 = b + g * a1 * a + g * g * a1 * v3;
        a = 2 * v1 - a; b = 2 * v2 - b; return v2;
    }
};

// Tuned comb (Karplus-Strong) with damping and dispersion, plus four modal partials.
// materialX: 0 plastic, 0.5 glass, 1 chrome.
struct Resonator {
    Line comb; float lp = 0, apX = 0, apY = 0, lpA = 0.5f, apC = 0, fb = 0.9f; double delay = 100;
    struct Mode { float y1 = 0, y2 = 0, c = 0, r2 = 0, in = 0; } modes[4];
    void prepare(double sr) { comb.size(int(sr / 18) + 16); clear(); }
    void clear() { comb.clear(); lp = apX = apY = 0; for (auto& m : modes) m.y1 = m.y2 = 0; }
    void tune(double hz, float x, float t60, double sr) {
        hz = std::clamp(hz, 20.0, sr / 8);
        const double w = 2 * kPi * hz / sr;
        lpA = std::clamp(lerp(0.25f, 0.92f, x) + float(hz / sr) * 4, 0.05f, 0.97f);
        apC = x < 0.5f ? -0.1f * x : lerp(-0.05f, -0.45f, (x - 0.5f) * 2);
        const double b = 1.0 - lpA;
        const double lpDelay = std::atan2(b * std::sin(w), 1 - b * std::cos(w)) / w;
        const double apDelay = (w - 2 * std::atan2(apC * std::sin(w), 1 + apC * std::cos(w))) / w;
        delay = std::max(2.0, sr / hz - lpDelay - apDelay);
        fb = float(std::pow(0.001, 1.0 / (std::max(0.05f, t60) * hz)));
        static const float ratio[3][4] = {{1, 2.0f, 3.01f, 4.1f}, {1, 2.32f, 4.25f, 6.63f}, {1, 2.76f, 5.40f, 8.93f}};
        const int i = x < 0.5f ? 0 : 1; const float t = clamp01((x - i * 0.5f) * 2);
        for (int k = 0; k < 4; ++k) {
            const double f = hz * lerp(ratio[i][k], ratio[i + 1][k], t), mw = 2 * kPi * f / sr;
            const double decay = t60 * lerp(0.12f, 0.7f, x) / (1 + 0.45 * k), r = std::pow(0.001, 1.0 / (std::max(0.02, decay) * sr));
            Mode& m = modes[k];
            m.c = float(2 * r * std::cos(mw)); m.r2 = float(r * r); m.in = f < sr * 0.45 ? float(std::sin(mw)) * 0.09f / (1 + 0.6f * k) : 0.0f;
        }
    }
    float process(float exc) {
        comb.push(0);                                       // reserve the slot, then write the loop value
        const float d = comb.tap(delay + 1);
        lp += (d - lp) * lpA;
        const float ap = apC * lp + apX - apC * apY; apX = lp; apY = ap;
        int slot = comb.w - 1; if (slot < 0) slot += int(comb.b.size());
        comb.b[size_t(slot)] = exc + ap * fb;
        float sum = 0;
        for (auto& m : modes) { const float y = m.c * m.y1 - m.r2 * m.y2 + m.in * exc; m.y2 = m.y1; m.y1 = y; sum += y; }
        return ap * 0.7f + sum;
    }
};

// 8-line feedback delay network, bright "plate" voicing.
struct Reverb {
    std::array<Line, 8> line; std::array<Line, 4> diff; std::array<float, 8> damp{}; std::array<int, 4> dlen{}; double phase = 0, sr = 48000;
    static int base(int i) { static const int b[8] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797}; return b[i]; }
    void prepare(double rate) {
        sr = rate; const int d[4] = {142, 107, 379, 277};
        for (int i = 0; i < 8; ++i) line[size_t(i)].size(int(base(i) * sr / 48000 * 2.2) + 64);
        for (int i = 0; i < 4; ++i) { dlen[size_t(i)] = int(d[i] * sr / 48000); diff[size_t(i)].size(dlen[size_t(i)] + 8); }
        damp.fill(0); phase = 0;
    }
    St process(St in, float size, float decay, float damping) {
        float x = 0.5f * (in.l + in.r);
        for (int i = 0; i < 4; ++i) { const float z = diff[size_t(i)].at(dlen[size_t(i)]); const float v = x - 0.6f * z; diff[size_t(i)].push(v); x = z + 0.6f * v; }
        phase += 0.37 / sr; if (phase >= 1) phase -= 1;
        std::array<float, 8> y{};
        for (int i = 0; i < 8; ++i) {
            const double d = base(i) * sr / 48000 * (0.45 + 1.7 * size) + 6 * std::sin(2 * kPi * (phase + i / 8.0));
            damp[size_t(i)] += (line[size_t(i)].tap(d) - damp[size_t(i)]) * (1.0f - 0.85f * damping);
            y[size_t(i)] = damp[size_t(i)] * float(std::pow(0.001, d / (decay * sr)));
        }
        std::array<float, 8> h = y;
        for (int s = 1; s < 8; s <<= 1) for (int i = 0; i < 8; i += s * 2) for (int j = i; j < i + s; ++j) { const float a = h[size_t(j)], b = h[size_t(j + s)]; h[size_t(j)] = a + b; h[size_t(j + s)] = a - b; }
        for (int i = 0; i < 8; ++i) line[size_t(i)].push(h[size_t(i)] * 0.35355339f + 0.5f * x);
        return {0.45f * (y[0] - y[2] + y[4] - y[6] + y[1] * 0.5f), 0.45f * (y[1] - y[3] + y[5] - y[7] + y[0] * 0.5f)};
    }
};

// Linear-phase half-band low-pass followed by 2:1 decimation.
struct Decimator {
    static constexpr int kTaps = 65;
    std::array<float, kTaps> fir{}; std::array<float, kTaps * 2> hist{}; int pos = 0;
    Decimator() {
        double sum = 0;
        for (int i = 0; i < kTaps; ++i) {
            const int m = i - kTaps / 2;
            const double sinc = m == 0 ? 0.5 : std::sin(kPi * 0.5 * m) / (kPi * m);
            const double win = 0.42 - 0.5 * std::cos(2 * kPi * i / (kTaps - 1)) + 0.08 * std::cos(4 * kPi * i / (kTaps - 1));
            fir[size_t(i)] = float(sinc * win); sum += fir[size_t(i)];
        }
        for (auto& c : fir) c = float(c / sum);
    }
    void clear() { hist.fill(0); pos = 0; }
    void push(float x) { pos = pos ? pos - 1 : kTaps - 1; hist[size_t(pos)] = hist[size_t(pos + kTaps)] = x; }
    float process(float first, float second) {
        push(first); push(second);
        float s = 0; const float* h = hist.data() + pos; for (int i = 0; i < kTaps; ++i) s += fir[size_t(i)] * h[i];
        return s;
    }
};

// Look-ahead peak limiter: gain is ramped down before the peak arrives, so it never overshoots.
struct Limiter {
    static constexpr float kCeiling = 0.966f;
    Line l, r; std::vector<float> need; std::vector<double> win; int len = 64, pos = 0; double sum = 0; float held = 1, rel = 0.001f;
    void prepare(double sr) {
        len = std::max(16, int(sr * 0.0015));
        l.size(len + 4); r.size(len + 4); need.assign(size_t(len), 1.0f); win.assign(size_t(len), 1.0); sum = len; pos = 0; held = 1; rel = float(1 - std::exp(-1.0 / (0.08 * sr)));
    }
    int latency() const { return len - 1; }
    St process(St in) {
        l.push(in.l); r.push(in.r);
        const float peak = std::max(std::fabs(in.l), std::fabs(in.r));
        need[size_t(pos)] = peak > kCeiling ? kCeiling / peak : 1.0f;
        float mn = 1; for (float v : need) mn = std::min(mn, v);
        held = mn < held ? mn : held + (mn - held) * rel;
        sum += held - win[size_t(pos)]; win[size_t(pos)] = held;
        if (++pos == len) pos = 0;
        const float g = float(sum / len);
        return {std::clamp(l.at(len) * g, -kCeiling, kCeiling), std::clamp(r.at(len) * g, -kCeiling, kCeiling)};
    }
};
}
