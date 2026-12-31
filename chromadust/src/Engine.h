// ChromaDust engine: atmosphere, riser, impact and fills, all procedural and tempo-locked. Plain C++17.
#pragma once
#include "../../polychrome/src/Dsp.h"
#include <memory>

namespace dust {
using pc::St; using pc::kPi; using pc::lerp;

enum Param { AtmType, AtmTone, AtmDensity, Gate, GateDepth, AtmLevel,
             RiseLen, RiseStart, RiseEnd, RiseCut, RisePitch, RiseNoise, RiseLevel,
             HitDecay, HitSub, HitBurst, HitTail, HitLevel,
             FillPattern, FillLen, FillTone, Grime, FillLevel,
             Key, Auto, AutoAtm, AutoRise, AutoHit, AutoFill, Space, Volume, kNumParams };
using Values = std::array<float, kNumParams>;
enum Module { Atmos, Riser, Impact, Fill, kModules };

struct Step { float at, vel; int kind; };             // at: 0..1 of the fill; kind: 0 snare, 1 tom, 2 hat, 3 reverse cymbal
inline const std::array<std::vector<Step>, 9>& fills() {
    static const std::array<std::vector<Step>, 9> f = [] {
        std::array<std::vector<Step>, 9> p;
        for (int i = 0; i < 16; ++i) p[0].push_back({i / 16.0f, 0.35f + 0.65f * i / 15.0f, 0});                  // snare roll
        for (int i = 0; i < 4; ++i) p[1].push_back({i / 8.0f, 0.7f, 0});                                         // accelerating roll
        for (int i = 0; i < 4; ++i) p[1].push_back({0.5f + i / 16.0f, 0.8f, 0});
        for (int i = 0; i < 8; ++i) p[1].push_back({0.75f + i / 32.0f, 0.6f + i * 0.05f, 0});
        p[2] = {{0, 1.0f, 3}};                                                                                   // reverse cymbal
        const int tom[9] = {0, 2, 3, 6, 8, 10, 11, 13, 14};
        for (int i = 0; i < 9; ++i) p[3].push_back({tom[i] / 16.0f, i % 3 == 0 ? 1.0f : 0.7f, 1});               // tom run
        for (int i = 0; i < 12; ++i) p[4].push_back({i / 12.0f, i % 3 == 0 ? 0.95f : 0.55f, 0});                  // triplets
        const int brk[10] = {0, 3, 4, 6, 7, 10, 12, 13, 14, 15};
        for (int i = 0; i < 10; ++i) p[5].push_back({brk[i] / 16.0f, i % 2 ? 0.55f : 0.9f, brk[i] % 4 == 3 ? 2 : 0}); // broken beat
        p[6] = {{0, 0.7f, 3}};
        for (int i = 8; i < 16; ++i) p[6].push_back({i / 16.0f, 0.4f + (i - 8) * 0.085f, 0});                     // cymbal into roll
        for (int i = 0; i < 24; ++i) p[7].push_back({i / 24.0f, i % 6 == 0 ? 0.9f : 0.3f + 0.3f * ((i * 7) % 3) / 2.0f, 2}); // hat storm
        const float stut[11] = {0, .125f, .25f, .3125f, .375f, .5f, .625f, .6875f, .71875f, .75f, .875f};
        for (int i = 0; i < 11; ++i) p[8].push_back({stut[i], i % 4 == 0 ? 1.0f : 0.65f, i % 5 == 3 ? 1 : 0});    // stutter
        return p;
    }();
    return f;
}

class Engine {
public:
    void prepare(double rate) {
        sr = rate; reverb.prepare(sr); limiter.prepare(sr); rng = pc::Rng();
        atm = Atm(); rise = Rise(); hit = Hit(); for (auto& d : drums) d = Drum(); fill = Run(); held = -1; quiet = 0; asleep = false;
        lastBar = -1000; crushHold = {}; crushPhase = 0; dc = {}; now = target;
    }
    double rate() const { return sr; }
    int latency() const { return limiter.latency(); }
    bool sleeping() const { return asleep; }
    void set(const Values& v) { target = v; }
    // what the window shows
    float atmosGlow() const { return atm.gain * atm.gateNow; }
    float riserProgress() const { return rise.on ? float(rise.done / rise.length) : -1.0f; }
    int impacts() const { return hitCount; }
    int fillHits() const { return drumCount; }

