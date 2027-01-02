// CRT Vocal Rack: six vocal pedals in any order, three mood axes, voice calibration. Plain C++17.
#pragma once
#include "../../polychrome/src/Dsp.h"
#include <string>

namespace vrack {
using pc::St; using pc::kPi; using pc::lerp; using pc::clamp01;

enum Pedal { Clean, Comp, Tune, Sat, Double, Space, kPedals };
enum Global { Aggro, Energy, Punch, Output, MudHz, EssHz, kGlobals };
enum Field { On, Mix, A, B, C, D, kFields };
constexpr int kNumParams = kGlobals + kPedals * kFields;
inline constexpr int param(int pedal, int field) { return kGlobals + pedal * kFields + field; }
using Values = std::array<float, kNumParams>;

struct Order {
    std::array<int, kPedals> p {0, 1, 2, 3, 4, 5};
    static Order parse(const std::string& s) {
        Order o; std::array<bool, kPedals> used {}; int n = 0; Order r;
        for (char ch : s) { const int d = ch - '0'; if (d >= 0 && d < kPedals && !used[size_t(d)]) { used[size_t(d)] = true; r.p[size_t(n++)] = d; } }
        return n == kPedals ? r : o;
    }
    std::string text() const { std::string s; for (int d : p) s += char('0' + d); return s; }
};

inline float db(float x) { return 20.0f * std::log10(x + 1.0e-7f); }
inline float gain(float d) { return std::pow(10.0f, d / 20.0f); }
inline float coef(double seconds, double sr) { return float(1 - std::exp(-1.0 / std::max(1.0, seconds * sr))); }
struct Follow { float e = 0; float run(float x, float up, float down) { e += (x - e) * (x > e ? up : down); return e; } };

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    float run(float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void set(int type, double hz, double q, double sr) {          // 0 low-pass, 1 high-pass, 2 band-pass (0 dB peak)
        const double w = 2 * kPi * std::clamp(hz, 10.0, sr * 0.45) / sr, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
        double n0 = al, n1 = 0, n2 = -al;
        if (type == 0) { n0 = (1 - c) / 2; n1 = 1 - c; n2 = n0; }
        if (type == 1) { n0 = (1 + c) / 2; n1 = -(1 + c); n2 = n0; }
        b0 = float(n0 / a0); b1 = float(n1 / a0); b2 = float(n2 / a0); a1 = float(-2 * c / a0); a2 = float((1 - al) / a0);
    }
};

// YIN on a roughly 24 kHz copy of the voice.
struct Detector {
    static constexpr int kSize = 1024, kWindow = 512;
    std::array<float, kSize> ring {}; std::array<float, 500> d {};
    int at = 0, step = 2, n = 0, hop = 0; float acc = 0; double rate = 24000; float hz = 0; std::array<float, 3> last {};
    void prepare(double sr) { step = std::max(1, int(std::lround(sr / 24000))); rate = sr / step; ring.fill(0); at = n = hop = 0; acc = hz = 0; last.fill(0); }
    void push(float x) {
        acc += x; if (++n < step) return;
        ring[size_t(at)] = acc / step; at = (at + 1) % kSize; acc = 0; n = 0;
        if (++hop >= 128) { hop = 0; analyse(); }
    }
    void analyse() {
        std::array<float, kSize> x; for (int i = 0; i < kSize; ++i) x[size_t(i)] = ring[size_t((at + i) % kSize)];
        const int lo = std::max(2, int(rate / 900)), hi = std::min(int(d.size()) - 1, int(rate / 65));
        const int start = kSize - kWindow - hi;
        float energy = 0; for (int i = kSize - kWindow; i < kSize; ++i) energy += x[size_t(i)] * x[size_t(i)];
        float found = 0;
        if (start >= 0 && energy / kWindow > 1.0e-5f) {
            float sum = 0; d[0] = 1;
            for (int t = 1; t <= hi; ++t) {
                float s = 0; for (int i = 0; i < kWindow; ++i) { const float q = x[size_t(start + hi + i)] - x[size_t(start + hi + i - t)]; s += q * q; }
                sum += s; d[size_t(t)] = sum > 0 ? s * t / sum : 1;
            }
            for (int t = lo; t < hi; ++t) if (d[size_t(t)] < 0.18f) {
                while (t + 1 < hi && d[size_t(t + 1)] < d[size_t(t)]) ++t;
                const float a = d[size_t(t - 1)], b = d[size_t(t)], c = d[size_t(t + 1)], den = a - 2 * b + c;
                found = float(rate / (t + (std::fabs(den) > 1.0e-9f ? 0.5f * (a - c) / den : 0.0f)));
                break;
            }
        }
        last = {last[1], last[2], found};
        auto m = last; std::sort(m.begin(), m.end()); hz = m[1];
    }
};

// Delay-line pitch shifter that jumps by whole periods of the voice, so the splices stay in phase.
struct Shifter {
    pc::Line l, r; double d = 200, old = 200, base = 200; int fade = 0, len = 1;
    void prepare(double sr, double nominal) { l.size(int(sr * 0.08)); r.size(int(sr * 0.08)); base = d = old = nominal; fade = 0; }
    St process(St in, double ratio, double period, St* dry) {
        l.push(in.l); r.push(in.r);
        if (dry) *dry = {l.tap(base + 1), r.tap(base + 1)};
        d += 1 - ratio; old += 1 - ratio;
        const double lo = 24, hi = lo + period + std::max(48.0, base - lo);
        if (fade == 0 && (d < lo || d > hi)) {
            old = d; d += d < lo ? period : -period;
            len = fade = std::clamp(int(period * 0.5), 32, 384);
        }
        St y {l.tap(d + 1), r.tap(d + 1)};
        if (fade > 0) {
            const float k = float(fade--) / len;
            y.l = lerp(y.l, l.tap(old + 1), k); y.r = lerp(y.r, r.tap(old + 1), k);
        }
        return y;
    }
    void rest() { d = old = base; fade = 0; }
};

// 2x oversampling around a waveshaper: 32 samples of delay at the base rate.
struct Over {
    pc::Decimator up, down;
    void clear() { up.clear(); down.clear(); }
    static float out(const pc::Decimator& f) { float s = 0; const float* h = f.hist.data() + f.pos; for (int i = 0; i < pc::Decimator::kTaps; ++i) s += f.fir[size_t(i)] * h[i]; return s; }
    template <class Shape> float run(float x, Shape&& shape) {
        up.push(2 * x); const float a = out(up); up.push(0); const float b = out(up);
        down.push(shape(a)); const float y = out(down); down.push(shape(b));
        return y;
    }
};

inline float midiOf(float hz) { return 69 + 12 * std::log2(hz / 440); }
inline bool inScale(int note, int key, int scale) {
    static const bool major[12] = {1,0,1,0,1,1,0,1,0,1,0,1}, minor[12] = {1,0,1,1,0,1,0,1,1,0,1,0};
    const int i = ((note - key) % 12 + 12) % 12;
    return scale == 0 || (scale == 1 ? major[i] : minor[i]);
}
inline int nearestNote(float midi, int key, int scale) {
    const int c = int(std::lround(midi)); int best = c; float dist = 99;
    for (int n = c - 2; n <= c + 2; ++n) if (inScale(n, key, scale) && std::fabs(n - midi) < dist) { dist = std::fabs(n - midi); best = n; }
    return best;
}

// what the moods do to the knobs
inline Values effective(const Values& in) {
    Values v = in;
    const float a = in[Aggro] / 100, e = in[Energy] / 100, t = in[Punch] / 100;
    auto add = [&](int p, int f, float x, float lo, float hi) { v[size_t(param(p, f))] = std::clamp(v[size_t(param(p, f))] + x, lo, hi); };
    add(Sat, B, 35 * a + 8 * e, 0, 100); add(Sat, C, 12 * a, 0, 100); add(Sat, D, std::max(0.0f, -a) * 35, 0, 100);
    add(Comp, A, -7 * a, -50, 0); add(Comp, B, 1.5f * a, 1, 10);
    add(Space, A, std::max(0.0f, -a) * 12 + std::max(0.0f, -e) * 10 - std::max(0.0f, a) * 8, 0, 100);
    add(Space, B, 18 * e, 0, 100);
    add(Double, A, 30 * e, 0, 100); add(Double, B, 18 * e, 0, 100);
    add(Comp, C, 0, 1, 80);
    v[size_t(param(Comp, C))] = std::clamp(v[size_t(param(Comp, C))] * std::pow(2.0f, t), 0.5f, 120.0f);
    v[size_t(param(Comp, D))] = std::clamp(v[size_t(param(Comp, D))] * std::pow(2.0f, -1.3f * t), 20.0f, 900.0f);
    return v;
}

struct Meters { float hz = 0, note = 0, target = 0, corr = 0, peak = 0, comp = 0, ess = 0, gate = 0, lufs = -70, duck = 0; };

class Engine {
public:
    Meters meters;
    void set(const Values& v, const Order& o) { target = effective(v); order = o; }
    void prepare(double rate, bool highQuality) {
        sr = rate; hq = highQuality; now = target; tick = 0;
        nominal = sr * 0.004;
        det.prepare(sr); tune.prepare(sr, nominal); down.prepare(sr, nominal); up.prepare(sr, nominal);
        for (auto* o : {&overL, &overR}) o->clear();
        for (auto* l : {&dryL, &dryR}) l->size(64);
        for (auto* l : {&dblL, &dblR}) l->size(int(sr * 0.08));
        for (auto* l : {&echoL, &echoR}) l->size(int(sr * 4.2));
        reverb.prepare(sr); limiter.prepare(sr);
        for (auto& f : hp) f = {}; for (auto& f : mudBp) f = {}; for (auto& f : essBp) f = {}; for (auto& f : charHp) f = {}; for (auto& f : charLp) f = {}; for (auto& f : airHp) f = {};
        kShelf.set(1, 100, 0.7, sr); kBand.set(2, 2500, 0.5, sr);
        gateEnv = compEnv = fastEnv = slowEnv = fullEnv = mudEnv = essEnv = essFull = duckEnv = {};
        gateGain = 1; tiltL = tiltR = dcL = dcR = dcInL = dcInR = 0; curCorr = 0; held = 0; phase = 0; echoTime = sr * 0.25; lu = 0;
        mix.fill(0); for (int p = 0; p < kPedals; ++p) mix[size_t(p)] = wanted(p);
        coefficients();
    }
    int latency() const { return int(nominal) + (hq ? 32 : 0) + limiter.latency(); }

