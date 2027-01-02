// ChronoFill FX: ten effects, each driven by its own ring of sectors turning at its own speed. Plain C++17.
#pragma once
#include "../../polychrome/src/Dsp.h"
#include <complex>
#include <string>

namespace chrono_fx {
using pc::St; using pc::kPi; using pc::lerp; using pc::clamp01;

enum Module { Time, Pump, Pitch, Formant, Grain, Blur, Filter, Drive, Crush, Space, kModules };
enum Global { Grid, Intensity, Swing, Mix, Attack, Release, Output, kGlobals };
enum Field { On, Speed, Mode, Amount, Tone, kFields };
constexpr int kNumParams = kGlobals + kModules * kFields;
inline constexpr int param(int module, int field) { return kGlobals + module * kFields + field; }
using Values = std::array<float, kNumParams>;

// rings: "v v v|v v v|...:order" where each v is 0..9 or A (full), one char per sector
struct Patterns {
    std::array<std::array<float, 64>, kModules> v {}; std::array<int, kModules> len {}; std::array<int, kModules> order {};
    Patterns() { for (int m = 0; m < kModules; ++m) { len[size_t(m)] = 16; order[size_t(m)] = m; } }
    static Patterns parse(const std::string& s) {
        Patterns p; int m = 0, n = 0; size_t i = 0;
        for (; i < s.size() && s[i] != ':'; ++i) {
            if (s[i] == '|') { if (m < kModules) p.len[size_t(m)] = n > 0 ? n : 16; ++m; n = 0; }
            else if (m < kModules && n < 64) p.v[size_t(m)][size_t(n++)] = s[i] == 'A' ? 1.0f : s[i] >= '0' && s[i] <= '9' ? float(s[i] - '0') / 10 : 0.0f;
        }
        if (m < kModules) p.len[size_t(m)] = n > 0 ? n : 16;
        if (i < s.size()) {
            std::array<int, kModules> o {}; std::array<bool, kModules> used {}; int k = 0;
            for (++i; i < s.size() && k < kModules; ++i) { const int d = s[i] - '0'; if (d >= 0 && d < kModules && !used[size_t(d)]) { used[size_t(d)] = true; o[size_t(k++)] = d; } }
            if (k == kModules) p.order = o;
        }
        return p;
    }
    std::string text() const {
        std::string s;
        for (int m = 0; m < kModules; ++m) {
            if (m) s += '|';
            for (int i = 0; i < len[size_t(m)]; ++i) { const int d = int(std::lround(clamp01(v[size_t(m)][size_t(i)]) * 10)); s += d >= 10 ? 'A' : char('0' + d); }
        }
        s += ':'; for (int m : order) s += char('0' + m);
        return s;
    }
};

inline double ringBars(int speed) { static const double b[6] = {0.25, 0.5, 1, 2, 4, 8}; return b[std::clamp(speed, 0, 5)]; }
// sector under the playhead; swing makes the first of every pair longer
inline int sectorAt(double phase, int len, float swing, float& within) {
    const double x = phase * len; int i = int(x); double f = x - i;
    if (swing > 0.001f && len > 1) {
        const int pair = i & ~1; const double t = x - pair, split = 1 + 0.5 * swing;
        if (t < split || pair + 1 >= len) { i = pair; f = t / split; } else { i = pair + 1; f = (t - split) / (2 - split); }
    }
    within = float(std::clamp(f, 0.0, 1.0));
    return std::clamp(i, 0, len - 1);
}

struct Stereo {                                                        // delay line pair
    pc::Line l, r;
    void size(int n) { l.size(n); r.size(n); }
    void push(St x) { l.push(x.l); r.push(x.r); }
    St tap(double d) const { return {l.tap(d), r.tap(d)}; }
};

inline void fft(std::complex<float>* a, int n, bool inverse) {
    for (int i = 1, j = 0; i < n; ++i) { int bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = float(2 * kPi / len) * (inverse ? 1.0f : -1.0f);
        const std::complex<float> step(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<float> w(1, 0);
            for (int k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * w; a[i + k] = u + v; a[i + k + len / 2] = u - v; w *= step; }
        }
    }
}

// spectral cloud: keeps the magnitudes, invents the phases
struct Cloud {
    static constexpr int kN = 2048, kHop = 512;
    std::array<float, kN> in {}, out {}, window {}; std::array<float, kN / 2 + 1> mag {}; std::vector<std::complex<float>> buf;
    int pos = 0;
    void prepare() { buf.assign(kN, {}); in.fill(0); out.fill(0); mag.fill(0); pos = 0; for (int i = 0; i < kN; ++i) window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * kPi * i / kN)); }
    float process(float x, bool active, int mode, float decay, pc::Rng& rng) {
        const float y = out[size_t(pos % kHop)];
        in[size_t(kN - kHop + pos % kHop)] = x;
        if (++pos % kHop == 0) frame(active, mode, decay, rng);
        return y;
    }
    void frame(bool active, int mode, float decay, pc::Rng& rng) {
        for (int i = 0; i < kN; ++i) buf[size_t(i)] = in[size_t(i)] * window[size_t(i)];
        std::move(in.begin() + kHop, in.end(), in.begin());
        std::move(out.begin() + kHop, out.end(), out.begin()); std::fill(out.end() - kHop, out.end(), 0.0f);
        fft(buf.data(), kN, false);
        for (int i = 0; i <= kN / 2; ++i) {
            const float m = std::abs(buf[size_t(i)]); float& h = mag[size_t(i)];
            if (!active) h = m;
            else if (mode != 1) h = std::max(h * decay, m * 0.9f);       // smear; freeze (1) holds what it had
        }
        for (int i = 0; i <= kN / 2; ++i) {
            const float a = rng.uni() * float(2 * kPi);
            float m = mag[size_t(i)];
            if (mode == 2) m = i % 2 == 0 ? mag[size_t(i / 2)] * 0.8f + m * 0.3f : m * 0.3f;   // shimmer: an octave up
            buf[size_t(i)] = std::polar(m, a);
        }
        for (int i = 1; i < kN / 2; ++i) buf[size_t(kN - i)] = std::conj(buf[size_t(i)]);
        buf[0] = 0; buf[kN / 2] = 0;
        fft(buf.data(), kN, true);
        for (int i = 0; i < kN; ++i) out[size_t(i)] += buf[size_t(i)].real() * window[size_t(i)] * (0.8f / kN);
    }
};

