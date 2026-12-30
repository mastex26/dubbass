// DesmoSynth audio engine: 16 voices + master chain. Plain C++17.
#pragma once
#include "Wavetable.h"

namespace desmo {

// id, name, min, max, default
#define DESMO_PARAMS(X) \
 X(level,"Level",0,1,0.8) X(a,"A",0,1,0.5) X(b,"B",0,1,0.5) X(c,"C",0,1,0.5) X(d,"D",0,1,0.5) \
 X(curve,"Curve",0,1,0.5) X(humanize,"Humanize",0,1,0.2) X(subLevel,"Sub",0,1,0.5) X(texture,"Texture",0,1,0.15) X(fm,"FM",0,1,0) \
 X(glide,"Glide",0,1,0) X(mode,"Filter Type",0,2,0) X(cutoff,"Cutoff",0,1,0.75) X(reso,"Resonance",0,1,0.2) X(envCut,"Env>Cutoff",-1,1,0.2) \
 X(envA,"Env>A",-1,1,0) X(envB,"Env>B",-1,1,0) X(envC,"Env>C",-1,1,0) X(envD,"Env>D",-1,1,0) \
 X(attack,"Attack",0,1,0.05) X(decay,"Decay",0,1,0.4) X(sustain,"Sustain",0,1,0.8) X(release,"Release",0,1,0.3) \
 X(modAttack,"Mod Attack",0,1,0.02) X(modDecay,"Mod Decay",0,1,0.35) X(modSustain,"Mod Sustain",0,1,0.3) X(modRelease,"Mod Release",0,1,0.3) \
 X(distType,"Drive Type",0,2,0) X(drive,"Drive",0,1,0.2) X(width,"Width",0,1,0.5) X(chorus,"Chorus",0,1,0.2) X(reverb,"Reverb",0,1,0.2) \
 X(comp,"Comp",0,1,0.3) X(oversample,"Oversample x4",0,1,0)

struct Params {
#define X(id, name, lo, hi, def) float id = float(def);
    DESMO_PARAMS(X)
#undef X
};
constexpr int kVoices = 16, kEnvPoints = 64;

struct Env {
    double value = 0; int stage = 0;       // 0 off, 1 attack, 2 decay/sustain, 3 release
    void tick(double aCoef, double dCoef, double sustain, double rCoef) {
        if (stage == 1) { value += aCoef; if (value >= 1) { value = 1; stage = 2; } }
        else if (stage == 2) value += (sustain - value) * dCoef;
        else if (stage == 3) { value -= value * rCoef; if (value < 1e-4) { value = 0; stage = 0; } }
    }
};
struct Filter {
    double s1 = 0, s2 = 0;
    double tick(double x, double g, double k, int mode) {
        const double a1 = 1 / (1 + g * (g + k)), v3 = x - s2;
        const double v1 = a1 * s1 + g * a1 * v3, v2 = s2 + g * a1 * s1 + g * g * a1 * v3;
        s1 = std::tanh((2 * v1 - s1) * 0.5) * 2; s2 = 2 * v2 - s2;      // saturating resonance
        return mode == 0 ? v2 : mode == 1 ? v1 : x - k * v1 - v2;
    }
};
struct Voice {
    int note = -1; bool held = false, sustained = false; float vel = 0; unsigned age = 0;
    double freq = 0, target = 0, phL = 0, phR = 0, phSub = 0, time = 0, drift = 0, driftTarget = 0, rumble = 0, noiseLp = 0;
    int driftCount = 0; Env amp, mod; Filter left, right;
};
struct Delay {
    std::vector<float> buf; int w = 0;
    void size(int n) { buf.assign(size_t(std::max(4, n)), 0.0f); w = 0; }
    void push(float x) { buf[w] = x; if (++w == int(buf.size())) w = 0; }
    float tap(double d) const {
        double p = w - d; const int n = int(buf.size()); while (p < 0) p += n;
        const int i = int(p) % n; const float f = float(p - std::floor(p)); return buf[i] + f * (buf[(i + 1) % n] - buf[i]);
    }
};
struct Comb { Delay d; float store = 0; float tick(float x) { const float y = d.tap(double(d.buf.size()) - 1); store = y * 0.7f + store * 0.3f; d.push(x + store * 0.84f); return y; } };
struct Allpass { Delay d; float tick(float x) { const float y = d.tap(double(d.buf.size()) - 1); d.push(x + y * 0.5f); return y - x; } };

class Engine {
public:
    std::array<float, kEnvPoints> drawn;               // user-drawn amplitude curve
    Engine() { drawn.fill(1.0f); }