    void process(float* left, float* right, int n, double bpm) {
        tempo = bpm > 20 ? bpm : 120;
        meters.peak = 0;
        for (int i = 0; i < n; ++i) {
            if (--tick < 0) { tick = 31; smooth(); coefficients(); }
            St x {left[i], right[i]};
            if (!std::isfinite(x.l) || !std::isfinite(x.r)) x = {};
            det.push(0.5f * (x.l + x.r));
            for (int p : order.p) {
                float& m = mix[size_t(p)]; m += (wanted(p) - m) * mixCoef;
                switch (p) {
                    case Clean: x = clean(x, m); break;
                    case Comp: x = comp(x, m); break;
                    case Tune: x = pitch(x, m); break;
                    case Sat: x = saturate(x, m); break;
                    case Double: x = doubler(x, m); break;
                    default: x = space(x, m); break;
                }
            }
            const float out = gain(now[Output]);
            x.l *= out; x.r *= out;
            const float k = kBand.run(0.5f * (x.l + x.r)), w = kShelf.run(0.5f * (x.l + x.r)) + 0.6f * k;
            lu += (w * w - lu) * luCoef;
            x = limiter.process(x);
            left[i] = x.l; right[i] = x.r;
            meters.peak = std::max(meters.peak, std::max(std::fabs(x.l), std::fabs(x.r)));
        }
        meters.hz = det.hz; meters.lufs = lu > 1.0e-7f ? 10 * std::log10(lu) : -70;
    }

private:
    float v(int p, int f) const { return now[size_t(param(p, f))]; }
    float wanted(int p) const { return target[size_t(param(p, On))] > 0.5f ? target[size_t(param(p, Mix))] / 100 : 0.0f; }
    void smooth() {
        const float k = coef(0.015, sr / 32);
        for (int i = 0; i < kNumParams; ++i) now[size_t(i)] += (target[size_t(i)] - now[size_t(i)]) * k;
        // switches and lists jump
        for (int i : {param(Tune, A), param(Tune, B), param(Tune, D), param(Sat, A), param(Space, C)}) now[size_t(i)] = target[size_t(i)];
    }
    void coefficients() {
        mixCoef = coef(0.004, sr); luCoef = coef(0.4, sr);
        for (auto& f : hp) f.set(1, v(Clean, B), 0.707, sr);
        for (auto& f : mudBp) f.set(2, now[MudHz], 1.4, sr);
        for (auto& f : essBp) f.set(2, now[EssHz], 1.2, sr);
        const int type = int(v(Sat, A) + 0.5f);
        const double lo = type == 2 ? 550 : 320, hi = type == 2 ? 3800 : 3300;
        for (auto& f : charHp) f.set(1, lo, type == 2 ? 1.1 : 0.707, sr);
        for (auto& f : charLp) f.set(0, hi, type == 2 ? 1.4 : 0.707, sr);
        for (auto& f : airHp) f.set(1, 6500, 0.707, sr);
        up_ = coef(0.002, sr); down_ = coef(0.12, sr);
        compUp = coef(v(Comp, C) * 0.001, sr); compDown = coef(v(Comp, D) * 0.001, sr);
    }

