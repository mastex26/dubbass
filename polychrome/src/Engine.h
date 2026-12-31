// PolyChrome 2000 engine: two-layer voices, arpeggiator/gate, effect chain. Plain C++17.
#pragma once
#include "Dsp.h"
#include <memory>

namespace pc {
enum Param { Wave, Unison, Detune, Spread, OscLevel, ResoLevel, AirLevel, MorphX, MorphY, Drift, Punch, Tail, Crystal,
             Retro, Laser, Mono, Glide, ArpMode, ArpRate, Gate, FxType, Chorus, Delay, Reverberation, Maximizer, Volume, kNumParams };
struct Info { const char* id; const char* name; float lo, hi, def, step; const char* choices; };   // choices: "A|B|C"
inline const std::array<Info, kNumParams>& params() {
    static const std::array<Info, kNumParams> p {{
        {"wave", "Волна", 0, 5, 3, 0.01f, nullptr}, {"unison", "Унисон", 1, 8, 5, 1, nullptr}, {"detune", "Detune", 0, 1, 0.3f, 0.01f, nullptr},
        {"spread", "Stereo", 0, 1, 0.7f, 0.01f, nullptr}, {"osc", "Слой 1", 0, 1, 0.8f, 0.01f, nullptr}, {"reso", "Резонатор", 0, 1, 0.35f, 0.01f, nullptr},
        {"air", "Воздух", 0, 1, 0.1f, 0.01f, nullptr}, {"x", "Пластик - Металл", 0, 1, 0.35f, 0.001f, nullptr}, {"y", "Сухо - Широко", 0, 1, 0.35f, 0.001f, nullptr},
        {"drift", "Авто-дрейф", 0, 1, 0, 1, "Off|On"}, {"punch", "Punch / Attack", 0, 1, 0.75f, 0.01f, nullptr}, {"tail", "Tail / Release", 0, 1, 0.45f, 0.01f, nullptr},
        {"crystal", "Crystal / Filter", 0, 1, 0.7f, 0.01f, nullptr}, {"retro", "Характер", 0, 1, 0, 1, "Hi-Fi CD|Retro Bit"}, {"laser", "Дрейф лазера", 0, 1, 0.2f, 0.01f, nullptr},
        {"mono", "Режим", 0, 1, 0, 1, "Poly|Mono Legato"}, {"glide", "Glide", 0, 1, 0.2f, 0.01f, nullptr}, {"arp", "Арп", 0, 4, 0, 1, "Off|Up|Down|Up-Down|Chord Gate"},
        {"rate", "Скорость", 0, 2, 1, 1, "1/8|1/16|1/32"}, {"gate", "Gate", 0.1f, 1, 0.6f, 0.01f, nullptr}, {"fxtype", "Модуляция", 0, 1, 0, 1, "Chorus|Flanger"},
        {"chorus", "Chorus/Flg", 0, 1, 0.3f, 0.01f, nullptr}, {"delay", "Ping-Pong", 0, 1, 0.2f, 0.01f, nullptr}, {"reverb", "Plate", 0, 1, 0.25f, 0.01f, nullptr},
        {"maxim", "Maximizer", 0, 1, 0.3f, 0.01f, nullptr}, {"volume", "Громкость", 0, 1, 0.75f, 0.01f, nullptr}}};
    return p;
}
using Values = std::array<float, kNumParams>;
inline Values defaults() { Values v{}; for (int i = 0; i < kNumParams; ++i) v[size_t(i)] = params()[size_t(i)].def; return v; }

struct Voice {
    static constexpr int kUni = 8;
    int note = -1; float vel = 0, env = 0, transient = 0, excite = 0, pitch = 60, airLp = 0; bool held = false, decaying = false;
    uint64_t age = 0; double phase[kUni]{}, inc[kUni]{}; int mip[kUni]{}; float gl[kUni]{}, gr[kUni]{}; int uni = 1;
    float drift = 0, driftTarget = 0; Resonator reso; Svf fl, fr, airF; Rng rng;
    bool active() const { return note >= 0; }
};

class Engine {
public:
    static constexpr int kVoices = 16, kBlock = 32;
    void prepare(double rate) {
        sr = rate; Tables::get();
        for (int i = 0; i < kVoices; ++i) { voices[size_t(i)] = Voice(); voices[size_t(i)].rng.s += uint32_t(i) * 7919u; voices[size_t(i)].reso.prepare(sr); }
        chL.size(int(sr * 0.05)); chR.size(int(sr * 0.05)); dlL.size(int(sr * 2.1)); dlR.size(int(sr * 2.1));
        reverb.prepare(sr); limiter.prepare(sr);
        now = target; delaySamples = sr * 0.3; dampL = dampR = holdL = holdR = holdPhase = 0; lfo = driftPhase = 0; counter = 0;
        numHeld = numStack = 0; beat = 0; lastStep = -1; sustain = false; wasArp = arpOn(); quiet = 0; asleep = false;
    }
    int latency() const { return limiter.latency(); }
    double rate() const { return sr; }
    bool sleeping() const { return asleep; }
    void set(const Values& v) { target = v; }
    void setWheel(float w) { wheel = w; }
    void setBend(float semis) { bend = semis; }
    float morphX() const { return curX; }
    float morphY() const { return curY; }
    int activeVoices() const { int n = 0; for (auto& v : voices) n += v.active(); return n; }