    void start(Module m, int semitone = 0) {
        asleep = false; quiet = 0;
        const int key = (int(target[Key] + 0.5f) + semitone) % 12;
        if (m == Atmos) { atm.on = true; atm.key = key; }
        if (m == Riser) { rise = Rise(); rise.on = true; rise.key = key; rise.length = barsOf(int(target[RiseLen] + 0.5f)) * 4; }
        if (m == Impact) { hit = Hit(); hit.on = true; hit.hz = 32.703 * std::pow(2.0, key / 12.0); if (hit.hz < 40) hit.hz *= 2; ++hitCount; }
        if (m == Fill) { fill = Run(); fill.on = true; fill.pattern = std::clamp(int(target[FillPattern] + 0.5f), 0, 8); fill.length = target[FillLen] >= 0.5f ? 4.0 : 2.0; }
    }
    void stop(Module m) { if (m == Atmos) atm.on = false; if (m == Riser) rise.on = false; if (m == Fill) fill.on = false; }
    void stopAll() { atm.on = rise.on = fill.on = false; held = -1; }
    // FL Studio octaves: C3 = 36 atmosphere (held), C4 riser, C5 impact, C6 fill (note picks the pattern)
    void noteOn(int note) {
        if (note >= 36 && note < 48) { held = note; start(Atmos, note - 36); }
        else if (note >= 48 && note < 60) start(Riser, note - 48);
        else if (note >= 60 && note < 72) start(Impact, note - 60);
        else if (note >= 72 && note < 84) { start(Fill); if (note > 72) fill.pattern = std::min(8, note - 72); }
    }
    void noteOff(int note) { if (note == held) { held = -1; atm.on = false; } }

    static int barsOf(int choice) { static const int b[5] = {1, 2, 4, 8, 16}; return b[std::clamp(choice, 0, 4)]; }

    // ppq < 0 when the transport is stopped
    void process(float* left, float* right, int n, double bpm, double ppq) {
        bpm = bpm > 20 ? bpm : 120;
        const double perSample = bpm / (60 * sr);
        for (int i = 0; i < kNumParams; ++i) now[size_t(i)] = target[size_t(i)];
        arrange(n, perSample, ppq);
        if (asleep) { std::fill(left, left + n, 0.0f); std::fill(right, right + n, 0.0f); return; }
        if (ppq >= 0) beat = ppq;
        float loudest = 0;
        for (int i = 0; i < n; ++i) {
            const St a = atmos(), r = riser(perSample), h = impact(), f = fills_(perSample);
            beat += perSample;
            St x {a.l + r.l + h.l + f.l, a.r + r.r + h.r + f.r};
            const St wet = reverb.process(x, 0.75f, 0.8f + 4.5f * now[Space], 0.3f);
            const float m = 0.9f * now[Space];
            x.l += wet.l * m; x.r += wet.r * m;
            // remove offsets, then the safety limiter
            dc.l += (x.l - dc.l) * float(20.0 / sr); dc.r += (x.r - dc.r) * float(20.0 / sr);
            const float g = now[Volume] * now[Volume] * 1.6f;
            const St out = limiter.process({(x.l - dc.l) * g, (x.r - dc.r) * g});
            left[i] = out.l; right[i] = out.r;
            loudest = std::max({loudest, std::fabs(out.l), std::fabs(out.r)});
        }
        const bool busy = atm.on || rise.on || hit.on || fill.on;
        quiet = loudest < 3.2e-5f && !busy ? quiet + n : 0;
        if (quiet > 3 * sr) { asleep = true; reverb.prepare(sr); }
    }

private:
    struct Atm { bool on = false; int key = 0; float gain = 0, gateNow = 1, pop = 0, popPan = 0, lp = 0, lp2 = 0, wind = 0.5f, windTo = 0.5f; double p[4]{}; pc::Svf l, r; };
    struct Rise { bool on = false; int key = 0; double done = 0, length = 4, pulse = 0, p[3]{}; float gain = 0; pc::Svf l, r; };
    struct Hit { bool on = false; double hz = 55, t = 0, ph = 0, metal[5]{}; float lpl = 0, lpr = 0; };
    struct Drum { bool on = false; int kind = 0; double t = 0, len = 0.2, ph = 0; float vel = 0, pan = 0; pc::Svf f; };
    struct Run { bool on = false; int pattern = 0; double done = 0, length = 4; size_t next = 0; };

