// Small preview synth: six timbres and one reverb knob. Plain C++17.
#pragma once
#include "../../polychrome/src/Dsp.h"

namespace cube {
enum Timbre { CosmicPad, EPiano, Pluck, AnalogLead, SubBass, CrispHat, kTimbres };

class Voices {
public:
    void prepare(double rate) { sr = rate; verb.prepare(sr); limiter.prepare(sr); for (auto& v : voices) v = Voice(); }
    int latency() const { return limiter.latency(); }
    void set(int t, float reverb, float volume) { timbre = t; wet = reverb; vol = volume; }
    void noteOn(int note, int velocity) {
        Voice* best = &voices[0];
        for (auto& v : voices) { if (v.env < 1e-4f && !v.gate) { best = &v; break; } if (v.age > best->age) best = &v; }
        const float carry = best->env;
        *best = Voice(); best->note = note; best->vel = velocity / 127.0f; best->gate = true; best->env = carry * 0.3f;
        best->hz = 440 * std::pow(2.0, (note - 69) / 12.0); best->timbre = timbre; best->low.set(1000, 0.7, sr);
    }
    void noteOff(int note) { for (auto& v : voices) if (v.gate && v.note == note) v.gate = false; }
    void allOff() { for (auto& v : voices) v.gate = false; }
    pc::St tick() {
        float l = 0, r = 0;
        for (int i = 0; i < int(voices.size()); ++i) {
            auto& v = voices[size_t(i)];
            if (!v.gate && v.env < 1e-4f) { v.env = 0; continue; }
            const float x = render(v), pan = float((v.note % 7) - 3) * (v.timbre == CosmicPad ? 0.2f : 0.07f);
            l += x * (1 - pan); r += x * (1 + pan);
        }
        const pc::St w = verb.process({l, r}, 0.65f, v_decay, 0.4f);
        const float g = vol * vol * 1.2f;
        return limiter.process({(l + w.l * wet) * g, (r + w.r * wet) * g});
    }
private:
    struct Voice { int note = 60, timbre = 0; bool gate = false; float env = 0, vel = 1, lp = 0; double hz = 261.6, p = 0, q = 0.31, m = 0, age = 0; pc::Svf low; int count = 0; };
    static float saw(double& p, double step) {
        p += step; p -= std::floor(p);
        double v = 2 * p - 1;
        if (p < step) { const double t = p / step; v -= t + t - t * t - 1; }
        else if (p > 1 - step) { const double t = (p - 1) / step; v -= t * t + t + t + 1; }
        return float(v);
    }
    float render(Voice& v) {
        const double inc = std::min(0.45, v.hz / sr);
        v.age += 1 / sr;
        const float t = float(v.age);
        static const float attack[kTimbres] = {0.25f, 0.003f, 0.002f, 0.006f, 0.005f, 0.0005f};
        static const float release[kTimbres] = {1.2f, 0.25f, 0.18f, 0.12f, 0.08f, 0.05f};
        if (v.gate) v.env += (1 - v.env) * float(1 / (attack[v.timbre] * sr));
        else v.env -= v.env * float(4.6 / (release[v.timbre] * sr));
        float x = 0;
        switch (v.timbre) {
            case CosmicPad: {
                if (v.count-- <= 0) { v.count = 31; v.low.set(500 + 1700 * std::min(1.0f, t * 0.7f), 0.8, sr); }
                x = v.low.low((saw(v.p, inc * 1.005) + saw(v.q, inc * 0.995)) * 0.5f) * 0.28f; break; }
            case EPiano: {
                v.m += inc; v.m -= std::floor(v.m); v.p += inc; v.p -= std::floor(v.p);
                const float index = 1.6f * v.vel * std::exp(-t * 3) + 0.25f;
                x = float(std::sin(2 * pc::kPi * v.p + index * std::sin(2 * pc::kPi * v.m))) * std::exp(-t * 0.9f) * 0.34f; break; }
            case Pluck: {
                if (v.count-- <= 0) { v.count = 15; v.low.set(250 + 6500 * std::exp(-t * 14) * v.vel, 1.3, sr); }
                x = v.low.low(saw(v.p, inc)) * std::exp(-t * 3.5f) * 0.45f; break; }
            case AnalogLead: {
                const float vib = 1 + 0.004f * std::min(1.0f, t * 2) * float(std::sin(2 * pc::kPi * 5.5 * v.age));
                if (v.count-- <= 0) { v.count = 31; v.low.set(900 + 3800 * std::exp(-t * 4), 1.4, sr); }
                const float a = saw(v.p, inc * vib), b = saw(v.q, inc * vib * 1.003);
                x = v.low.low(a - b * 0.7f) * 0.22f; break; }
            case SubBass: {
                v.p += inc; v.p -= std::floor(v.p);
                x = std::tanh(float(std::sin(2 * pc::kPi * v.p)) * (1.4f + 1.2f * std::exp(-t * 9))) * 0.4f; break; }
            default: {                                                   // hat: noise and inharmonic squares above 7 kHz
                v.p += inc * 13.1; v.p -= std::floor(v.p); v.q += inc * 19.7; v.q -= std::floor(v.q);
                const float n = rng.bi() * 0.7f + (v.p < 0.5 ? 0.2f : -0.2f) + (v.q < 0.5 ? 0.2f : -0.2f);
                if (v.count-- <= 0) { v.count = 63; v.low.set(7000, 0.8, sr); }
                x = (n - v.low.low(n)) * std::exp(-t * 45) * 0.4f;
                if (t > 0.2f) { v.gate = false; v.env = 0; }
                break; }
        }
        return x * v.env * (0.35f + 0.65f * v.vel);
    }
    double sr = 48000; int timbre = AnalogLead; float wet = 0.25f, vol = 0.7f; static constexpr float v_decay = 2.2f;
    std::array<Voice, 20> voices; pc::Reverb verb; pc::Limiter limiter; pc::Rng rng;
};
}