    St clean(St in, float m) {
        St y {hp[0].run(in.l), hp[1].run(in.r)};
        const float level = std::max(std::fabs(y.l), std::fabs(y.r));
        const float env = gateEnv.run(level, coef(0.001, sr), coef(0.03, sr));
        const float thr = v(Clean, A);
        if (db(env) > thr) gateOpen = true; else if (db(env) < thr - 5) gateOpen = false;
        const float want = gateOpen || thr <= -79.5f ? 1.0f : 0.06f;
        gateGain += (want - gateGain) * (want > gateGain ? up_ : down_);
        // boxiness: cut only when that band sticks out
        const St bp {mudBp[0].run(y.l), mudBp[1].run(y.r)};
        const float full = fullEnv.run(level, coef(0.005, sr), coef(0.08, sr));
        const float band = mudEnv.run(std::max(std::fabs(bp.l), std::fabs(bp.r)), coef(0.005, sr), coef(0.08, sr));
        const float mud = 1 - gain(-11 * v(Clean, C) / 100 * clamp01((db(band) - db(full) + 10) / 9));
        y.l -= bp.l * mud; y.r -= bp.r * mud;
        const St s {essBp[0].run(y.l), essBp[1].run(y.r)};
        const float sb = essEnv.run(std::max(std::fabs(s.l), std::fabs(s.r)), coef(0.0007, sr), coef(0.04, sr));
        const float sf = essFull.run(std::max(std::fabs(y.l), std::fabs(y.r)), coef(0.0007, sr), coef(0.04, sr));
        const float amt = v(Clean, D) / 100 * clamp01((db(sb) - db(sf) + 11) / 8) * (db(sb) > -45 ? 1.0f : 0.0f);
        const float ess = 1 - gain(-15 * amt);
        y.l = (y.l - s.l * ess) * gateGain; y.r = (y.r - s.r * ess) * gateGain;
        meters.ess = 15 * amt * (m > 0.01f); meters.gate = gateGain;
        return {lerp(in.l, y.l, m), lerp(in.r, y.r, m)};
    }