    double sr = 48000, beat = 0, crushPhase = 0; long lastBar = -1000; int held = -1, hitCount = 0, drumCount = 0; double quiet = 0; bool asleep = false;
    Values target{}, now{};
    Atm atm; Rise rise; Hit hit; std::array<Drum, 8> drums; Run fill; St crushHold, dc;
    pc::Rng rng; pc::Reverb reverb; pc::Limiter limiter;

    // Auto-arrange: riser and fill lead into every 4th / 8th / 16th bar, the impact lands on it.
    void arrange(int n, double perSample, double ppq) {
        const int mode = int(now[Auto] + 0.5f);
        if (mode == 0 || ppq < 0) { if (autoRunning) { autoRunning = false; stopAll(); } lastBar = -1000; return; }
        const double end = ppq + n * perSample;
        if (now[AutoAtm] >= 0.5f && !atm.on) start(Atmos);
        if (now[AutoAtm] < 0.5f && autoRunning && held < 0) atm.on = false;
        autoRunning = true;
        const int period = barsOf(mode + 1) * 4;                          // beats: 4, 8, 16 bars
        auto crosses = [&](double at) { const double k = std::ceil((ppq - at) / period - 1e-9); return at + k * period < end - 1e-9; };
        const double riseBeats = std::min(period, barsOf(int(now[RiseLen] + 0.5f)) * 4), fillBeats = now[FillLen] >= 0.5f ? 4.0 : 2.0;
        if (now[AutoRise] >= 0.5f && crosses(period - riseBeats)) start(Riser);
        if (now[AutoFill] >= 0.5f && crosses(period - fillBeats)) start(Fill);
        if (now[AutoHit] >= 0.5f && crosses(0) && ppq > 0.01) start(Impact);
    }
    bool autoRunning = false;

    double noteHz(int key, int octave) const { return 16.3516 * std::pow(2.0, octave + key / 12.0); }
    float saw(double& phase, double hz) {                                 // polyBLEP saw
        const double inc = hz / sr; phase += inc; if (phase >= 1) phase -= 1;
        double v = 2 * phase - 1;
        if (phase < inc) { const double t = phase / inc; v -= t + t - t * t - 1; }
        else if (phase > 1 - inc) { const double t = (phase - 1) / inc; v -= t * t + t + t + 1; }
        return float(v);
    }
    float gate() const {
        const int mode = int(now[Gate] + 0.5f);
        if (mode == 0) return 1;
        static const double len[6] = {0, 0.5, 0.25, 1.0 / 3, 1.0 / 6, 1.0};
        const double f = beat / len[mode] - std::floor(beat / len[mode]);
        const float shape = mode == 5 ? float(std::pow(f, 1.6))                                  // sidechain pump
                                      : float(f < 0.55 ? 1.0 : 0.0);
        return lerp(1.0f, shape, now[GateDepth]);
    }