class Engine {
public:
    void prepare(double rate, bool highQuality) {
        sr = rate; hq = highQuality;
        timeBuf.size(int(sr * 12) + 16); pitchBuf.size(int(sr * 0.2) + 16); grainBuf.size(int(sr * 4) + 16); echo.size(int(sr * 1.6) + 16); echoComb.size(8192); dryMix.size(256);
        for (auto& c : cloud) c.prepare();
        verb.prepare(sr); limiter.prepare(sr); dryDrive.size(256);
        decL.clear(); decR.clear();
        state = State2(); rng = pc::Rng(); env.fill(0); target.fill(0); value.fill(0); quiet = 0; asleep = false; freeBeat = 0;
        for (auto& g : grains) g = Grain_();
    }
    int latency() const { return limiter.latency() + (hq ? kDriveDelay : 0); }
    static constexpr int kDriveDelay = pc::Decimator::kTaps / 4;
    bool sleeping() const { return asleep; }
    void set(const Values& v) { p = v; }
    float level(int module) const { return env[size_t(module)]; }
    double beatPosition() const { return freeBeat; }

    // ppq < 0: transport stopped, the rings keep turning on their own
    void process(float* left, float* right, int n, double bpm, double ppq, const Patterns& pat) {
        bpm = bpm > 20 ? bpm : 128;
        if (ppq >= 0) freeBeat = ppq;
        float inPeak = 0; for (int i = 0; i < n; ++i) inPeak = std::max({inPeak, std::fabs(left[i]), std::fabs(right[i])});
        if (asleep) {
            if (inPeak < 3.2e-5f) { freeBeat += n * bpm / (60 * sr); std::fill(left, left + n, 0.0f); std::fill(right, right + n, 0.0f); return; }
            asleep = false; quiet = 0;
        }
        const float att = float(1 - std::exp(-1.0 / (std::max(0.3f, p[Attack]) * 0.001 * sr))), rel = float(1 - std::exp(-1.0 / (std::max(0.3f, p[Release]) * 0.001 * sr)));
        const double beatSamples = 60 * sr / bpm;
        float outPeak = 0;
        for (int i = 0; i < n; ++i) {
            for (int m = 0; m < kModules; ++m) {
                const double bars = ringBars(int(p[size_t(param(m, Speed))] + 0.5f));
                double phase = freeBeat / (4 * bars); phase -= std::floor(phase);
                float within = 0;
                const int len = pat.len[size_t(m)], s = sectorAt(phase, len, p[Swing], within);
                float t = p[size_t(param(m, On))] >= 0.5f ? pat.v[size_t(m)][size_t(s)] * p[Intensity] : 0.0f;
                value[size_t(m)] = t;
                sectorPos[size_t(m)] = within; sectorLen[size_t(m)] = 4 * bars / len * beatSamples;
                fresh[size_t(m)] = s != last[size_t(m)] && t > 0; rise[size_t(m)] = t > 0 && target[size_t(m)] <= 0; last[size_t(m)] = s; target[size_t(m)] = t;
                env[size_t(m)] += (t - env[size_t(m)]) * (t > env[size_t(m)] ? att : rel);
                if (t <= 0 && env[size_t(m)] < 1e-4f) env[size_t(m)] = 0;
            }
            const St dry {left[i], right[i]};
            St x = dry;
            for (int k = 0; k < kModules; ++k) x = module(pat.order[size_t(k)], x, beatSamples);
            dryMix.push(dry);
            const St straight = hq ? dryMix.tap(kDriveDelay + 1) : dry;       // phase-aligned with the drive path
            const float mix = p[Mix], g = p[Output] * p[Output] * 2;
            const St out = limiter.process({lerp(straight.l, x.l, mix) * g, lerp(straight.r, x.r, mix) * g});
            left[i] = out.l; right[i] = out.r;
            outPeak = std::max({outPeak, std::fabs(out.l), std::fabs(out.r)});
            freeBeat += bpm / (60 * sr);
        }
        quiet = inPeak < 3.2e-5f && outPeak < 3.2e-5f ? quiet + n : 0;
        if (quiet > 3 * sr) asleep = true;
    }

private:
    struct Grain_ { double delay = 0; int age = 0, len = 0; float panL = 0.7f, panR = 0.7f; };
    struct State {
        double timeT = 0, timeD = 0, oldD = 0, slice = 1, pitchPhase = 0; float xfade = 0; bool timeOn = false;
        pc::Svf f1L, f1R, f2L, f2R, flt1L, flt1R; float combL = 0, combR = 0, toneL = 0, toneR = 0, echoL = 0, echoR = 0;
        double crushPhase = 0; float holdL = 0, holdR = 0, prevL = 0, prevR = 0; int spawn = 0, frozen = 0, tick = 0;
    };
    float field(int m, int f) const { return p[size_t(param(m, f))]; }
    static St blend(St a, St b, float t) { return {lerp(a.l, b.l, t), lerp(a.r, b.r, t)}; }

