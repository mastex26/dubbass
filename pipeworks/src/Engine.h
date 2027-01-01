// PipeWorks Bass: clean mono sub below the split, reese + two pipe resonators + factory noise above it. Plain C++17.
#pragma once
#include "../../polychrome/src/Dsp.h"

namespace pw {
using pc::St; using pc::kPi; using pc::lerp; using pc::clamp01;

enum Param { SubWave, SubLevel, Warmth, Split, Reese, Detune, Drift,
             Pipes, Material, PipeMode, PipeSize, PipeRing, Noise, NoiseType, Punch,
             Cutoff, Reso, Notch, Formant, Vowel, FilterPos, Character, Pressure,
             Lfo1Rate, Lfo1Hz, Lfo1Depth, Lfo1Target, Lfo2Rate, Lfo2Hz, Lfo2Depth, Lfo2Target,
             Loft, Style, Decay, Release, Legato, Glide, VelSens, Volume, kNumParams };
using Values = std::array<float, kNumParams>;

// Comb "pipe": negative feedback gives the hollow odd harmonics of a closed tube. Tuned with filter delay removed.
struct Tube {
    pc::Line line; float lp = 0, a = 0.5f, fb = 0.9f; double delay = 100;
    void prepare(double sr) { line.size(int(sr / 12) + 16); lp = 0; }
    void tune(double hz, float damping, float t60, double sr) {          // sounds at hz
        hz = std::clamp(hz, 12.0, sr / 8);
        const double w = 2 * kPi * hz / sr;
        a = std::clamp(damping + float(hz / sr) * 6, 0.02f, 0.98f);
        const double b = 1.0 - a, lpDelay = std::atan2(b * std::sin(w), 1 - b * std::cos(w)) / w;
        delay = std::max(2.0, sr / hz * 0.5 - lpDelay);
        fb = float(std::pow(0.001, 0.5 / (std::max(0.03f, t60) * hz)));
    }
    float process(float x) {
        lp += (line.tap(delay) - lp) * a;
        const float y = x - lp * fb;
        line.push(y);
        return y;
    }
};

class Engine {
public:
    static constexpr int kSaws = 5;
    void prepare(double rate) {
        sr = rate; small.prepare(sr); large.prepare(sr); limiter.prepare(sr);
        for (auto& e : early) e.size(int(sr * 0.09) + 8);
        rng = pc::Rng(); env = pipeEnv = steam = 0; held = 0; gate = false; playing = false; quiet = 0; asleep = false;
        pitch = 36; beat = 0; counter = 0; age = 0; subPhase = lfoPhase1 = lfoPhase2 = 0;
        for (int i = 0; i < kSaws; ++i) { phase[i] = (i * 0.37) - std::floor(i * 0.37); inc[i] = 0.001; drift[i] = driftTo[i] = 0; }
        pre = Bank(); post = Bank(); hpL = hpR = Hp(); compLow = compHigh = 0; lowL = lowR = 0; loftHp = Hp(); dcx = dcy = 0;
        now = target;
    }
    double rate() const { return sr; }
    int latency() const { return limiter.latency(); }
    bool sleeping() const { return asleep; }
    void set(const Values& v) { target = v; }
    float pressureGauge() const { return gauge; }                        // 0..1, above 0.85 is the red zone

    void noteOn(int note, float velocity) {
        asleep = false; quiet = 0;
        for (int i = 0; i < held; ++i) if (stack[size_t(i)] == note) { for (int j = i; j < held - 1; ++j) stack[size_t(j)] = stack[size_t(j + 1)]; --held; break; }
        const bool tied = held > 0;
        if (held < int(stack.size())) stack[size_t(held++)] = note;
        current = note;
        if (tied && target[Legato] >= 0.5f) return;                      // glide only, no new attack
        if (!playing || env < 0.01f || target[Glide] < 0.01f) pitch = note;
        vel = velocity; gate = true; playing = true; age = 0;
    }
    void noteOff(int note) {
        for (int i = 0; i < held; ++i) if (stack[size_t(i)] == note) { for (int j = i; j < held - 1; ++j) stack[size_t(j)] = stack[size_t(j + 1)]; --held; break; }
        if (held > 0) current = stack[size_t(held - 1)];
        else if (gate) { gate = false; steam = now[Pressure] * env; }
    }
    void allOff() { held = 0; gate = false; }