    void noteOn(int note, float velocity) {
        syncMode(); asleep = false; quiet = 0;
        removeKey(note);
        if (numHeld < int(keys.size())) keys[size_t(numHeld++)] = {note, velocity, true};
        if (arpOn()) { if (numHeld == 1) { beat = hostSync ? beat : 0; lastStep = -1; } return; }
        start(note, velocity);
    }
    void noteOff(int note) {
        for (int i = 0; i < numHeld; ++i) if (keys[size_t(i)].note == note) keys[size_t(i)].down = false;
        if (!sustain) release(note);
    }
    void setSustain(bool on) {
        sustain = on;
        if (!on) for (int i = numHeld - 1; i >= 0; --i) if (!keys[size_t(i)].down) release(keys[size_t(i)].note);
    }
    void allOff() { numHeld = numStack = 0; sustain = false; for (auto& v : voices) v.held = false; }

    // ppq < 0: host transport stopped, the arpeggiator runs on its own clock.
    void process(float* left, float* right, int n, double bpm, double ppq) {
        bpm = bpm > 20 ? bpm : 120; hostSync = ppq >= 0; if (hostSync) beat = ppq;
        syncMode();
        const bool arp = wasArp;
        if (asleep) { std::fill(left, left + n, 0.0f); std::fill(right, right + n, 0.0f); beat += n * bpm / (60 * sr); return; }
        float loudest = 0;
        for (int i = 0; i < n; ++i) {
            if (counter == 0) control();
            if (arp) stepArp(bpm);
            beat += bpm / (60 * sr);
            St dry, send;
            for (auto& v : voices) if (v.active()) { const St s = render(v); dry.l += s.l; dry.r += s.r; }
            const St out = effects(dry, bpm);
            left[i] = out.l; right[i] = out.r;
            loudest = std::max({loudest, std::fabs(out.l), std::fabs(out.r)});
            if (++counter == kBlock) counter = 0;
        }
        // smart sleep: three seconds below -90 dBFS with nothing playing
        quiet = loudest < 3.2e-5f && numHeld == 0 && activeVoices() == 0 ? quiet + n : 0;
        if (quiet > 3 * sr) { asleep = true; reverb.prepare(sr); dlL.clear(); dlR.clear(); chL.clear(); chR.clear(); }
    }

private:
    struct Key { int note; float vel; bool down; };
    double sr = 48000, beat = 0, delaySamples = 14400, lfo = 0, driftPhase = 0, holdPhase = 0;
    Values target = defaults(), now = defaults();
    std::array<Voice, kVoices> voices; std::array<Key, 64> keys{}; int numHeld = 0, counter = 0;
    std::array<int, 64> stack{}; int numStack = 0;
    Line chL, chR, dlL, dlR; Reverb reverb; Limiter limiter; float dampL = 0, dampR = 0, holdL = 0, holdR = 0;
    float wheel = 0, bend = 0, curX = 0.35f, curY = 0.35f, attackCoef = 0.1f, decayCoef = 0.001f, releaseCoef = 0.001f, sustainLevel = 1, glideCoef = 1;
    bool sustain = false, hostSync = false, wasArp = false, asleep = false; double quiet = 0; long lastStep = -1; uint64_t clock = 0;

    bool arpOn() const { return target[ArpMode] >= 0.5f; }
    void syncMode() {
        if (arpOn() == wasArp) return;
        wasArp = arpOn(); for (auto& v : voices) v.held = false; numStack = 0; lastStep = -1;
    }
    float coef(double seconds) const { return float(1 - std::exp(-1.0 / (std::max(0.0005, seconds) * sr))); }