    St atmos() {
        atm.gain += ((atm.on ? 1.0f : 0.0f) - atm.gain) * float((atm.on ? 6.0 : 3.0) / sr);
        if (atm.gain < 1e-4f && !atm.on) { atm.gain = 0; return {}; }
        atm.gateNow += (gate() - atm.gateNow) * float(400.0 / sr);
        const float tone = now[AtmTone], dens = now[AtmDensity], nl = rng.bi(), nr = rng.bi();
        const int type = int(now[AtmType] + 0.5f);
        St out;
        if (type == 0) {                                                  // electric crackle
            if (rng.uni() < (4 + 220 * dens * dens) / sr) { atm.pop = 0.4f + 0.6f * rng.uni(); atm.popPan = rng.uni(); }
            atm.pop *= float(1 - 900.0 / sr);
            atm.l.set(900 + 9000 * tone, 1.4, sr); atm.r.set(1100 + 8500 * tone, 1.4, sr);
            out = {atm.l.low(nl) * (0.05f + atm.pop * (1 - atm.popPan)), atm.r.low(nr) * (0.05f + atm.pop * atm.popPan)};
        } else if (type == 1) {                                           // plasma hum
            const double f = noteHz(atm.key, 2);
            const float buzz = saw(atm.p[0], f) + saw(atm.p[1], f * 1.007) + 0.6f * saw(atm.p[2], f * 2.003);
            atm.p[3] += (2 + 9 * dens) / sr; if (atm.p[3] >= 1) atm.p[3] -= 1;
            const double cut = 200 + 3500 * tone * (0.7 + 0.3 * std::sin(2 * kPi * atm.p[3]));
            atm.l.set(cut, 4, sr); atm.r.set(cut * 1.06, 4, sr);
            const float fizz = rng.uni() < dens * 0.02f ? nl : 0.0f;
            out = {atm.l.low(buzz * 0.22f + fizz), atm.r.low(buzz * 0.22f - fizz)};
        } else if (type == 2) {                                           // low drone
            const double f = noteHz(atm.key, 1);
            const float s = float(std::sin(2 * kPi * atm.p[3])); atm.p[3] += f / sr; if (atm.p[3] >= 1) atm.p[3] -= 1;
            const float x = saw(atm.p[0], f * 2 * (1 - 0.006 * dens)), y = saw(atm.p[1], f * 2 * (1 + 0.006 * dens)), z = saw(atm.p[2], f * 3.0);
            atm.l.set(90 + 1600 * tone * tone, 1.1, sr); atm.r.set(95 + 1650 * tone * tone, 1.1, sr);
            out = {s * 0.4f + atm.l.low((x + z * 0.4f) * 0.35f), s * 0.4f + atm.r.low((y + z * 0.4f) * 0.35f)};
        } else if (type == 3) {                                           // resonant wind
            if (rng.uni() < 2.0 / sr) atm.windTo = rng.uni();
            atm.wind += (atm.windTo - atm.wind) * float(1.5 / sr);
            const double cut = 180 + 5000 * tone * (0.3 + atm.wind);
            atm.l.set(cut, 2 + 9 * dens, sr); atm.r.set(cut * 1.23, 2 + 9 * dens, sr);
            out = {atm.l.low(nl) * 0.14f, atm.r.low(nr) * 0.14f};
        } else {                                                          // vinyl sand
            atm.lp += (nl - atm.lp) * (0.1f + 0.6f * tone); atm.lp2 += (nr - atm.lp2) * (0.1f + 0.6f * tone);
            const float tick = rng.uni() < (2 + 60 * dens) / sr ? rng.bi() * 0.9f : 0.0f;
            out = {(nl - atm.lp) * 0.09f + atm.lp * 0.06f + tick, (nr - atm.lp2) * 0.09f + atm.lp2 * 0.06f + tick * 0.7f};
        }
        const float g = atm.gain * atm.gateNow * now[AtmLevel];
        return {out.l * g, out.r * g};
    }

    St riser(double perSample) {
        const double cutBeats[4] = {0, 0.25, 0.5, 1.0};
        const double drop = cutBeats[std::clamp(int(now[RiseCut] + 0.5f), 0, 3)];
        const bool sounding = rise.on && rise.done < rise.length - drop;
        rise.gain += ((sounding ? 1.0f : 0.0f) - rise.gain) * float(900.0 / sr);
        if (!rise.on && rise.gain < 1e-4f) { rise.gain = 0; return {}; }
        const float t = float(std::min(1.0, rise.done / std::max(0.25, rise.length - drop)));
        const float p = lerp(now[RiseStart], now[RiseEnd], t);
        rise.done += perSample; if (rise.done >= rise.length) rise.on = false;
        rise.pulse += perSample * (1 + std::floor(p * p * 8)); // tremolo speeds up: 1/4 towards 1/32 and beyond
        const float trem = 1 - 0.55f * p * float(0.5 + 0.5 * std::cos(2 * kPi * rise.pulse));
        const double f = noteHz(rise.key, 3) * std::pow(2.0, p * p * now[RisePitch] * 3);
        const float tone = saw(rise.p[0], f) + saw(rise.p[1], f * (1.005 + 0.02 * p)) + saw(rise.p[2], f * (0.995 - 0.02 * p));
        const double cut = 150 * std::pow(2.0, 7.0 * p);
        rise.l.set(cut, 1 + 4 * p, sr); rise.r.set(cut * 1.09, 1 + 4 * p, sr);
        const float nm = now[RiseNoise], a = (0.08f + 0.92f * p * p) * trem * rise.gain * now[RiseLevel];
        return {rise.l.low(rng.bi() * 0.5f * nm + tone * 0.2f * (1 - nm)) * a, rise.r.low(rng.bi() * 0.5f * nm + tone * 0.2f * (1 - nm)) * a};
    }