    void process(float* left, float* right, int n, double bpm, double ppq) {
        bpm = bpm > 20 ? bpm : 120;
        if (asleep) { std::fill(left, left + n, 0.0f); std::fill(right, right + n, 0.0f); return; }
        if (ppq >= 0) beat = ppq;
        float loudest = 0;
        for (int i = 0; i < n; ++i) {
            if (counter == 0) control(bpm);
            if (++counter == 32) counter = 0;
            const St out = tick();
            left[i] = out.l; right[i] = out.r;
            loudest = std::max({loudest, std::fabs(out.l), std::fabs(out.r)});
            beat += bpm / (60 * sr);
        }
        gauge = std::max(loudest * (0.75f + 0.3f * now[Pressure]), gauge * 0.9f);
        quiet = loudest < 3.2e-5f && !playing ? quiet + n : 0;
        if (quiet > 3 * sr) { asleep = true; gauge = 0; }
    }

private:
    struct Hp {                                                          // 24 dB/oct high-pass
        pc::Svf a, b;
        float run(float x) { return one(b, one(a, x)); }
        static float one(pc::Svf& f, float x) { const float band0 = f.a, y = f.low(x); (void) band0; const float v1 = (f.a + band0) * 0.5f; return x - f.k * v1 - y; }
        void set(double hz, double sr) { a.set(hz, 0.5412, sr); b.set(hz, 1.3066, sr); }
    };
    struct Bank { pc::Svf lp, n, f1, f2; };

    double sr = 48000, beat = 0, subPhase = 0, lfoPhase1 = 0, lfoPhase2 = 0, quiet = 0, age = 0;
    double phase[kSaws]{}, inc[kSaws]{}; float drift[kSaws]{}, driftTo[kSaws]{};
    Values target{}, now{};
    pc::Rng rng; Tube small, large; pc::Limiter limiter; std::array<pc::Line, 2> early;
    Bank pre, post; Hp hpL, hpR, loftHp;
    std::array<int, 32> stack{}; int held = 0, current = 36, counter = 0;
    float pitch = 36, vel = 1, env = 0, pipeEnv = 0, steam = 0, gauge = 0, noiseLp = 0, noiseBp = 0, clank = 0, rumble = 0;
    float compLow = 0, compHigh = 0, lowL = 0, lowR = 0, dcx = 0, dcy = 0, hold = 0, holdPhase = 0, lfoNotch = 0;
    bool gate = false, playing = false, asleep = false;
    double subHz = 55, fmPhase = 0;