    void removeKey(int note) {
        for (int i = 0; i < numHeld; ++i) if (keys[size_t(i)].note == note) { for (int j = i; j < numHeld - 1; ++j) keys[size_t(j)] = keys[size_t(j + 1)]; --numHeld; return; }
    }
    void release(int note) {
        removeKey(note);
        if (arpOn()) return;
        if (target[Mono] >= 0.5f) {
            Voice& v = voices[0];
            for (int i = 0; i < numStack; ++i) if (stack[size_t(i)] == note) { for (int j = i; j < numStack - 1; ++j) stack[size_t(j)] = stack[size_t(j + 1)]; --numStack; break; }
            if (v.active() && v.note == note) { if (numStack > 0) v.note = stack[size_t(numStack - 1)]; else v.held = false; }
            return;
        }
        for (auto& v : voices) if (v.note == note) v.held = false;
    }
    // same note first, then a free voice, then the quietest released one, then the oldest
    Voice& pick(int note) {
        for (auto& v : voices) if (v.note == note) return v;
        for (auto& v : voices) if (!v.active()) return v;
        Voice* best = nullptr;
        for (auto& v : voices) if (!v.held && (!best || v.env < best->env)) best = &v;
        if (best) return *best;
        best = &voices[0]; for (auto& v : voices) if (v.age < best->age) best = &v;
        return *best;
    }
    void start(int note, float velocity) {
        const bool mono = target[Mono] >= 0.5f;
        Voice& v = mono ? voices[0] : pick(note);
        if (mono) {
            const bool legato = v.active() && v.held;
            if (numStack == int(stack.size())) numStack = 0;
            stack[size_t(numStack++)] = note;
            if (legato) { v.note = note; v.age = ++clock; return; }
            numStack = 1; stack[0] = note;
        }
        const bool fresh = !v.active() || v.env < 0.001f;
        if (fresh) { v.env = 0; v.reso.clear(); v.fl = Svf(); v.fr = Svf(); v.airLp = 0; for (int i = 0; i < Voice::kUni; ++i) v.phase[i] = i == 0 ? 0.0 : double(v.rng.uni()); }
        if (!mono || fresh) v.pitch = float(note);
        v.note = note; v.vel = velocity; v.held = true; v.decaying = false; v.age = ++clock; v.transient = 1; v.excite = 1;
        update(v);
    }

    void stepArp(double bpm) {
        static const double len[3] = {0.5, 0.25, 0.125};
        const double step = len[std::clamp(int(target[ArpRate] + 0.5f), 0, 2)];
        (void) bpm;
        const double pos = beat / step; const long idx = long(std::floor(pos + 1.0e-9)); const double frac = pos - idx;
        if (idx != lastStep) {
            lastStep = idx;
            for (auto& v : voices) v.held = false;
            if (numHeld == 0) return;
            std::array<Key, 64> s{}; std::copy(keys.begin(), keys.begin() + numHeld, s.begin());
            std::sort(s.begin(), s.begin() + numHeld, [](const Key& a, const Key& b) { return a.note < b.note; });
            const int mode = int(target[ArpMode] + 0.5f);
            if (mode == 4) { for (int i = 0; i < std::min(numHeld, int(kVoices)); ++i) start(s[size_t(i)].note, s[size_t(i)].vel); return; }
            const long cycle = mode == 3 ? std::max(1, 2 * numHeld - 2) : numHeld;
            long k = ((idx % cycle) + cycle) % cycle;
            if (mode == 2) k = numHeld - 1 - k; else if (mode == 3 && k >= numHeld) k = cycle - k;
            start(s[size_t(k)].note, s[size_t(k)].vel);
        } else if (frac > std::min(0.97, double(target[Gate]))) for (auto& v : voices) v.held = false;
    }