    St module(int m, St x, double beat) {
        const float e = env[size_t(m)], amount = field(m, Amount), tone = field(m, Tone);
        const int mode = int(field(m, Mode) + 0.5f);
        switch (m) {
            case Time: return time(x, e, amount, tone, mode, beat);
            case Pump: {
                const float v = value[size_t(m)] > 0 ? value[size_t(m)] : e, u = sectorPos[size_t(m)];
                float cut = e;
                if (mode == 0) { const float fall = 1 - std::min(1.0f, u / (0.25f + 0.75f * tone)); cut = std::min(e, v) * fall * fall; }
                else if (mode == 2) cut = e * float(std::sin(kPi * std::pow(u, 0.4f + 1.6f * tone)));
                state.prevL += (cut - state.prevL) * float(std::min(1.0, 1500.0 / sr));       // never a step in gain
                const float g = 1 - clamp01(state.prevL) * amount;
                return {x.l * g, x.r * g};
            }
            case Pitch: return pitch(x, e, amount, tone, mode);
            case Formant: {
                static const float vow[4][4] = {{270, 750, 400, 1100}, {700, 1200, 350, 800}, {300, 2300, 600, 1900}, {900, 2900, 1300, 3600}};
                if (--state.tick <= 0) {
                    state.tick = 16;
                    const float u = clamp01(sectorPos[size_t(m)] * (0.3f + tone) );
                    const float* v = vow[std::clamp(mode, 0, 3)];
                    const float a = lerp(v[0], v[2], u), b = lerp(v[1], v[3], u);
                    state.f1L.set(a, 6, sr); state.f1R.set(a * 1.02, 6, sr); state.f2L.set(b, 8, sr); state.f2R.set(b * 0.98, 8, sr);
                }
                auto band = [](pc::Svf& f, float in) { const float before = f.a; f.low(in); return (f.a + before) * 0.5f * f.k; };
                const St w {std::tanh((band(state.f1L, x.l) + 0.8f * band(state.f2L, x.l)) * 2.6f), std::tanh((band(state.f1R, x.r) + 0.8f * band(state.f2R, x.r)) * 2.6f)};
                return blend(x, w, e * amount);
            }
            case Grain: return grain(x, e, amount, tone, mode, beat);
            case Blur: {
                const bool active = value[size_t(m)] > 0 || e > 0.01f;
                const float decay = 0.9f + 0.099f * tone;
                const St w {cloud[0].process(x.l, active, mode, decay, rng), cloud[1].process(x.r, active, mode, decay, rng)};
                return blend(x, w, e * amount);
            }
            case Filter: return filter(x, e, amount, tone, mode);
            case Drive: return drive(x, e, amount, tone, mode);
            case Crush: {
                const float grit = tone * e;
                state.crushPhase += mode == 0 ? 1.0 : std::max(0.02, std::pow(1.0 - 0.93 * grit, 2.0)) * 48000.0 / sr;
                if (state.crushPhase >= 1) {
                    state.crushPhase -= std::floor(state.crushPhase);
                    const float q = std::pow(2.0f, mode == 1 ? 15.0f : mode == 3 ? 5 - 3 * grit : 12 - 9 * grit);
                    state.holdL = std::round(x.l * q) / q; state.holdR = std::round(x.r * q) / q;
                }
                return blend(x, {state.holdL, state.holdR}, clamp01(e * amount * 1.5f));
            }
            default: return space(x, e, amount, tone, mode, beat);
        }
    }