    void control(double bpm) {
        now = target;
        auto lfo = [&](int rateP, int hzP, double& ph) {
            static const double len[7] = {4, 2, 1, 0.5, 1.0 / 3, 0.25, 0.125};
            const int r = int(now[size_t(rateP)] + 0.5f);
            const double hz = r >= 7 ? now[size_t(hzP)] : bpm / 60 / len[r];
            ph += hz * 32 / sr; ph -= std::floor(ph);
            return float(std::sin(2 * kPi * ph));
        };
        float mod[4] = {0, 0, 0, 0};                                     // filter, pipe, detune, notch
        mod[std::clamp(int(now[Lfo1Target] + 0.5f), 0, 3)] += lfo(Lfo1Rate, Lfo1Hz, lfoPhase1) * now[Lfo1Depth];
        mod[std::clamp(int(now[Lfo2Target] + 0.5f), 0, 3)] += lfo(Lfo2Rate, Lfo2Hz, lfoPhase2) * now[Lfo2Depth];

        const float glide = now[Glide] < 0.01f ? 1.0f : float(1 - std::exp(-32 / (now[Glide] * now[Glide] * 0.4 * sr)));
        pitch += (float(current) - pitch) * glide;
        const double drop = now[Punch] * 24 * std::exp(-age / 0.028);     // 808 pitch kick, in semitones
        subHz = 440 * std::pow(2.0, (pitch + drop - 69) / 12.0);
        const double hz = subHz * (subHz < 55 ? 2 : 1);                    // upper layer an octave up on very low notes
        const float det = clamp01(now[Detune] + mod[2] * 0.5f);
        for (int i = 0; i < kSaws; ++i) {
            if (rng.uni() < 0.01f) driftTo[i] = rng.bi();
            drift[i] += (driftTo[i] - drift[i]) * 0.01f;
            const double cents = (i - 2) * det * 22 + drift[i] * now[Drift] * 14;
            inc[i] = hz * std::pow(2.0, cents / 1200) / sr;
        }

        static const float damp[3] = {0.45f, 0.16f, 0.85f}, ring[3] = {1.6f, 0.7f, 2.4f};
        const int m = std::clamp(int(now[Material] + 0.5f), 0, 2);
        const double bend = std::pow(2.0, mod[1] * 0.5);
        const double room = 130.0 * std::pow(2.0, -2.2 * now[PipeSize]);
        const double big = (now[PipeMode] < 0.5f ? subHz * (subHz < 40 ? 2 : 1) : room) * bend;
        const double tin = (now[PipeMode] < 0.5f ? big * (2 + std::floor(now[PipeSize] * 3)) : room * 3.17 * bend);
        const float t60 = ring[m] * (0.1f + 1.6f * now[PipeRing] * now[PipeRing]);
        large.tune(big, damp[m] * 0.8f, t60, sr); small.tune(tin, damp[m], t60 * 0.5f, sr);

        const float open = clamp01(now[Cutoff] + mod[0] * 0.35f + (now[VelSens] >= 0.5f ? (vel - 0.75f) * 0.5f : 0.0f));
        const double cut = 110.0 * std::pow(2.0, open * 7.3), q = 0.7 + 7 * now[Reso] * now[Reso];
        lfoNotch = clamp01(0.5f + mod[3] * 0.5f + mod[0] * 0.15f);
        const double notch = 180.0 * std::pow(2.0, 4.5 * lfoNotch);
        static const double vow[5][2] = {{730, 1090}, {530, 1840}, {270, 2290}, {570, 840}, {300, 870}};
        const float vp = clamp01(now[Vowel] + mod[0] * 0.2f) * 3.999f; const int v = int(vp); const float vf = vp - v;
        for (Bank* b : {&pre, &post}) {
            b->lp.set(cut, q, sr); b->n.set(notch, 1.4, sr);
            b->f1.set(vow[v][0] + (vow[v + 1][0] - vow[v][0]) * vf, 7, sr); b->f2.set(vow[v][1] + (vow[v + 1][1] - vow[v][1]) * vf, 9, sr);
        }
        hpL.set(now[Split], sr); hpR.set(now[Split], sr); loftHp.set(150, sr);
    }