    St impact() {
        if (!hit.on) return {};
        const float t = float(hit.t); hit.t += 1.0 / sr;
        const float decay = now[HitDecay];
        if (t > decay * 1.6f) { hit.on = false; return {}; }
        const float env = std::exp(-t * 4.0f / decay);
        hit.ph += hit.hz * (1 + 5 * std::exp(-t * 22.0f)) / sr; if (hit.ph >= 1) hit.ph -= 1;
        const float sub = std::tanh(1.8f * float(std::sin(2 * kPi * hit.ph))) * env * std::min(1.0f, t * 900) * now[HitSub];
        const float burstEnv = std::exp(-t * 14.0f) + 0.12f * std::exp(-t * 3.0f);
        hit.lpl += (rng.bi() - hit.lpl) * 0.55f; hit.lpr += (rng.bi() - hit.lpr) * 0.55f;
        const float zap = rng.uni() < 0.004f ? 2.5f : 1.0f;
        const float bl = hit.lpl * burstEnv * zap * now[HitBurst], br = hit.lpr * burstEnv * zap * now[HitBurst];
        static const double ratio[5] = {8, 12, 19.02, 24, 30.3};        // fifths and octaves of the key, slightly metallic
        float ml = 0, mr = 0;
        for (int k = 0; k < 5; ++k) {
            hit.metal[k] += hit.hz * ratio[k] / sr; if (hit.metal[k] >= 1) hit.metal[k] -= 1;
            const float s = float(std::sin(2 * kPi * hit.metal[k])) * std::exp(-t * (2.5f + k) * 2 / decay) / (1.5f + k);
            (k & 1 ? mr : ml) += s; (k & 1 ? ml : mr) += s * 0.4f;
        }
        const float tail = now[HitTail] * 0.35f * std::min(1.0f, t * 300), g = now[HitLevel] * std::min(1.0f, (decay * 1.6f - t) * 40);
        return {(sub * 0.75f + bl * 0.6f + ml * tail) * g, (sub * 0.75f + br * 0.6f + mr * tail) * g};
    }