    St time(St x, float e, float amount, float tone, int mode, double beat) {
        timeBuf.push(x);
        const double maxD = sr * 11.5;
        if (rise[Time]) {
            state.oldD = state.timeD; state.xfade = e > 0.01f ? 1.0f : 0.0f;
            state.timeT = 0; state.timeOn = true;
            static const double div[5] = {1, 0.5, 0.25, 0.125, 1.0 / 6};
            state.slice = beat * div[std::clamp(int(tone * 4.99f), 0, 4)];
        }
        if (!state.timeOn) return x;
        const double t = state.timeT++;
        double d = 1;
        if (mode == 0) d = 1 + 2 * t;                                                   // reverse
        else if (mode == 1) { const double stop = beat * (0.25 + 3 * tone), u = std::min(t, stop); d = 1 + u * u / (2 * stop) + std::max(0.0, t - stop); }   // tape stop
        else if (mode == 2) d = 1 + t * 0.5;                                            // half speed
        else if (mode == 3) d = t < state.slice ? 1 : state.slice * std::floor(t / state.slice) + 1;   // stutter
        else { const double back = sectorLen[Time] * 0.5; d = std::max(1.0, back - t * (0.2 + tone)) ; }   // catch up
        d = std::min(d, maxD);
        if (std::fabs(d - state.timeD) > 8 && t > 0) { state.oldD = state.timeD; state.xfade = 1; }
        state.timeD = d;
        St w = timeBuf.tap(d);
        if (state.xfade > 0) { w = blend(w, timeBuf.tap(std::max(1.0, state.oldD)), state.xfade); state.xfade -= float(1 / (0.004 * sr)); }
        if (mode == 1) { const float fade = clamp01(1 - float((t - beat * (0.25 + 3 * tone)) / (0.02 * sr))); w.l *= fade; w.r *= fade; }
        if (e <= 0 && value[Time] <= 0) state.timeOn = false;
        return blend(x, w, clamp01(e * amount * 1.25f));
    }