    void prepare(double sampleRate) {
        sr = sampleRate;
        chorusL.size(int(sr * 0.05)); chorusR.size(int(sr * 0.05));
        const int combs[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617}, alls[4] = {556, 441, 341, 225};
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < 8; ++i) comb[c][i].d.size(int((combs[i] + 23 * c) * sr / 44100));
            for (int i = 0; i < 4; ++i) all[c][i].d.size(int((alls[i] + 23 * c) * sr / 44100));
        }
        fir.reserve(96); histL.reserve(96); histR.reserve(96); factor = 0; setFactor(2); reset();
    }
    void reset() {
        for (auto& v : voices) v = Voice{};
        pedal = false; lastFreq = 0; compEnv = 0; limGain = 1; std::fill(histL.begin(), histL.end(), 0.0f); std::fill(histR.begin(), histR.end(), 0.0f);
        for (auto* d : {&chorusL, &chorusR}) std::fill(d->buf.begin(), d->buf.end(), 0.0f);
        for (int c = 0; c < 2; ++c) { for (auto& x : comb[c]) { std::fill(x.d.buf.begin(), x.d.buf.end(), 0.0f); x.store = 0; } for (auto& x : all[c]) std::fill(x.d.buf.begin(), x.d.buf.end(), 0.0f); }
    }
    // New table fades in over 20 ms. The caller keeps a reference so nothing is freed here.
    void setTable(const std::shared_ptr<const Wavetable>& t) { if (t == table) return; old = table; table = t; xfade = old ? 0.0 : 1.0; }
    void setParams(const Params& np) { p = np; setFactor(p.oversample > 0.5f ? 4 : 2); }

    void noteOn(int note, float velocity) {
        Voice* v = nullptr;
        for (auto& c : voices) if (c.note == note && c.amp.stage) { v = &c; break; }
        if (!v) for (auto& c : voices) if (!c.amp.stage) { v = &c; break; }
        if (!v) { v = &voices[0]; for (auto& c : voices) if (c.age < v->age) v = &c; }
        const bool fresh = !v->amp.stage;
        if (fresh) { *v = Voice{}; v->phL = rnd01(); v->phR = v->phL + 0.02 * rnd01(); v->phSub = rnd01(); }   // free-running phase
        v->note = note; v->vel = 0.35f + 0.65f * velocity; v->held = true; v->sustained = false; v->age = ++clock; v->time = 0;
        v->target = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        v->freq = (p.glide > 0.001f && lastFreq > 0) ? lastFreq : v->target; lastFreq = v->target;
        v->amp.stage = 1; v->mod.stage = 1; v->mod.value = 0;
    }
    void noteOff(int note) { for (auto& v : voices) if (v.note == note && v.held) { v.held = false; if (pedal) v.sustained = true; else release(v); } }
    void sustain(bool down) { pedal = down; if (!down) for (auto& v : voices) if (v.sustained) { v.sustained = false; release(v); } }
    void allNotesOff() { pedal = false; for (auto& v : voices) if (v.amp.stage) { v.held = v.sustained = false; release(v); } }
    int activeVoices() const { int n = 0; for (auto& v : voices) n += v.amp.stage != 0; return n; }
    double phaseForDisplay() const { const Voice* best = nullptr; for (auto& v : voices) if (v.amp.stage && (!best || v.age > best->age)) best = &v; return best ? best->phL - std::floor(best->phL) : -1.0; }

    void process(float* outL, float* outR, int n) {
        const double os = sr * factor;
        auto seconds = [](double k, double lo, double hi) { return lo * std::pow(hi / lo, k); };
        const double aInc = 1 / (seconds(p.attack, 0.002, 4) * os), mInc = 1 / (seconds(p.modAttack, 0.002, 4) * os);
        auto coef = [os](double s) { return 1 - std::exp(-4.0 / (s * os)); };
        const double dC = coef(seconds(p.decay, 0.01, 6)), rC = coef(seconds(p.release, 0.01, 8));
        const double mdC = coef(seconds(p.modDecay, 0.01, 6)), mrC = coef(seconds(p.modRelease, 0.01, 8));
        const double drawSpan = seconds(p.attack, 0.002, 4) + seconds(p.decay, 0.01, 6) + 0.5;
        const double glideC = p.glide > 0.001f ? coef(seconds(p.glide, 0.01, 2)) : 1.0;
        const double k = 2.0 - 1.9 * p.reso, curve = std::pow(2.0, (p.curve - 0.5) * 3.0);
        const int mode = int(std::lround(p.mode)), dist = int(std::lround(p.distType));
        const double drive = 1 + 14 * p.drive * p.drive, dnorm = 1 / std::tanh(std::min(drive, 3.0));

        for (int s = 0; s < n; ++s) {
            for (int o = 0; o < factor; ++o) {
                double l = 0, r = 0;
                for (auto& v : voices) if (v.amp.stage) {
                    v.amp.tick(aInc, dC, p.sustain, rC); v.mod.tick(mInc, mdC, p.modSustain, mrC);
                    v.freq += (v.target - v.freq) * glideC; v.time += 1 / os;
                    if (--v.driftCount <= 0) { v.driftCount = int(os * 0.12); v.driftTarget = rnd01() * 2 - 1; }
                    v.drift += (v.driftTarget - v.drift) * (6.0 / os);
                    const double f = v.freq * (1 + p.humanize * 0.008 * v.drift), dt = f / os, wide = 0.0025 * p.width;
                    int lv = 0; const double room = 0.45 * sr / f; while (lv < kLevels - 1 && ((kSize / 2 - 1) >> lv) > room) ++lv;
                    const double fmv = p.fm > 0 ? p.fm * 0.35 * std::sin(kTau * v.phSub * 4) * (0.3 + 0.7 * v.mod.value) : 0.0;
                    const int fmLv = std::min(kLevels - 1, lv + (p.fm > 0 ? 1 : 0));
                    double a = read(v.phL + fmv, fmLv, v.time, v.mod.value), b = read(v.phR + fmv, fmLv, v.time, v.mod.value);
                    if (p.curve != 0.5f) { a = std::copysign(std::pow(std::fabs(a), curve), a); b = std::copysign(std::pow(std::fabs(b), curve), b); }
                    // Osc B: same formula an octave down, shifted, saturated, plus a clean sine
                    const double sub = 0.7 * std::tanh(1.8 * read(v.phSub + 0.25, std::min(kLevels - 1, lv + 3), v.time, v.mod.value)) + 0.5 * std::sin(kTau * v.phSub);
                    v.phL += dt * (1 + wide); v.phR += dt * (1 - wide); v.phSub += dt * 0.5;
                    if (v.phL > 1024) v.phL -= 1024; if (v.phR > 1024) v.phR -= 1024; if (v.phSub > 1024) v.phSub -= 1024;

                    if (p.texture > 0) {
                        const double white = rnd01() * 2 - 1;
                        v.noiseLp += (white - v.noiseLp) * std::min(1.0, 900.0 / os);
                        v.rumble += (v.noiseLp - v.rumble) * std::min(1.0, 500.0 / os);
                        const double glass = v.time < 0.12 ? std::exp(-v.time * 45) * (white - v.noiseLp) * 0.6 + std::exp(-v.time * 70) * 0.5 * (std::sin(kTau * 3150 * v.time) + std::sin(kTau * 5230 * v.time)) * 0.5 : 0.0;
                        const double knock = v.time < 0.06 ? std::exp(-v.time * 90) * std::sin(kTau * (60 * v.time + 1.5 * (1 - std::exp(-v.time * 80)))) : 0.0;
                        const double x = p.texture;
                        a += x * (std::sin(a * (1 + 3 * x) * 1.9) - a) * 0.7; b += x * (std::sin(b * (1 + 3 * x) * 1.9) - b) * 0.7;
                        const double extra = x * (glass + knock + 1.6 * v.rumble);
                        a += extra; b += extra;
                    }
                    a += p.subLevel * sub; b += p.subLevel * sub;
                    const double cut = 20.0 * std::pow(1000.0, std::clamp(p.cutoff + p.envCut * v.mod.value, 0.0, 1.0));
                    const double g = std::tan(3.14159265358979323846 * std::min(cut, os * 0.22) / os);
                    a = v.left.tick(a, g, k, mode); b = v.right.tick(b, g, k, mode);
                    const double pos = std::min(1.0, v.time / drawSpan) * (kEnvPoints - 1);
                    const int i = std::min(int(pos), kEnvPoints - 2);
                    const double shape = drawn[i] + (pos - i) * (drawn[i + 1] - drawn[i]);
                    const double gain = v.amp.value * shape * v.vel * p.level * 0.28;
                    l += a * gain; r += b * gain;
                }
                if (p.drive > 0.001f) { l = shapeDrive(l, dist, drive, dnorm); r = shapeDrive(r, dist, drive, dnorm); }
                histL[hist] = float(l); histR[hist] = float(r); hist = (hist + 1) % int(histL.size());
                xfade = std::min(1.0, xfade + 1.0 / (0.02 * os));
            }
            float l = 0, r = 0; const int len = int(fir.size());
            for (int i = 0, j = hist; i < len; ++i) { j = j ? j - 1 : len - 1; l += fir[i] * histL[j]; r += fir[i] * histR[j]; }
            master(l, r);
            outL[s] = l; outR[s] = r;
        }
    }