    St comp(St in, float m) {
        const float level = std::max(std::fabs(in.l), std::fabs(in.r));
        const float e = db(compEnv.run(level, compUp, compDown));
        const float thr = v(Comp, A), slope = 1 - 1 / v(Comp, B), over = e - thr;
        const float gr = over < -3 ? 0.0f : over < 3 ? slope * (over + 3) * (over + 3) / 12 : slope * over;
        const float fast = fastEnv.run(level, coef(0.0008, sr), coef(0.04, sr)), slow = slowEnv.run(level, coef(0.03, sr), coef(0.22, sr));
        const float shape = now[Punch] / 100 * std::clamp(db(fast) - db(slow), -10.0f, 10.0f) * (db(slow) > -55 ? 0.65f : 0.0f);
        const float makeup = -thr * slope * 0.45f;
        const float g = gain(makeup - gr + shape);
        meters.comp = gr * (m > 0.01f);
        return {lerp(in.l, in.l * g, m), lerp(in.r, in.r * g, m)};
    }

    double period() const { return det.hz > 60 ? sr / det.hz : sr * 0.008; }

    St pitch(St in, float m) {
        const int key = int(v(Tune, A) + 0.5f), scale = int(v(Tune, B) + 0.5f);
        const float shift = std::round(v(Tune, D)), speed = v(Tune, C) / 100;
        float want = 0;
        if (det.hz > 60) {
            const float midi = midiOf(det.hz);
            int note = nearestNote(midi, key, scale);
            if (held > 0 && inScale(held, key, scale) && std::fabs(midi - held) < std::fabs(midi - note) + 0.18f) note = held;
            held = note; want = note - midi; meters.note = midi; meters.target = note + shift;
        } else { held = 0; meters.note = meters.target = 0; }
        const float slow = 1 - speed;
        curCorr += (want - curCorr) * coef(0.0008 + slow * slow * 0.25, sr);
        meters.corr = curCorr;
        St dry;
        if (m < 0.0005f && target[size_t(param(Tune, On))] < 0.5f) { tune.rest(); tune.process(in, 1.0, period(), &dry); return dry; }
        const St y = tune.process(in, std::pow(2.0, (curCorr + shift) / 12.0), period(), &dry);
        return {lerp(dry.l, y.l, m), lerp(dry.r, y.r, m)};
    }