    void control() {
        for (int i = 0; i < kNumParams; ++i) {
            const bool stepped = params()[size_t(i)].choices != nullptr || i == Unison;
            now[size_t(i)] = stepped ? target[size_t(i)] : now[size_t(i)] + (target[size_t(i)] - now[size_t(i)]) * 0.12f;
        }
        driftPhase += kBlock / sr;
        const float d = now[Drift] >= 0.5f ? 1.0f : 0.0f;
        curX = clamp01(now[MorphX] + wheel * (1 - now[MorphX]) + d * float(0.28 * std::sin(2 * kPi * 0.071 * driftPhase) + 0.08 * std::sin(2 * kPi * 0.19 * driftPhase)));
        curY = clamp01(now[MorphY] + d * float(0.28 * std::sin(2 * kPi * 0.053 * driftPhase + 1.7) + 0.08 * std::sin(2 * kPi * 0.14 * driftPhase)));
        const float punch = now[Punch], tail = now[Tail];
        attackCoef = coef((0.0008 + 1.2 * std::pow(1 - punch, 3.0f)) / 2.5);
        decayCoef = coef((0.12 + 2.5 * tail * tail) / 3);
        releaseCoef = coef(0.015 * std::pow(400.0, double(tail)) / 5);
        sustainLevel = 0.08f + 0.92f * clamp01(tail * 2);
        glideCoef = now[Glide] < 0.01f ? 1.0f : float(1 - std::exp(-kBlock / (now[Glide] * now[Glide] * 0.5 * sr)));
        for (auto& v : voices) if (v.active()) update(v);
    }

    void update(Voice& v) {
        const Tables& t = Tables::get(); (void) t;
        v.pitch += (float(v.note) - v.pitch) * (now[Mono] >= 0.5f ? glideCoef : 1.0f);
        if (v.rng.uni() < 0.02f) v.driftTarget = v.rng.bi();
        v.drift += (v.driftTarget - v.drift) * 0.01f;
        const double hz = 440.0 * std::pow(2.0, (v.pitch + bend + v.drift * now[Laser] * 0.12f - 69) / 12.0);
        const int busy = activeVoices();
        const int want = std::clamp(int(now[Unison] + 0.5f), 1, int(Voice::kUni));
        v.uni = busy > 12 ? std::min(want, 3) : busy > 8 ? std::min(want, 5) : want;           // CPU saver
        const float width = now[Spread] * lerp(0.55f, 1.0f, curY), gain = 1.0f / std::sqrt(float(v.uni));
        for (int i = 0; i < v.uni; ++i) {
            const float o = v.uni == 1 ? 0.0f : 2.0f * i / (v.uni - 1) - 1;
            const float cents = o * now[Detune] * 45 + v.rng.bi() * now[Laser] * 1.5f;
            v.inc[i] = hz * std::pow(2.0, cents / 1200.0) / sr; v.mip[i] = Tables::mipFor(v.inc[i]);
            const float pan = o * width * ((i & 1) ? -1.0f : 1.0f);
            v.gl[i] = gain * std::sqrt(0.5f * (1 - pan)); v.gr[i] = gain * std::sqrt(0.5f * (1 + pan));
        }
        v.reso.tune(hz, curX, 0.15f + 4.5f * now[Tail] * now[Tail], sr);
        const float c = now[Crystal];
        const double cut = 90.0 * std::pow(2.0, c * 7.6) * std::pow(hz / 261.6, 0.35) * (1 + 2.5 * v.transient * now[Punch]) * (0.6 + 0.4 * v.vel);
        const double q = 0.6 + 2.8 * std::pow(std::sin(kPi * std::min(0.9f, c)), 2.0);
        v.fl.set(cut, q, sr); v.fr.set(cut, q, sr);
        v.airF.set(2500 + 9000 * curX, 0.8, sr);
    }

    St render(Voice& v) {
        if (v.held) {
            if (!v.decaying) { v.env += (1.08f - v.env) * attackCoef; if (v.env >= 1) { v.env = 1; v.decaying = true; } }
            else v.env += (sustainLevel - v.env) * decayCoef;
        } else {
            v.env -= v.env * releaseCoef;
            if (v.env < 0.0002f) { v.note = -1; v.env = 0; return {}; }
        }
        v.transient *= 0.9993f;
        const Tables& t = Tables::get();
        const float frame = std::clamp(now[Wave] + (curX - 0.35f) * 2.2f, 0.0f, 5.0f);
        St osc;
        for (int i = 0; i < v.uni; ++i) {
            const float s = t.read(frame, v.mip[i], v.phase[i]);
            osc.l += s * v.gl[i]; osc.r += s * v.gr[i];
            v.phase[i] += v.inc[i]; if (v.phase[i] >= 1) v.phase[i] -= 1;
        }
        const float noise = v.rng.bi();
        const float burst = v.excite > 0.01f ? noise * v.excite : 0.0f;
        v.excite *= float(1 - 180.0 / sr);
        const float reso = v.reso.process(burst * 0.6f + (osc.l + osc.r) * 0.006f) * now[ResoLevel];
        v.airLp += (noise - v.airLp) * 0.35f;
        const float sparkle = v.rng.uni() < float(18.0 / sr) ? v.rng.bi() * 6 : 0.0f;
        const float air = v.airF.low((noise - v.airLp) * 0.35f + sparkle) * now[AirLevel] * 0.6f;
        const float punchGain = 1 + 0.9f * v.transient * v.transient * now[Punch] * now[Punch];
        const float a = v.env * punchGain * (0.25f + 0.75f * v.vel) * 0.26f;
        const float o = now[OscLevel];
        float l = osc.l * o + reso + air, r = osc.r * o + reso * 0.9f - air * 0.6f;
        const float drive = 1 + now[Crystal] * 0.8f;                                // gentle nonlinearity into the filter
        l = std::tanh(l * drive * 0.7f) / (0.7f * drive); r = std::tanh(r * drive * 0.7f) / (0.7f * drive);
        return {v.fl.low(l) * a, v.fr.low(r) * a};
    }