private:
    void setFactor(int f) {
        if (f == factor) return;
        factor = f; const int len = 24 * f;
        fir.assign(size_t(len), 0.0f); histL.assign(size_t(len), 0.0f); histR.assign(size_t(len), 0.0f); hist = 0;
        double sum = 0;
        for (int i = 0; i < len; ++i) {
            const double m = i - (len - 1) / 2.0, fc = 0.46 / f;
            const double sinc = std::fabs(m) < 1e-9 ? 2 * fc : std::sin(kTau * fc * m) / (3.14159265358979323846 * m);
            const double win = 0.42 - 0.5 * std::cos(kTau * i / (len - 1)) + 0.08 * std::cos(2 * kTau * i / (len - 1));
            fir[i] = float(sinc * win); sum += fir[i];
        }
        for (auto& c : fir) c = float(c / sum);
    }
    double read(double phase, int level, double time, double mod) const {
        if (!table) return 0;
        const double v = table->read(phase, level, time, mod);
        if (xfade >= 1 || !old) return v;
        const double u = old->read(phase, level, time, mod); return u + (v - u) * xfade;
    }
    static double shapeDrive(double x, int type, double drive, double norm) {
        if (type == 1) return std::sin(std::clamp(x * drive, -40.0, 40.0)) * 0.8;          // wavefolder
        if (type == 2) { const double steps = 64.0 / drive + 2; return std::round(std::clamp(x * (1 + drive * 0.2), -1.5, 1.5) * steps) / steps; }  // crusher
        return std::tanh(x * drive) * norm * 0.8;
    }
    void release(Voice& v) { v.amp.stage = 3; v.mod.stage = 3; }
    void master(float& l, float& r) {
        const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * (p.width * 2.5f);
        l = mid + side; r = mid - side;
        chorusL.push(l); chorusR.push(r); chorusPhase += 0.6 / sr; chorusPhase -= std::floor(chorusPhase);
        const double m = std::sin(kTau * chorusPhase), q = std::cos(kTau * chorusPhase);
        l += p.chorus * 0.6f * (chorusL.tap(sr * (0.012 + 0.004 * m)) - l * 0.3f);
        r += p.chorus * 0.6f * (chorusR.tap(sr * (0.012 + 0.004 * q)) - r * 0.3f);
        const float in = (l + r) * 0.015f; float wl = 0, wr = 0;
        for (int i = 0; i < 8; ++i) { wl += comb[0][i].tick(in); wr += comb[1][i].tick(in); }
        for (int i = 0; i < 4; ++i) { wl = all[0][i].tick(wl); wr = all[1][i].tick(wr); }
        l += p.reverb * wl; r += p.reverb * wr;
        const float peak = std::max(std::fabs(l), std::fabs(r));
        compEnv += (peak - compEnv) * float(1 - std::exp(-1.0 / (sr * (peak > compEnv ? 0.005 : 0.12))));
        const float thr = 1.0f - 0.7f * p.comp;
        const float cg = compEnv > thr ? std::pow(compEnv / thr, -0.6f) : 1.0f;
        l *= cg * (1 + 0.8f * p.comp); r *= cg * (1 + 0.8f * p.comp);
        const float ceiling = 0.966f;                                                       // -0.3 dBFS brickwall
        const float pk = std::max(std::fabs(l), std::fabs(r)), want = pk > ceiling ? ceiling / pk : 1.0f;
        limGain = want < limGain ? want : limGain + (want - limGain) * float(1 - std::exp(-1.0 / (sr * 0.08)));
        l *= limGain; r *= limGain;
    }
    double rnd01() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed / 4294967296.0; }

    double sr = 44100, lastFreq = 0, xfade = 1, chorusPhase = 0; int factor = 0, hist = 0; unsigned seed = 0x1234567u, clock = 0; bool pedal = false;
    float compEnv = 0, limGain = 1;
    Params p; std::shared_ptr<const Wavetable> table, old; std::array<Voice, kVoices> voices;
    std::vector<float> fir, histL, histR; Delay chorusL, chorusR; Comb comb[2][8]; Allpass all[2][4];
};
}