    St saturate(St in, float m) {
        const int type = int(v(Sat, A) + 0.5f);
        const float drive = v(Sat, B) / 100, tone = (v(Sat, C) - 50) / 50, air = v(Sat, D) / 100;
        St x = in;
        if (type == 2 || type == 3) x = {charLp[0].run(charHp[0].run(in.l)), charLp[1].run(charHp[1].run(in.r))};
        const float g = 1 + drive * drive * (type >= 4 ? 30.0f : type == 2 ? 22.0f : 12.0f) + drive * 2;
        const float norm = 1 / std::pow(g, 0.62f);
        auto shape = [&](float s) {
            const float z = s * g;
            switch (type) {
                case 0: return (std::tanh(z + 0.25f) - 0.2449f) * norm * 1.05f;        // tube: even harmonics
                case 1: return z / std::sqrt(1 + z * z) * norm;                         // tape
                case 2: return std::clamp(1.5f * z - 0.2f * z * z * z, -0.9f, 0.9f) * norm;
                case 3: return std::tanh(z) * norm;
                default: return (std::tanh(z) * 0.7f + std::clamp(z, -0.6f, 0.6f) * 0.5f) * norm;
            }
        };
        St y, dry = in;
        if (hq) {
            dryL.push(in.l); dryR.push(in.r); dry = {dryL.at(33), dryR.at(33)};
            y = {overL.run(x.l, shape), overR.run(x.r, shape)};
        } else y = {shape(x.l), shape(x.r)};
        // drop the DC the tube bias makes
        dcL = y.l - dcInL + 0.9975f * dcL; dcInL = y.l; dcR = y.r - dcInR + 0.9975f * dcR; dcInR = y.r; y = {dcL, dcR};
        const float split = coef(1.0 / (2 * kPi * 1500), sr);
        tiltL += (y.l - tiltL) * split; tiltR += (y.r - tiltR) * split;
        const float low = 1 - 0.45f * tone, high = gain(8 * tone);
        y = {tiltL * low + (y.l - tiltL) * high, tiltR * low + (y.r - tiltR) * high};
        const float al = airHp[0].run(y.l), ar = airHp[1].run(y.r);
        y.l += air * (al * 1.1f + 0.25f * std::tanh(al * 5)); y.r += air * (ar * 1.1f + 0.25f * std::tanh(ar * 5));
        return {lerp(dry.l, y.l, m), lerp(dry.r, y.r, m)};
    }