    St pitch(St x, float e, float amount, float tone, int mode) {
        pitchBuf.push(x);
        const float u = clamp01(sectorPos[Pitch] * (0.5f + 1.5f * tone));
        static const float fixed[9] = {12, -12, 7, -5, 12, -12, 7, 24, -24};
        float semi = fixed[std::clamp(mode, 0, 8)];
        if (mode == 4 || mode == 5) semi *= u;                                          // slides
        const double window = sr * 0.045, ratio = std::pow(2.0, semi / 12.0);
        state.pitchPhase += (1 - ratio) / window; state.pitchPhase -= std::floor(state.pitchPhase);
        St w {0, 0};
        for (int h = 0; h < 2; ++h) {
            double ph = state.pitchPhase + 0.5 * h; ph -= std::floor(ph);
            const float g = float(std::sin(kPi * ph)); const St s = pitchBuf.tap(2 + ph * window);
            w.l += s.l * g * g; w.r += s.r * g * g;
        }
        if (mode == 6) return {x.l + w.l * e * amount * 0.8f, x.r + w.r * e * amount * 0.8f};   // harmony on top
        return blend(x, w, e * amount);
    }

    St grain(St x, float e, float amount, float tone, int mode, double beat) {
        const bool active = value[Grain] > 0 || e > 0.01f;
        if (rise[Grain]) state.frozen = 0;
        if (!active || mode == 1) grainBuf.push(x);                                     // scatter keeps listening
        else if (state.frozen < int(0.05 * sr)) grainBuf.push(x);                       // freeze and stretch stop after a moment
        if (active) ++state.frozen;
        if (!active) return x;
        const int len = int(sr * (0.015 + 0.18 * tone));
        if (--state.spawn <= 0) {
            state.spawn = std::max(1, len / 4);
            for (auto& g : grains) if (g.age >= g.len) {
                g.age = 0; g.len = len;
                const double reach = mode == 1 ? beat : mode == 2 ? std::min(beat, double(state.frozen) * 0.25) : 0.03 * sr;
                g.delay = mode == 2 ? std::max(double(len), 0.05 * sr + len - state.frozen * 0.1) : len + rng.uni() * reach;
                const float pan = rng.bi() * (mode == 1 ? 0.9f : 0.4f); g.panL = std::sqrt(0.5f * (1 - pan)); g.panR = std::sqrt(0.5f * (1 + pan));
                break;
            }
        }
        St w {0, 0};
        const bool held = mode != 1 && state.frozen >= int(0.05 * sr);
        for (auto& g : grains) if (g.age < g.len) {
            const float win = float(std::sin(kPi * g.age / g.len));
            const St s = grainBuf.tap(std::max(1.0, held ? g.delay - g.age : g.delay));   // frozen buffer: walk forward
            w.l += s.l * win * win * g.panL; w.r += s.r * win * win * g.panR; ++g.age;
        }
        w.l *= 0.9f; w.r *= 0.9f;
        return blend(x, w, clamp01(e * amount * 1.2f));
    }

    St filter(St x, float e, float amount, float tone, int mode) {
        if (e <= 0) return x;
        const float k = clamp01(e);
        if (mode == 4) {                                                                // comb
            const double hz = 60 * std::pow(2.0, tone * 4 + (1 - k) * 2);
            const St d = echoComb.tap(std::min(4000.0, sr / hz));
            const float fb = 0.55f + 0.4f * amount;
            const St y {std::tanh(x.l * 0.6f + d.l * fb), std::tanh(x.r * 0.6f + d.r * fb)};
            echoComb.push(y);
            return blend(x, y, k);
        }
        const double from = mode == 2 ? 20 : 18000, to = mode == 2 ? 200 * std::pow(40.0, tone) : 80 * std::pow(80.0, tone);
        const double fc = from * std::pow(to / from, double(k));
        const double q = 0.7 + 9 * amount * amount * k;
        state.flt1L.set(fc, q, sr); state.flt1R.set(fc, q, sr);
        auto run = [&](pc::Svf& f, float in) {
            const float before = f.a, low = f.low(in), band = (f.a + before) * 0.5f, high = in - f.k * band - low;
            const float y = mode == 0 ? low : mode == 1 ? band * f.k * 1.6f : mode == 2 ? high : in - f.k * band;
            return std::tanh(y * (1 + amount * 0.6f)) / (1 + amount * 0.25f);
        };
        return blend(x, {run(state.flt1L, x.l), run(state.flt1R, x.r)}, std::min(1.0f, k * 4));
    }

