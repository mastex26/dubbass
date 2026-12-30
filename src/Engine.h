// DubBass sound engine. Plain C++17, no dependencies.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace dubbass {

constexpr int kNumSounds = 5;          // wobble, growl, reese, screech, metal
constexpr int kFirstKey = 12;          // MIDI 12..16 (C1..E1 in FL Studio) force a sound
constexpr double kPi = 3.14159265358979323846;

struct Params { float grit = 0.5f, speed = 0.3f, sub = 0.7f, volume = 0.8f; int variety = kNumSounds; int seed = 1; };

// Zero-delay state variable filter (stable for any cutoff below Nyquist).
struct Svf {
    double a = 0, b = 0, low = 0, band = 0, high = 0;
    void tick(double x, double cutoff, double q, double sr) {
        const double g = std::tan(kPi * std::clamp(cutoff, 20.0, sr * 0.45) / sr), k = 1.0 / q;
        const double a1 = 1.0 / (1.0 + g * (g + k)), v3 = x - b;
        const double v1 = a1 * a + g * a1 * v3, v2 = b + g * a1 * a + g * g * a1 * v3;
        a = 2 * v1 - a; b = 2 * v2 - b;
        band = v1; low = v2; high = x - k * v1 - v2;
    }
};

class Engine {
public:
    void prepare(double sampleRate) { sr = sampleRate; os = sr * 2; allNotesOff(); env = 0; resetVoice(); }
    void setParams(const Params& p) { params = p; }
    int currentSound() const { return sound; }
    int currentNote() const { return held.empty() ? -1 : held.back(); }

    void noteOn(int note, float velocity) {
        if (isKey(note)) { forced = note - kFirstKey; if (!held.empty()) sound = forced; return; }
        erase(note); held.push_back(note); vel = 0.5f + 0.5f * std::clamp(velocity, 0.0f, 1.0f); pending = true;
    }
    void noteOff(int note) {
        if (isKey(note)) { if (forced == note - kFirstKey) forced = -1; return; }
        erase(note);
    }
    void allNotesOff() { held.clear(); forced = -1; pending = false; }

    // ppq: song position in quarter notes at the first sample, negative when stopped.
    void process(float* left, float* right, int n, double bpm, double ppq) {
        if (pending) { startNote(ppq); pending = false; }
        const double beatsPerSample = (bpm > 0 ? bpm : 140.0) / 60.0 / os;
        for (int i = 0; i < n; ++i) {
            double l = 0, r = 0;
            for (int k = 0; k < 2; ++k) renderOne(beatsPerSample, l, r);
            left[i] = float(l); right[i] = float(r);
        }
    }

private:
    static bool isKey(int note) { return note >= kFirstKey && note < kFirstKey + kNumSounds; }
    void erase(int note) { held.erase(std::remove(held.begin(), held.end(), note), held.end()); }
    static uint32_t hash(uint32_t x) {
        x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; return x ^ (x >> 16);
    }

    void startNote(double ppq) {
        const uint32_t slot = ppq >= 0 ? uint32_t(std::llround(ppq * 4)) : counter++;
        const int count = std::clamp(params.variety, 1, kNumSounds);
        int order[kNumSounds] = {0, 1, 2, 3, 4};
        for (int i = kNumSounds - 1; i > 0; --i) std::swap(order[i], order[hash(uint32_t(params.seed) * 31 + i) % (i + 1)]);
        sound = forced >= 0 ? forced : order[(slot + slot / count) % count];
        const int rates[6] = {1, 2, 3, 4, 6, 8};            // cycles per beat
        const int base = int(hash(slot * 977 + uint32_t(params.seed)) % 4);
        rate = rates[std::min(5, base + int(std::lround(params.speed * 2)))];
        lfo = 0; if (env <= 0) resetVoice();
    }
    void resetVoice() {
        ph1 = ph2 = ph3 = phSub = 0; lfo = 0; f1 = f2 = dcL = dcR = outL = outR = Svf{}; freq = 0;
    }

    static double blep(double t, double dt) {
        if (t < dt) { t /= dt; return t + t - t * t - 1; }
        if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
        return 0;
    }
    static double saw(double ph, double dt) { return 2 * ph - 1 - blep(ph, dt); }
    static double square(double ph, double dt) { return saw(ph, dt) - saw(std::fmod(ph + 0.5, 1.0), dt); }
    static void advance(double& ph, double dt) { ph += dt; ph -= std::floor(ph); }