    St doubler(St in, float m) {
        const float width = v(Double, A) / 100, detune = v(Double, B) / 100, lowOct = v(Double, C) / 100, highOct = v(Double, D) / 100;
        const float mono = 0.5f * (in.l + in.r);
        dblL.push(mono); dblR.push(mono);
        phase += 1.0 / sr; if (phase > 1000) phase -= 1000;
        // the doubles sit a 1/64 and a 1/48 note behind, kept between 12 and 40 ms
        const double beat = 60 / tempo;
        const double t1 = std::clamp(beat / 16, 0.012, 0.028), t2 = std::clamp(beat / 12, 0.019, 0.040);
        const double depth = sr * (0.0004 + 0.0022 * detune);
        const float a = dblL.tap(sr * t1 + depth * std::sin(2 * kPi * 0.71 * phase) + 2), b = dblR.tap(sr * t2 + depth * std::sin(2 * kPi * 0.53 * phase + 2.1) + 2);
        St y = in;
        const float side = 0.5f + 0.5f * width;
        y.l += 0.75f * (a * side + b * (1 - side)); y.r += 0.75f * (b * side + a * (1 - side));
        const St o {mono, mono};
        const St d = down.process(o, 0.5, std::min(period() * 2, sr * 0.028), nullptr), u = up.process(o, 2.0, period(), nullptr);
        const float voiced = det.hz > 60 ? 1.0f : 0.35f;
        octGate += (voiced - octGate) * coef(0.015, sr);
        y.l += octGate * (d.l * lowOct * 0.9f + u.l * highOct * 0.6f); y.r += octGate * (d.r * lowOct * 0.9f + u.r * highOct * 0.6f);
        const float comp = 1 / (1 + 0.28f * m);
        return {lerp(in.l, y.l, m) * comp, lerp(in.r, y.r, m) * comp};
    }

    St space(St in, float m) {
        const float rv = v(Space, A) / 100, dl = v(Space, B) / 100, duck = v(Space, D) / 100;
        static const double beats[5] = {1, 0.5, 0.75, 0.25, 2};
        const double want = std::min(sr * 4, sr * 60 / tempo * beats[std::clamp(int(v(Space, C) + 0.5f), 0, 4)]);
        echoTime += (want - echoTime) * coef(0.08, sr);
        const float level = duckEnv.run(std::max(std::fabs(in.l), std::fabs(in.r)), coef(0.004, sr), coef(0.22, sr));
        const float thr = std::max(-42.0f, v(Clean, A) + 8);
        const float dg = 1 - 0.9f * duck * clamp01((db(level) - thr) / 14);
        meters.duck = (1 - dg) * (m > 0.01f);
        const float el = echoL.tap(echoTime), er = echoR.tap(echoTime);
        const float fb = 0.2f + 0.4f * dl;
        const float damp = coef(1.0 / (2 * kPi * 3800), sr), thin = coef(1.0 / (2 * kPi * 250), sr);
        lpL += (er - lpL) * damp; lpR += (el - lpR) * damp; hsL += (lpL - hsL) * thin; hsR += (lpR - hsR) * thin;
        const float on = m > 0.0005f ? 1.0f : 0.0f;
        echoL.push(on * 0.5f * (in.l + in.r) + (lpL - hsL) * fb); echoR.push((lpR - hsR) * fb);
        const St r = reverb.process({in.l * on, in.r * on}, 0.35f + 0.4f * rv, 0.7f + 3.6f * rv, 0.45f);
        const float rg = rv * 0.9f, eg = dl > 0.001f ? 0.25f + 0.65f * dl : 0.0f;
        return {in.l + m * dg * (r.l * rg + el * eg), in.r + m * dg * (r.r * rg + er * eg)};
    }