    St effects(St x, double bpm) {
        if (now[Retro] >= 0.5f) {                                                   // 12-bit, 32 kHz hold
            holdPhase += 32000.0 / sr;
            if (holdPhase >= 1) { holdPhase -= std::floor(holdPhase); holdL = std::round(x.l * 1024) / 1024; holdR = std::round(x.r * 1024) / 1024; }
            x = {holdL, holdR};
        }
        const bool flanger = now[FxType] >= 0.5f; const float mixAmt = now[Chorus] * (0.6f + 0.4f * curY);
        lfo += (flanger ? 0.23 : 0.55) / sr; if (lfo >= 1) lfo -= 1;
        const float m1 = float(std::sin(2 * kPi * lfo)), m2 = float(std::sin(2 * kPi * (lfo + 0.25)));
        const double base = sr * (flanger ? 0.0022 : 0.012), depth = sr * (flanger ? 0.0018 : 0.0035);
        const float wl = chL.tap(base + depth * m1), wr = chR.tap(base + depth * m2);
        chL.push(x.l + (flanger ? wl * 0.6f * mixAmt : 0)); chR.push(x.r + (flanger ? wr * 0.6f * mixAmt : 0));
        St y {x.l + (wl - x.l * 0.3f) * mixAmt * 0.7f, x.r + (wr - x.r * 0.3f) * mixAmt * 0.7f};
        delaySamples += (std::min(2.0, 60.0 / bpm * 0.75) * sr - delaySamples) * 0.0003;      // dotted eighth
        const float tl = dlL.tap(delaySamples), tr = dlR.tap(delaySamples);
        dampL += (tl - dampL) * 0.45f; dampR += (tr - dampR) * 0.45f;
        dlL.push((y.l + y.r) * 0.5f + dampR * 0.45f); dlR.push(dampL * 0.75f);
        const float dm = now[Delay] * (0.4f + 0.8f * curY);
        y.l += tl * dm; y.r += tr * dm;
        const St rv = reverb.process(y, 0.35f + 0.5f * curY, 0.8f + 5.0f * curY * curY, 0.15f);
        const float rm = now[Reverberation] * (0.15f + 1.3f * curY);
        y.l += rv.l * rm; y.r += rv.r * rm;
        const float gain = now[Volume] * now[Volume] * 1.8f * (1 + 2.5f * now[Maximizer]);
        return limiter.process({y.l * gain, y.r * gain});
    }
};

// HQ renders the whole engine (oscillators, filters, saturation, retro stage) at 2x and decimates.
class Synth {
public:
    Engine engine;
    void prepare(double rate, bool highQuality) { hq = highQuality; engine.prepare(rate * (hq ? 2 : 1)); decL.clear(); decR.clear(); }
    int latency() const { return hq ? engine.latency() / 2 + Decimator::kTaps / 4 : engine.latency(); }
    void process(float* left, float* right, int n, double bpm, double ppq) {
        if (!hq) { engine.process(left, right, n, bpm, ppq); return; }
        float a[512], b[512];
        for (int done = 0; done < n;) {
            const int m = std::min(256, n - done);
            engine.process(a, b, m * 2, bpm, ppq < 0 ? ppq : ppq + done * bpm / (60 * engine.rate() / 2));
            for (int i = 0; i < m; ++i) {
                left[done + i] = std::clamp(decL.process(a[2 * i], a[2 * i + 1]), -Limiter::kCeiling, Limiter::kCeiling);
                right[done + i] = std::clamp(decR.process(b[2 * i], b[2 * i + 1]), -Limiter::kCeiling, Limiter::kCeiling);
            }
            done += m;
        }
    }
private:
    bool hq = false; Decimator decL, decR;
};
}
