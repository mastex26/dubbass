// Building blocks for MetroFX. Plain C++17.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace metro {
constexpr double kPi = 3.14159265358979323846;
struct St { float l = 0, r = 0; };
inline St operator+(St a, St b) { return {a.l + b.l, a.r + b.r}; }
inline St operator*(St a, float g) { return {a.l * g, a.r * g}; }
inline St mix(St dry, St wet, float g) { return {dry.l + (wet.l - dry.l) * g, dry.r + (wet.r - dry.r) * g}; }
// transparent below full scale, rounds off above it, never exceeds 2
inline float softClip(float x) { const float a = std::fabs(x); return a <= 1 ? x : std::copysign(1 + std::tanh(a - 1), x); }

struct Line {                                   // delay line with cubic interpolation
    std::vector<float> b; int w = 0;
    void size(int n) { b.assign(size_t(std::max(8, n)), 0.0f); w = 0; }
    void clear() { std::fill(b.begin(), b.end(), 0.0f); }
    void push(float x) { b[size_t(w)] = x; if (++w == int(b.size())) w = 0; }
    float at(int back) const { int i = w - back; if (i < 0) i += int(b.size()); return b[size_t(i)]; }   // 1 = newest
    float tap(double back) const {              // back >= 2
        back = std::clamp(back, 2.0, double(b.size()) - 3);
        const int i = int(back); const float f = float(back - i);
        const float a = at(i - 1), c = at(i), d = at(i + 1), e = at(i + 2);
        const float c1 = 0.5f * (d - a), c2 = a - 2.5f * c + 2 * d - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (c - d);
        return ((c3 * f + c2) * f + c1) * f + c;
    }
};
struct Svf {
    float a = 0, b = 0, low = 0, band = 0, high = 0, g = 0.1f, k = 1;
    void set(double hz, double q, double sr) { g = float(std::tan(kPi * std::clamp(hz, 10.0, sr * 0.45) / sr)); k = float(1 / q); }
    void tick(float x) {
        const float a1 = 1 / (1 + g * (g + k)), v3 = x - b, v1 = a1 * a + g * a1 * v3, v2 = b + g * a1 * a + g * g * a1 * v3;
        a = 2 * v1 - a; b = 2 * v2 - b; band = v1; low = v2; high = x - k * v1 - v2;
    }
    void clear() { a = b = low = band = high = 0; }
};
// 4x oversampled waveshaper with linear-phase filters. Latency is exactly kLatency samples.
struct Oversampled {
    static constexpr int kTaps = 129, kLatency = 32;
    std::array<float, kTaps> fir{}; std::array<float, kTaps * 2> down{}; std::array<float, 66> up{}; int upPos = 0, downPos = 0;
    Oversampled() {
        double sum = 0;
        for (int i = 0; i < kTaps; ++i) {
            const double m = i - 64, fc = 0.115;
            const double sinc = m == 0 ? 2 * fc : std::sin(2 * kPi * fc * m) / (kPi * m);
            const double win = 0.42 - 0.5 * std::cos(2 * kPi * i / 128) + 0.08 * std::cos(4 * kPi * i / 128);
            fir[size_t(i)] = float(sinc * win); sum += fir[size_t(i)];
        }
        for (auto& c : fir) c = float(c / sum);
    }
    void clear() { down.fill(0); up.fill(0); upPos = downPos = 0; }
    template <class F> float process(float x, F shape) {
        upPos = upPos ? upPos - 1 : 32; up[size_t(upPos)] = up[size_t(upPos + 33)] = x;
        for (int phase = 0; phase < 4; ++phase) {
            float s = 0; for (int j = 0, i = phase; i < kTaps; i += 4, ++j) s += fir[size_t(i)] * up[size_t(upPos + j)];
            const float y = shape(s * 4);
            downPos = downPos ? downPos - 1 : kTaps - 1; down[size_t(downPos)] = down[size_t(downPos + kTaps)] = y;
            if (phase == 0) out = 0, readOut();
        }
        return out;
    }
private:
    float out = 0;
    void readOut() { float s = 0; const float* d = down.data() + downPos; for (int i = 0; i < kTaps; ++i) s += fir[size_t(i)] * d[i]; out = s; }
};
// 8-line feedback delay network with input diffusion, damping and slow modulation.
struct Reverb {
    std::array<Line, 8> line; std::array<Line, 4> diff; std::array<float, 8> damp{}; std::array<int, 8> len{}; std::array<int, 4> dlen{}; double phase = 0, sr = 48000;
    void prepare(double rate) {
        sr = rate;
        const int base[8] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797}, d[4] = {142, 107, 379, 277};
        for (int i = 0; i < 8; ++i) line[size_t(i)].size(int(base[i] * sr / 48000 * 2.2) + 64);
        for (int i = 0; i < 4; ++i) { dlen[size_t(i)] = int(d[i] * sr / 48000); diff[size_t(i)].size(dlen[size_t(i)] + 8); }
    }
    void clear() { for (auto& l : line) l.clear(); for (auto& l : diff) l.clear(); damp.fill(0); }
    St process(St in, float size, float decaySeconds, float damping) {
        float x = 0.5f * (in.l + in.r);
        for (int i = 0; i < 4; ++i) { const float z = diff[size_t(i)].at(dlen[size_t(i)]); const float v = x - 0.6f * z; diff[size_t(i)].push(v); x = z + 0.6f * v; }
        const int base[8] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797};
        phase += 0.37 / sr; if (phase >= 1) phase -= 1;
        std::array<float, 8> y{};
        for (int i = 0; i < 8; ++i) {
            const double d = base[i] * sr / 48000 * (0.45 + 1.7 * size) + 6 * std::sin(2 * kPi * (phase + i / 8.0));
            const float raw = line[size_t(i)].tap(d);
            damp[size_t(i)] += (raw - damp[size_t(i)]) * (1.0f - 0.85f * damping);
            y[size_t(i)] = damp[size_t(i)] * float(std::pow(0.001, d / (decaySeconds * sr)));
        }
        std::array<float, 8> h = y;                                       // Hadamard mixing
        for (int s = 1; s < 8; s <<= 1) for (int i = 0; i < 8; i += s * 2) for (int j = i; j < i + s; ++j) { const float a = h[size_t(j)], b = h[size_t(j + s)]; h[size_t(j)] = a + b; h[size_t(j + s)] = a - b; }
        const float side[2] = {in.l, in.r};
        for (int i = 0; i < 8; ++i) line[size_t(i)].push(h[size_t(i)] * 0.35355339f + 0.5f * x + 0.15f * (side[i & 1] - 0.5f * (in.l + in.r)));
        return {0.45f * (y[0] - y[2] + y[4] - y[6] + y[1] * 0.5f), 0.45f * (y[1] - y[3] + y[5] - y[7] + y[0] * 0.5f)};
    }
};
// Two crossfading read heads: pitch shift by `ratio`.
struct Shifter {
    Line buf; double phase = 0, window = 2400;
    void prepare(double sr) { window = sr * 0.05; buf.size(int(window) + 16); phase = 0; }
    float process(float x, double ratio) {
        buf.push(x);
        phase += (1.0 - ratio) / window; phase -= std::floor(phase);
        const double p2 = phase + 0.5 - std::floor(phase + 0.5);
        const float g1 = float(std::sin(kPi * phase)), g2 = float(std::sin(kPi * p2));
        return buf.tap(2 + phase * window) * g1 * g1 + buf.tap(2 + p2 * window) * g2 * g2;
    }
};
}