    double sr = 48000, tempo = 120, nominal = 192, phase = 0, echoTime = 12000;
    bool hq = false, gateOpen = false; int tick = 0, held = 0;
    Values target {}, now {}; Order order;
    std::array<float, kPedals> mix {};
    Detector det; Shifter tune, down, up; Over overL, overR; pc::Line dryL, dryR, dblL, dblR, echoL, echoR; pc::Reverb reverb; pc::Limiter limiter;
    Biquad hp[2], mudBp[2], essBp[2], charHp[2], charLp[2], airHp[2], kShelf, kBand;
    Follow gateEnv, compEnv, fastEnv, slowEnv, fullEnv, mudEnv, essEnv, essFull, duckEnv;
    float gateGain = 1, tiltL = 0, tiltR = 0, dcL = 0, dcR = 0, dcInL = 0, dcInR = 0, curCorr = 0, lu = 0, octGate = 0, lpL = 0, lpR = 0, hsL = 0, hsR = 0;
    float mixCoef = 0.01f, luCoef = 0.001f, up_ = 0.01f, down_ = 0.001f, compUp = 0.01f, compDown = 0.001f;
};

// Five seconds of the singer: room noise, voice pitch, where the box and the hiss are, how much the level moves.
struct Result { bool ok = false; float noise = -60, voice = -20, range = 12, f0 = 0, mudHz = 220, essHz = 6500, gate = -55, lowCut = 80, thr = -20, ratio = 3; };
class Calibrator {
public:
    static constexpr int kMud = 5, kEss = 6;
    static float mudAt(int i) { static const float f[kMud] = {150, 180, 215, 255, 300}; return f[i]; }
    static float essAt(int i) { static const float f[kEss] = {5000, 5600, 6300, 7100, 8000, 9000}; return f[i]; }
    void start(double rate) {
        sr = rate; total = 0; n = 0; sum = 0; levels.clear(); levels.reserve(300); pitches.clear(); pitches.reserve(300); det.prepare(sr);
        for (int i = 0; i < kMud; ++i) { mud[i] = {}; mud[i].set(2, mudAt(i), 6, sr); me[i] = 0; }
        for (int i = 0; i < kEss; ++i) { ess[i] = {}; ess[i].set(2, essAt(i), 6, sr); ee[i] = 0; }
    }
    float progress() const { return float(std::min(1.0, total / (sr * 5))); }
    bool push(float x) {                                    // true when five seconds are in
        if (total >= sr * 5) return true;
        ++total; det.push(x); sum += double(x) * x;
        for (int i = 0; i < kMud; ++i) { const float y = mud[i].run(x); me[i] += double(y) * y; }
        for (int i = 0; i < kEss; ++i) { const float y = ess[i].run(x); ee[i] += double(y) * y; }
        if (++n >= int(sr * 0.02)) { levels.push_back(float(10 * std::log10(sum / n + 1.0e-10))); if (det.hz > 60) pitches.push_back(det.hz); sum = 0; n = 0; }
        return total >= sr * 5;
    }
    Result result() const {
        Result r; if (levels.size() < 100) return r;
        auto l = levels; std::sort(l.begin(), l.end());
        auto at = [&](double q) { return l[size_t(q * (l.size() - 1))]; };
        r.noise = at(0.08); r.voice = at(0.85); r.range = at(0.95) - at(0.5);
        if (r.voice < -55 || pitches.size() < 20) return r;              // nobody sang
        auto p = pitches; std::sort(p.begin(), p.end()); r.f0 = p[p.size() / 2];
        int m = 0, e = 0; for (int i = 1; i < kMud; ++i) if (me[i] > me[m]) m = i; for (int i = 1; i < kEss; ++i) if (ee[i] > ee[e]) e = i;
        r.mudHz = mudAt(m); r.essHz = essAt(e);
        r.gate = std::clamp(std::min(r.noise + 9, r.voice - 18), -75.0f, -28.0f);
        r.lowCut = std::clamp(p[p.size() / 10] * 0.72f, 60.0f, 170.0f);
        r.thr = std::clamp(r.voice - 2, -40.0f, -6.0f);
        r.ratio = std::clamp(1.8f + r.range / 7, 2.0f, 5.0f);
        r.ok = true; return r;
    }
private:
    double sr = 48000, sum = 0, me[kMud] {}, ee[kEss] {}; long total = 0; int n = 0;
    Biquad mud[kMud], ess[kEss]; Detector det; std::vector<float> levels, pitches;
};
}