    float saw(double& p, double step) {                                  // polyBLEP
        p += step; if (p >= 1) p -= 1;
        double v = 2 * p - 1;
        if (p < step) { const double t = p / step; v -= t + t - t * t - 1; }
        else if (p > 1 - step) { const double t = (p - 1) / step; v -= t * t + t + t + 1; }
        return float(v);
    }
    static float bandOf(pc::Svf& f, float x) { const float before = f.a; f.low(x); return (f.a + before) * 0.5f * f.k; }
    float filters(Bank& b, float x) {
        if (now[Notch] > 0.001f) x -= bandOf(b.n, x) * now[Notch];
        if (now[Formant] > 0.001f) { const float a = bandOf(b.f1, x), c = bandOf(b.f2, x); x = lerp(x, (a + 0.7f * c) * 2.6f, now[Formant]); }
        return b.lp.low(x);
    }
    float distort(float x) {
        const float p = now[Pressure], drive = 1 + 22 * p * p;
        const int c = int(now[Character] + 0.5f);
        if (c == 0) {                                                     // rust: asymmetric tube / tape
            const float y = std::tanh(x * drive * 0.8f + 0.25f) - std::tanh(0.25f);
            return y / std::sqrt(drive) * 1.3f;
        }
        if (c == 1) return std::clamp(1.5f * x * drive - 0.5f * std::pow(std::clamp(x * drive, -1.0f, 1.0f), 3.0f), -0.85f, 0.85f) * (0.9f / std::sqrt(1 + p * 2));
        if (c == 2) {                                                     // scrap: FM, folding, bit crush
            fmPhase += subHz * 3.5 / sr; fmPhase -= std::floor(fmPhase);
            float y = std::sin(x * (1.5f + 9 * p) + float(std::sin(2 * kPi * fmPhase)) * p * 1.6f * std::min(1.0f, std::fabs(x) * 6));
            const float q = std::pow(2.0f, 10 - 6 * p);
            holdPhase += std::min(1.0f, (1 - 0.82f * p) * float(48000.0 / sr));
            if (holdPhase >= 1) { holdPhase -= std::floor(holdPhase); hold = std::round(y * q) / q; }
            return lerp(y, hold, p * 0.7f) * 0.7f;
        }
        const float y = std::tanh(std::tanh(x * drive * 1.8f) * 2.2f);   // phonk
        noiseBp += (y - noiseBp) * float(std::min(0.9, 2 * kPi * 1800 / sr));
        return (y + (y - noiseBp) * 0.9f * p) * 0.5f;
    }