    void strike(const Step& s, double fillBeats, double perSample) {
        Drum* d = &drums[0];
        for (auto& x : drums) if (!x.on) { d = &x; break; } else if (x.t / x.len > d->t / d->len) d = &x;
        *d = Drum(); d->on = true; d->kind = s.kind; d->vel = s.vel; d->pan = rng.bi() * (s.kind == 2 ? 0.6f : 0.2f);
        const double secondsPerBeat = 1.0 / (perSample * sr);
        d->len = s.kind == 3 ? std::max(0.1, (1.0 - s.at) * fillBeats * secondsPerBeat * (s.vel < 0.9f ? 0.5 : 1.0)) : s.kind == 2 ? 0.07 : s.kind == 1 ? 0.3 : 0.18;
        ++drumCount;
    }
    St fills_(double perSample) {
        if (fill.on) {
            const auto& steps = fills()[size_t(fill.pattern)];
            while (fill.next < steps.size() && fill.done >= steps[fill.next].at * fill.length - 1e-9) strike(steps[fill.next++], fill.length, perSample);
            fill.done += perSample; if (fill.done >= fill.length) fill.on = false;
        }
        St sum; bool any = false;
        const float tone = now[FillTone], grime = now[Grime];
        for (auto& d : drums) if (d.on) {
            any = true;
            const float t = float(d.t), u = float(d.t / d.len); d.t += 1.0 / sr;
            if (u >= 1) { d.on = false; continue; }
            float x = 0;
            if (d.kind == 0) { d.f.set(1500 + 7000 * tone, 1.2, sr); d.ph += 190.0 / sr; x = d.f.low(rng.bi()) * std::exp(-t * 26) * 0.9f + float(std::sin(2 * kPi * d.ph)) * std::exp(-t * 35) * 0.5f; }
            if (d.kind == 1) { d.ph += (110 + 90 * d.vel + 100 * std::exp(-t * 30)) / sr; d.f.set(600 + 3000 * tone, 0.8, sr); x = float(std::sin(2 * kPi * d.ph)) * std::exp(-t * 14) * 0.8f + d.f.low(rng.bi()) * std::exp(-t * 60) * 0.3f; }
            if (d.kind == 2) { d.f.set(5000 + 9000 * tone, 0.9, sr); const float nz = rng.bi(); x = (nz - d.f.low(nz)) * std::exp(-t * 70) * 0.5f; }
            if (d.kind == 3) { d.f.set(700 + (3000 + 9000 * tone) * u * u, 0.8, sr); const float nz = rng.bi(); x = d.f.low(nz) * u * u * u * std::min(1.0f, (1 - u) * 60) * 0.8f; }
            x *= d.vel * std::min(1.0f, t * 2000);
            sum.l += x * (1 - d.pan); sum.r += x * (1 + d.pan);
        }
        if (!any) return {};
        if (grime > 0.01f) {                                              // drive, sample-rate and bit reduction
            const float drive = 1 + 6 * grime * grime;
            sum.l = std::tanh(sum.l * drive) / std::sqrt(drive); sum.r = std::tanh(sum.r * drive) / std::sqrt(drive);
            crushPhase += std::min(1.0, 48000.0 * std::pow(0.09, double(grime)) / sr);
            if (crushPhase >= 1) { crushPhase -= std::floor(crushPhase); const float q = std::pow(2.0f, 11.0f - 8.0f * grime); crushHold = {std::round(sum.l * q) / q, std::round(sum.r * q) / q}; }
            sum = {lerp(sum.l, crushHold.l, grime), lerp(sum.r, crushHold.r, grime)};
        }
        return {sum.l * now[FillLevel] * 0.8f, sum.r * now[FillLevel] * 0.8f};
    }
};

// HQ renders at twice the rate and decimates.
class Unit {
public:
    Engine engine;
    void prepare(double rate, bool highQuality) { hq = highQuality; engine.prepare(rate * (hq ? 2 : 1)); decL.clear(); decR.clear(); }
    int latency() const { return hq ? engine.latency() / 2 + pc::Decimator::kTaps / 4 : engine.latency(); }
    void process(float* left, float* right, int n, double bpm, double ppq) {
        if (!hq) { engine.process(left, right, n, bpm, ppq); return; }
        float a[512], b[512];
        for (int done = 0; done < n;) {
            const int m = std::min(256, n - done);
            engine.process(a, b, m * 2, bpm, ppq < 0 ? ppq : ppq + done * bpm / (60 * engine.rate() / 2));
            for (int i = 0; i < m; ++i) {
                left[done + i] = std::clamp(decL.process(a[2 * i], a[2 * i + 1]), -pc::Limiter::kCeiling, pc::Limiter::kCeiling);
                right[done + i] = std::clamp(decR.process(b[2 * i], b[2 * i + 1]), -pc::Limiter::kCeiling, pc::Limiter::kCeiling);
            }
            done += m;
        }
    }
private:
    bool hq = false; pc::Decimator decL, decR;
};

struct Clip { std::vector<float> l, r; };
// One module rendered on its own, for dragging into the playlist. Riser and fill are exactly their musical length.
inline Clip renderClip(const Values& values, Module m, double bpm, double sr) {
    auto unit = std::make_unique<Unit>();
    Values v = values; v[Auto] = 0;
    unit->engine.set(v); unit->prepare(sr, true);
    const double beats = m == Riser ? Engine::barsOf(int(v[RiseLen] + 0.5f)) * 4 : m == Fill ? (v[FillLen] >= 0.5f ? 4 : 2) : 0;
    const double seconds = beats > 0 ? beats * 60 / bpm : v[HitDecay] * 1.6 + 1.0 + 3.0 * v[Space];
    const int length = int(std::llround(seconds * sr)), skip = unit->latency();
    Clip c; c.l.assign(size_t(length + skip + 512), 0); c.r = c.l;
    unit->engine.start(m);
    for (int done = 0; done < length + skip; done += 512) unit->process(c.l.data() + done, c.r.data() + done, std::min(512, int(c.l.size()) - done), bpm, -1);
    c.l.erase(c.l.begin(), c.l.begin() + skip); c.r.erase(c.r.begin(), c.r.begin() + skip);
    c.l.resize(size_t(length)); c.r.resize(size_t(length));
    for (int i = 0; i < std::min(length, 256); ++i) { const float g = i / 256.0f; c.l[size_t(length - 1 - i)] *= g; c.r[size_t(length - 1 - i)] *= g; }
    return c;
}
}