    void renderOne(double beatsPerSample, double& l, double& r) {
        const bool on = !held.empty();
        env += ((on ? 1.0 : 0.0) - env) * (1.0 - std::exp(-1.0 / (os * (on ? 0.003 : 0.015))));
        if (!on && env < 1e-5) env = 0;
        if (env <= 0) return;
        if (on) { target = 440.0 * std::pow(2.0, (held.back() - 69) / 12.0); if (freq <= 0) freq = target; }
        freq += (target - freq) * (1.0 - std::exp(-1.0 / (os * 0.012)));   // short glide

        const double dt = freq / os, grit = params.grit;
        advance(lfo, rate * beatsPerSample);
        const double up = 0.5 - 0.5 * std::cos(2 * kPi * lfo);             // 0..1..0 over one cycle
        double a = 0, b = 0;
        switch (sound) {
        case 0: {   // wobble: saw + square through a sweeping low-pass
            const double x = 0.6 * saw(ph1, dt) + 0.4 * square(ph2, dt * 1.005);
            f1.tick(x, 90 * std::pow(45.0, up), 2.5 + 3 * grit, os); a = b = f1.low;
            advance(ph1, dt); advance(ph2, dt * 1.005); break; }
        case 1: {   // growl: two moving vowel formants
            const double x = std::tanh(2.5 * (saw(ph1, dt) + 0.5 * square(ph2, dt * 0.5)));
            f1.tick(x, 300 + 500 * up, 7, os); f2.tick(x, 2300 - 1400 * up, 9, os);
            a = b = 0.45 * f1.band + 0.3 * f2.band;
            advance(ph1, dt); advance(ph2, dt * 0.5); break; }
        case 2: {   // reese: detuned saws, wide
            const double s1 = saw(ph1, dt * 1.009), s2 = saw(ph2, dt * 0.991), s3 = saw(ph3, dt);
            const double cut = 500 + 2500 * up;
            f1.tick(s1 + 0.6 * s3, cut, 1.2, os); f2.tick(s2 + 0.6 * s3, cut, 1.2, os);
            a = 0.6 * f1.low; b = 0.6 * f2.low;
            advance(ph1, dt * 1.009); advance(ph2, dt * 0.991); advance(ph3, dt); break; }
        case 3: {   // screech: FM into a high resonant band
            const double mod = std::sin(2 * kPi * ph2) * (1.0 + 4.0 * up);
            const double x = std::sin(2 * kPi * ph1 + mod);
            f1.tick(x + 0.3 * saw(ph3, dt * 2), 700 * std::pow(6.0, up), 6, os); a = b = 0.5 * f1.band + 0.3 * x;
            advance(ph1, dt * 2); advance(ph2, dt * 3); advance(ph3, dt * 2); break; }
        default: {  // metal: inharmonic FM, folded
            const double mod = std::sin(2 * kPi * ph2) * (2.0 + 5.0 * up);
            a = b = 0.7 * std::sin(1.6 * std::sin(2 * kPi * ph1 + mod));
            advance(ph1, dt); advance(ph2, dt * 3.53); break; }
        }
        const double drive = 1.0 + 9.0 * grit, norm = 1.0 / std::tanh(drive);
        a = std::tanh(a * drive) * norm; b = std::tanh(b * drive) * norm;
        dcL.tick(a, 110, 0.7, os); dcR.tick(b, 110, 0.7, os);              // keep the low end for the sub
        const double s = params.sub * std::sin(2 * kPi * phSub); advance(phSub, dt);
        const double gain = env * vel;
        outL.tick(std::tanh(0.55 * dcL.high + 0.6 * s) * gain, 18000, 0.7, os);
        outR.tick(std::tanh(0.55 * dcR.high + 0.6 * s) * gain, 18000, 0.7, os);
        l = std::clamp(outL.low * params.volume, -1.0, 1.0);
        r = std::clamp(outR.low * params.volume, -1.0, 1.0);
    }

    double sr = 44100, os = 88200, env = 0, freq = 0, target = 55, lfo = 0, ph1 = 0, ph2 = 0, ph3 = 0, phSub = 0;
    int rate = 2, sound = 0, forced = -1; uint32_t counter = 0; float vel = 1; bool pending = false;
    Params params; std::vector<int> held; Svf f1, f2, dcL, dcR, outL, outR;
};
}