    St tick() {
        const bool drone = now[Style] >= 0.5f;
        age += 1 / sr;
        const double rel = std::max(0.012, 0.012 + 3.0 * now[Release] * now[Release]);
        if (gate) {
            const float peak = drone ? 1.0f : float(std::exp(-std::max(0.0, age - 0.03) / (0.08 + 3.0 * now[Decay] * now[Decay])));
            env += (peak - env) * float(1 / ((drone && age < 0.05 ? 0.006 : 0.0015) * sr));
        } else env -= env * float(1 - std::exp(-4.6 / (rel * sr)));
        pipeEnv += (env - pipeEnv) * float(1 / ((env > pipeEnv ? 0.002 : 0.09) * sr));
        steam *= float(1 - 3.5 / sr);
        if (!gate && env < 1e-5f && pipeEnv < 1e-5f && steam < 1e-4f) { env = pipeEnv = steam = 0; playing = false; }

        // --- sub: one clean oscillator, mono, with optional 2nd and 3rd harmonics
        subPhase += subHz / sr; subPhase -= std::floor(subPhase);
        float s = float(std::sin(2 * kPi * subPhase));
        if (now[SubWave] >= 0.5f) s = float(1 - 4 * std::fabs(std::fmod(subPhase + 0.25, 1.0) - 0.5));
        const float w = now[Warmth];
        const float sub = (s + w * (0.35f * (1 - 2 * s * s) + 0.25f * (4 * s * s * s - 3 * s))) * now[SubLevel] * env * 0.55f / (1 + 0.3f * w);

        // --- upper layers
        float l = 0, r = 0;
        static const float pan[kSaws] = {-0.9f, 0.55f, 0.0f, -0.55f, 0.9f};
        for (int i = 0; i < kSaws; ++i) { const float x = saw(phase[i], inc[i]); l += x * (1 - pan[i] * 0.6f); r += x * (1 + pan[i] * 0.6f); }
        l *= now[Reese] * 0.2f; r *= now[Reese] * 0.2f;

        const float white = rng.bi();
        noiseLp += (white - noiseLp) * float(std::min(0.9, 2 * kPi * 900 / sr));
        const int type = int(now[NoiseType] + 0.5f);
        float noise = 0;
        if (type == 0) { if (rng.uni() < 35.0 / sr) clank = rng.bi(); clank *= float(1 - 60.0 / sr); noise = (white - noiseLp) * std::fabs(clank) * 1.6f + clank * 0.2f * float(std::sin(2 * kPi * subPhase * 17)); }
        else if (type == 1) { rumble += (white - rumble) * float(std::min(0.9, 2 * kPi * 160 / sr)); noise = rumble * 2.5f + noiseLp * 0.25f * float(std::sin(2 * kPi * subPhase * 4)); }
        else noise = (white - noiseLp) * 0.45f;
        noise *= now[Noise] * env;
        const float hammer = now[Punch] * float(std::exp(-age / 0.012)) * (noiseLp * 2 + float(std::sin(2 * kPi * 170 * age))) * (gate || age < 0.08 ? 1.0f : 0.0f);
        const float mid = (l + r) * 0.5f * env + noise + hammer;

        // --- two pipes, excited by the layers and gated by the note
        const float exc = mid * 0.35f + noise * 0.3f + hammer * 0.5f;
        const float big = large.process(exc), tin = small.process(exc);
        const float pl = (big * 0.7f + tin * 0.3f) * now[Pipes] * pipeEnv * 0.6f, pr = (big * 0.55f + tin * 0.5f) * now[Pipes] * pipeEnv * 0.6f;

        const float mono = mid + (pl + pr) * 0.5f, side = (l - r) * 0.5f * env + (pl - pr) * 0.5f;
        float x = mono;
        const bool before = now[FilterPos] < 0.5f;
        if (before) x = filters(pre, x);
        x = distort(x * (0.7f + 0.3f * vel));
        if (!before) x = filters(post, x);
        x *= std::min(1.0f, env * 30 + steam);                           // the drive must not keep ringing after the note
        const float hiss = (white - noiseLp) * steam * 0.16f;

        float ul = hpL.run(x + side * 0.7f + hiss), ur = hpR.run(x - side * 0.7f + hiss);
        // --- concrete loft: short early reflections of the upper band only
        const float send = loftHp.run((ul + ur) * 0.5f);
        early[0].push(send); early[1].push(send);
        static const double tapL[5] = {0.0113, 0.0197, 0.0311, 0.0457, 0.0671}, tapR[5] = {0.0137, 0.0229, 0.0353, 0.0521, 0.0743};
        float el = 0, er = 0;
        for (int i = 0; i < 5; ++i) { const float g = 0.6f - i * 0.09f; el += early[0].tap(tapL[i] * sr) * g * (i & 1 ? -1.0f : 1.0f); er += early[1].tap(tapR[i] * sr) * g * (i & 2 ? -1.0f : 1.0f); }
        ul += el * now[Loft] * 0.9f; ur += er * now[Loft] * 0.9f;

        // --- two-band glue, then the ceiling
        const float subOut = sub;
        auto comp = [&](float& envelope, float level, float threshold) {
            envelope += (level - envelope) * float(1 / ((level > envelope ? 0.004 : 0.12) * sr));
            return envelope > threshold ? std::pow(envelope / threshold, -0.5f) : 1.0f;
        };
        const float gl = comp(compLow, std::fabs(subOut), 0.4f), gh = comp(compHigh, std::max(std::fabs(ul), std::fabs(ur)), 0.35f);
        const float g = now[Volume] * now[Volume] * 2.2f;
        return limiter.process({(subOut * gl + ul * gh * 0.9f) * g, (subOut * gl + ur * gh * 0.9f) * g});
    }
};
}