    static float shape(float x, int mode, float drive) {
        const float y = x * drive;
        if (mode == 0) return std::tanh(y + 0.2f) - 0.19738f;
        if (mode == 1) return std::clamp(y, -0.8f, 0.8f);
        if (mode == 2) return std::sin(y * 1.4f);
        return std::tanh(std::fabs(y) * 1.5f - 0.5f + y * 0.5f) + 0.46212f;   // silent in, silent out
    }
    St drive(St x, float e, float amount, float tone, int mode) {
        const float d = 1 + 24 * amount * amount * e, norm = 0.9f / std::pow(d, 0.35f);
        St w;
        if (hq) {
            const float ml = 0.5f * (x.l + state.toneL0), mr = 0.5f * (x.r + state.toneR0);
            w = {decL.process(shape(ml, mode, d), shape(x.l, mode, d)), decR.process(shape(mr, mode, d), shape(x.r, mode, d))};
        } else w = {shape(x.l, mode, d), shape(x.r, mode, d)};
        state.toneL0 = x.l; state.toneR0 = x.r;
        dryDrive.push(x);
        const St dry = hq ? dryDrive.tap(kDriveDelay + 1) : x;
        const float a = float(std::min(1.0, 2 * kPi * (900 * std::pow(20.0, double(tone))) / sr));
        state.toneL += (w.l * norm - state.toneL) * a; state.toneR += (w.r * norm - state.toneR) * a;
        return blend(dry, {state.toneL, state.toneR}, clamp01(e * 2));
    }

    St space(St x, float e, float amount, float tone, int mode, double beat) {
        if (mode == 3 || mode == 4) {                                                   // stereo morph
            const float mid = 0.5f * (x.l + x.r), side = 0.5f * (x.l - x.r) * (mode == 3 ? 1 - e * amount : 1 + 2.5f * e * amount);
            const float haas = mode == 4 ? (echo.tap(sr * 0.011).l - echo.tap(sr * 0.017).r) * 0.25f * e * amount : 0.0f;
            echo.push(x);
            return {mid + side + haas, mid - side - haas};
        }
        const float send = e * amount;
        St w {0, 0};
        if (mode == 1 || mode == 2) {
            static const double div[4] = {0.75, 0.5, 1.0 / 3, 0.25};
            const double d = std::min(sr * 1.5, beat * div[std::clamp(int(tone * 3.99f), 0, 3)]);
            const St t = echo.tap(d);
            state.echoL += (t.l - state.echoL) * 0.5f; state.echoR += (t.r - state.echoR) * 0.5f;
            echo.push({(x.l + x.r) * 0.5f * send + state.echoR * 0.62f, state.echoL * 0.62f});
            w = {state.echoL, state.echoR};
        }
        if (mode == 0 || mode == 2) {
            const St v = verb.process({x.l * send + w.l * 0.3f, x.r * send + w.r * 0.3f}, 0.4f + 0.55f * tone, 1.2f + 6 * tone, 0.35f);
            w.l += v.l * 0.9f; w.r += v.r * 0.9f;
        }
        return {x.l + w.l, x.r + w.r};
    }

    double sr = 48000, freeBeat = 0, quiet = 0; bool hq = false, asleep = false;
    Values p {};
    std::array<float, kModules> env {}, target {}, value {}, sectorPos {}; std::array<double, kModules> sectorLen {};
    std::array<int, kModules> last {}; std::array<bool, kModules> fresh {}, rise {};
    struct State2 : State { float toneL0 = 0, toneR0 = 0; };
    State2 state;
    Stereo timeBuf, pitchBuf, grainBuf, echo, dryDrive, dryMix, echoComb;
    std::array<Cloud, 2> cloud; std::array<Grain_, 10> grains; pc::Reverb verb; pc::Limiter limiter; pc::Decimator decL, decR; pc::Rng rng;
};
}
