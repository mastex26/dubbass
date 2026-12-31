// MetroFX engine: 8 effect lines, transfers/feedback loops, master line. Plain C++17.
#pragma once
#include "Dsp.h"
#include <string>
#include <utility>

namespace metro {
constexpr int kLines = 8, kStations = 30, kParams = 3;
// processing order: drive, filter, dynamics, pitch, modulation, stereo, ring delay, reverb
enum { Red, Green, Yellow, Orange, Violet, Cyan, Brown, Blue, Master };

struct StationInfo { int line; const char* id; const char* name; const char* params[3]; float def[3]; };
inline const std::array<StationInfo, kStations>& stations() {
    static const std::array<StationInfo, kStations> s{{
        {Red, "tape", "Сатураторская", {"Drive", "Tone", "Level"}, {.35f, .6f, .7f}},
        {Red, "tube", "Ламповая", {"Drive", "Bias", "Level"}, {.4f, .5f, .7f}},
        {Red, "dist", "Дисторшн-Сити", {"Drive", "Fold", "Level"}, {.45f, .0f, .6f}},
        {Green, "lowpass", "Фильтровая", {"Cutoff", "Resonance", "LFO"}, {.6f, .3f, .0f}},
        {Green, "formant", "Резонансная", {"Vowel", "Sharpness", "Mix"}, {.3f, .5f, .7f}},
        {Green, "tilt", "Эквалайзерная", {"Tilt", "Low cut", "High cut"}, {.5f, .0f, 1.0f}},
        {Yellow, "comp", "Компрессорная", {"Amount", "Attack", "Release"}, {.5f, .25f, .4f}},
        {Yellow, "transient", "Транзитная", {"Punch", "Sustain", "Level"}, {.7f, .5f, .5f}},
        {Yellow, "pump", "Насосная", {"Depth", "Rate", "Shape"}, {.6f, .5f, .4f}},
        {Orange, "pitch", "Октавная", {"Pitch", "Detune", "Mix"}, {1.0f, .0f, .5f}},
        {Orange, "grain", "Гранулярная", {"Mix", "Size", "Scatter"}, {.5f, .4f, .5f}},
        {Orange, "freeze", "Заморозка", {"Mix", "Length", "Chance"}, {.8f, .25f, .5f}},
        {Violet, "chorus", "Хорусная", {"Depth", "Rate", "Mix"}, {.5f, .3f, .5f}},
        {Violet, "flanger", "Фленджерская", {"Feedback", "Rate", "Mix"}, {.6f, .2f, .5f}},
        {Violet, "phaser", "Фазерная", {"Depth", "Rate", "Feedback"}, {.7f, .25f, .4f}},
        {Cyan, "width", "Широкая", {"Width", "Haas", "Mono bass"}, {.7f, .2f, .5f}},
        {Cyan, "lofi", "Лоу-файная", {"Crush", "Downsample", "Mix"}, {.4f, .3f, 1.0f}},
        {Cyan, "vinyl", "Виниловая", {"Wobble", "Noise", "Age"}, {.4f, .25f, .4f}},
        {Brown, "tap1", "Кольцо 1/16", {"Level", "Tone", "Pan"}, {.5f, .7f, .2f}},
        {Brown, "tap2", "Кольцо 1/8", {"Level", "Tone", "Pan"}, {.5f, .6f, .8f}},
        {Brown, "tap3", "Кольцо 3/16", {"Level", "Tone", "Pan"}, {.45f, .55f, .3f}},
        {Brown, "tap4", "Кольцо 1/4", {"Level", "Tone", "Pan"}, {.45f, .5f, .7f}},
        {Brown, "tap5", "Кольцо 3/8", {"Level", "Tone", "Pan"}, {.4f, .45f, .1f}},
        {Brown, "tap6", "Кольцо 1/2", {"Level", "Tone", "Pan"}, {.35f, .4f, .9f}},
        {Blue, "room", "Комнатная", {"Mix", "Size", "Damping"}, {.3f, .25f, .5f}},
        {Blue, "shimmer", "Шиммер-Парк", {"Mix", "Shimmer", "Decay"}, {.35f, .5f, .5f}},
        {Blue, "hall", "Соборная", {"Mix", "Decay", "Damping"}, {.35f, .6f, .4f}},
        {Master, "eq", "Тоннельный EQ", {"Low", "Mid", "High"}, {.5f, .5f, .5f}},
        {Master, "night", "Ночной тариф", {"Threshold", "Release", "Depth"}, {.3f, .3f, 1.0f}},
        {Master, "limit", "Лимитерная", {"Gain", "Release", "Ceiling"}, {.0f, .3f, 1.0f}},
    }};
    return s;
}

struct Settings {
    std::array<std::array<float, kParams>, kStations> value;
    std::array<bool, kStations> on{};
    uint32_t inputs = 1u << Red;
    uint64_t transfers = 0;                 // bit from*8+to; downstream = direct, upstream or self = feedback loop
    uint32_t solo = 0;
    float dryWet = 1, feedback = 0.5f;
    Settings() { for (int i = 0; i < kStations; ++i) for (int p = 0; p < 3; ++p) value[size_t(i)][size_t(p)] = stations()[size_t(i)].def[p]; }
    bool linked(int a, int b) const { return (transfers >> (a * 8 + b)) & 1; }
    void link(int a, int b, bool yes) { const uint64_t bit = uint64_t(1) << (a * 8 + b); transfers = yes ? transfers | bit : transfers & ~bit; }
};

class Engine {
public:
    static constexpr int kDriveLatency = 3 * Oversampled::kLatency;
    std::array<bool, kStations> alarm{};

    int latency() const { return kDriveLatency + look; }
    void prepare(double sampleRate) {
        sr = sampleRate; look = std::max(8, int(sr * 0.0015));
        for (auto& u : nodes) u = Node{};
        for (int i = 0; i < kStations; ++i) {
            Node& u = nodes[size_t(i)]; const std::string id = stations()[size_t(i)].id;
            if (id == "tape" || id == "tube" || id == "dist") { u.dryL.size(64); u.dryR.size(64); }
            if (id == "chorus" || id == "flanger" || id == "width" || id == "vinyl") { u.a.size(int(sr * 0.08)); u.b.size(int(sr * 0.08)); }
            if (id == "grain" || id == "freeze") { u.a.size(int(sr * 2.5)); u.b.size(int(sr * 2.5)); }
            if (id == "pitch") { u.shiftL.prepare(sr); u.shiftR.prepare(sr); }
            if (id == "shimmer") u.shiftL.prepare(sr);
            if (stations()[size_t(i)].line == Blue) u.reverb.prepare(sr);
        }
        ringL.size(int(sr * 2.2)); ringR.size(int(sr * 2.2));
        for (auto& l : loopBuf) for (auto& x : l) x.size(int(sr * 0.012) + 8);
        inL.size(kDriveLatency + 8); inR.size(kDriveLatency + 8);
        dryL.size(latency() + 8); dryR.size(latency() + 8); limL.size(look + 8); limR.size(look + 8);
        first = true; gateEnv = 0; gateGain = 1; gateHold = 0; limGain = 1; loopDc = {}; loopDcIn = {};
    }

    // ppq: host position, negative when stopped
    void process(float* left, float* right, int n, const Settings& s, double bpm, double ppq) {
        beatsPerSample = (bpm > 20 ? bpm : 120.0) / 60.0 / sr;
        if (ppq >= 0) beat = ppq;
        const float smooth = float(1 - std::exp(-1.0 / (0.004 * sr)));          // ~12 ms to settle
        if (first) { snap(s); first = false; }
        for (int i = 0; i < n; ++i) {
            for (int k = 0; k < kStations; ++k) {
                Node& u = nodes[size_t(k)];
                u.gain += ((s.on[size_t(k)] ? 1.0f : 0.0f) - u.gain) * smooth;
                for (int p = 0; p < 3; ++p) u.p[p] += (s.value[size_t(k)][size_t(p)] - u.p[p]) * smooth;
                if (!s.on[size_t(k)] && u.gain < 1e-4f && u.gain > 0) { u.gain = 0; u.clear(); if (stations()[size_t(k)].line == Brown && !anyTap(s)) { ringL.clear(); ringR.clear(); } }
            }
            for (int a = 0; a < kLines; ++a) {
                inGain[size_t(a)] += (((s.inputs >> a) & 1 ? 1.0f : 0.0f) - inGain[size_t(a)]) * smooth;
                soloGain[size_t(a)] += ((!s.solo || ((s.solo >> a) & 1) ? 1.0f : 0.0f) - soloGain[size_t(a)]) * smooth;
                for (int b = 0; b < kLines; ++b) edge[size_t(a)][size_t(b)] += ((s.linked(a, b) ? 1.0f : 0.0f) - edge[size_t(a)][size_t(b)]) * smooth;
            }
            fed += (s.feedback - fed) * smooth; wetMix += (s.dryWet - wetMix) * smooth;

            const St in{left[i], right[i]};
            std::array<St, kLines> out{}; std::array<float, kLines> carries{};
            // Latency compensation: the drive line is the only one that delays, so every other line takes the
            // input delayed by the same amount. All line outputs are then time aligned, whatever the routing.
            inL.push(in.l); inR.push(in.r);
            const St aligned{inL.at(kDriveLatency + 1), inR.at(kDriveLatency + 1)};
            for (int line = 0; line < kLines; ++line) {
                St x = (line == Red ? in : aligned) * inGain[size_t(line)];
                float present = inGain[size_t(line)];
                for (int a = 0; a < line; ++a) {
                    const float g = edge[size_t(a)][size_t(line)]; if (g < 1e-4f) continue;
                    x = x + out[size_t(a)] * g; present = std::max(present, g * carried[size_t(a)]);
                }
                for (int a = line; a < kLines; ++a) {                          // feedback loops, via ~10 ms and a clipper
                    const float g = edge[size_t(a)][size_t(line)]; if (g < 1e-4f) continue;
                    Line& l0 = loopBuf[size_t(a)][size_t(line)];
                    const int d = int(sr * 0.01);
                    const float back = l0.at(d);
                    const float fbk = std::tanh(back) * g * fed * 0.9f;
                    x.l += fbk; x.r += fbk;
                }
                carries[size_t(line)] = present; carried[size_t(line)] = present;
                out[size_t(line)] = runLine(line, x);
            }
            for (int a = 0; a < kLines; ++a) for (int b = 0; b <= a; ++b) if (edge[size_t(a)][size_t(b)] > 1e-4f) {
                const float mono = 0.5f * (out[size_t(a)].l + out[size_t(a)].r);
                const float hp = mono - loopDcIn[size_t(a)][size_t(b)] + 0.995f * loopDc[size_t(a)][size_t(b)];
                loopDcIn[size_t(a)][size_t(b)] = mono; loopDc[size_t(a)][size_t(b)] = hp;
                loopBuf[size_t(a)][size_t(b)].push(hp);
            }
            // lines without a downstream transfer arrive at the master line
            St sum{}; float termini = 0;
            for (int a = 0; a < kLines; ++a) {
                float onward = 0; for (int b = a + 1; b < kLines; ++b) onward = std::max(onward, edge[size_t(a)][size_t(b)]);
                const float g = (1 - onward) * soloGain[size_t(a)];
                sum = sum + out[size_t(a)] * g; termini += std::min(1.0f, carries[size_t(a)]) * g;
            }
            sum = sum * (1.0f / std::sqrt(std::max(1.0f, termini)));
            St y = master(sum);
            dryL.push(in.l); dryR.push(in.r);
            const St dry{dryL.at(latency() + 1), dryR.at(latency() + 1)};
            const St result = mix(dry, y, wetMix);
            left[i] = result.l; right[i] = result.r;
            beat += beatsPerSample;
        }
    }

private:
    struct Node {
        float gain = 0, p[3] = {0, 0, 0};
        Svf f1, f2, f3, g1, g2, g3; Oversampled osL, osR; Line a, b, dryL, dryR; Reverb reverb; Shifter shiftL, shiftR;
        double phase = 0, hold = 0, counter = 0; float env = 0, env2 = 0, dcL = 0, dcR = 0, zL[6] = {}, zR[6] = {}, lastL = 0, lastR = 0, hot = 0;
        int hard = 0, sliceLen = 0; bool frozen = false; uint32_t rnd = 12345;
        float noise() { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return float(rnd / 2147483648.0 - 1.0); }
        void clear() {
            for (auto* f : {&f1, &f2, &f3, &g1, &g2, &g3}) f->clear();
            osL.clear(); osR.clear(); a.clear(); b.clear(); reverb.clear(); shiftL.buf.clear(); shiftR.buf.clear();
            env = env2 = dcL = dcR = lastL = lastR = hot = 0; hard = 0; frozen = false; sliceLen = 0; counter = 0;
            for (int i = 0; i < 6; ++i) zL[i] = zR[i] = 0;
        }
    };
    static bool anyTap(const Settings& s) { for (int k = 0; k < kStations; ++k) if (s.on[size_t(k)] && stations()[size_t(k)].line == Brown) return true; return false; }
    void snap(const Settings& s) {
        for (int k = 0; k < kStations; ++k) { nodes[size_t(k)].gain = s.on[size_t(k)] ? 1.0f : 0.0f; for (int p = 0; p < 3; ++p) nodes[size_t(k)].p[p] = s.value[size_t(k)][size_t(p)]; }
        for (int a = 0; a < kLines; ++a) { inGain[size_t(a)] = (s.inputs >> a) & 1 ? 1.0f : 0.0f; soloGain[size_t(a)] = !s.solo || ((s.solo >> a) & 1) ? 1.0f : 0.0f; for (int b = 0; b < kLines; ++b) edge[size_t(a)][size_t(b)] = s.linked(a, b) ? 1.0f : 0.0f; }
        fed = s.feedback; wetMix = s.dryWet; carried = {};
    }

    St runLine(int line, St x) {
        if (line == Brown) return runRing(x);
        for (int k = 0; k < kStations; ++k) {
            if (stations()[size_t(k)].line != line) continue;
            Node& u = nodes[size_t(k)];
            const bool drive = line == Red;
            if (drive) { u.dryL.push(x.l); u.dryR.push(x.r); }
            const St dry = drive ? St{u.dryL.at(Oversampled::kLatency + 1), u.dryR.at(Oversampled::kLatency + 1)} : x;
            if (u.gain <= 0) { x = dry; continue; }
            St y = mix(dry, effect(k, u, x), u.gain);
            // alarm: a station that keeps hitting +6 dB is clamped hard for a second
            const float peak = std::max(std::fabs(y.l), std::fabs(y.r));
            u.hot = peak > 2.0f ? u.hot + 1 : std::max(0.0f, u.hot - 0.02f);
            if (u.hot > 32 || !std::isfinite(peak)) { u.hard = int(sr); u.hot = 0; if (!std::isfinite(peak)) { u.clear(); y = {}; u.hard = int(sr); } }
            alarm[size_t(k)] = u.hard > 0;
            if (u.hard > 0) { --u.hard; y.l = 0.7f * std::tanh(y.l); y.r = 0.7f * std::tanh(y.r); }
            x = {softClip(y.l), softClip(y.r)};
        }
        return x;
    }

    St runRing(St x) {
        ringL.push(x.l + ringBackL); ringR.push(x.r + ringBackR);
        static const double times[6] = {0.25, 0.5, 0.75, 1.0, 1.5, 2.0};
        St wet{}; St regen{}; int taps = 0, t = 0;
        for (int k = 0; k < kStations; ++k) {
            if (stations()[size_t(k)].line != Brown) continue;
            Node& u = nodes[size_t(k)]; const double d = std::min(times[t++] / (beatsPerSample), sr * 2.1);
            if (u.gain <= 0) continue;
            u.hold = u.hold <= 0 ? d : u.hold + (d - u.hold) * 0.0008;          // tape-like glide on tempo changes
            u.f1.set(300 * std::pow(60.0, u.p[1]), 0.7, sr); u.f2.set(300 * std::pow(60.0, u.p[1]), 0.7, sr);
            u.f1.tick(ringL.tap(u.hold + 1)); u.f2.tick(ringR.tap(u.hold + 1));
            const float level = u.p[0] * u.gain, pan = u.p[2];
            wet.l += u.f1.low * level * float(std::cos(pan * kPi / 2)) * 1.2f; wet.r += u.f2.low * level * float(std::sin(pan * kPi / 2)) * 1.2f;
            regen = regen + St{u.f1.low, u.f2.low} * level; ++taps;
        }
        const float amount = taps ? fed * 0.75f / float(taps) : 0.0f;
        ringBackL = std::tanh(regen.r * amount); ringBackR = std::tanh(regen.l * amount);   // ping-pong
        return {softClip(x.l + wet.l), softClip(x.r + wet.r)};
    }

    St effect(int k, Node& u, St x) {
        const float p0 = u.p[0], p1 = u.p[1], p2 = u.p[2];
        auto lfo = [&](double hz, double offset) { return std::sin(2 * kPi * (u.phase + offset)); (void)hz; };
        auto run = [&](double hz) { u.phase += hz / sr; if (u.phase >= 1) u.phase -= 1; };
        auto follow = [&](float& env, float in, double attack, double release) { env += (in - env) * float(1 - std::exp(-1.0 / ((in > env ? attack : release) * sr))); return env; };
        switch (k) {
            case 0: case 1: case 2: {                                            // drive line
                const float drive = 1 + (k == 2 ? 30.0f : 10.0f) * p0 * p0, level = 0.15f + 1.2f * (k == 0 ? p2 : k == 1 ? p2 : p2);
                const float norm = 1.0f / std::max(0.35f, std::tanh(drive * 0.5f)) * 0.5f;
                auto shape = [&](float v) {
                    if (k == 0) return std::tanh(v * drive) / std::sqrt(drive);
                    if (k == 1) { const float bias = (p1 - 0.5f) * 1.2f; return (std::tanh(v * drive + bias) - std::tanh(bias)) / std::sqrt(drive); }
                    float z = v * drive; const float folded = std::sin(z); z = std::clamp(z, -1.0f, 1.0f);
                    return (z + (folded - z) * p1) * norm;
                };
                St y{u.osL.process(x.l, shape), u.osR.process(x.r, shape)};
                u.dcL += (y.l - u.dcL) * float(20.0 / sr); u.dcR += (y.r - u.dcR) * float(20.0 / sr); y = {y.l - u.dcL, y.r - u.dcR};
                if (k == 0) { u.f1.set(900 * std::pow(22.0, p1), 0.6, sr); u.f2.g = u.f1.g; u.f2.k = u.f1.k; u.f1.tick(y.l); u.f2.tick(y.r); y = {u.f1.low, u.f2.low}; }
                return y * level;
            }
            case 3: { run(0.6); const double cut = 40 * std::pow(450.0, p0) * std::pow(2.0, 1.5 * p2 * lfo(0, 0)); const double q = 0.7 + 8 * p1 * p1;
                u.f1.set(cut, q, sr); u.f2.g = u.f1.g; u.f2.k = u.f1.k; u.f1.tick(x.l); u.f2.tick(x.r); return {u.f1.low, u.f2.low}; }
            case 4: { static const float v[5][3] = {{730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};
                const float pos = p0 * 3.999f; const int i = int(pos); const float f = pos - float(i); const double q = 4 + 14 * p1;
                Svf* bank[6] = {&u.f1, &u.f2, &u.f3, &u.g1, &u.g2, &u.g3}; St y{};
                for (int j = 0; j < 3; ++j) { bank[j]->set(v[i][j] + f * (v[i + 1][j] - v[i][j]), q, sr); bank[j + 3]->g = bank[j]->g; bank[j + 3]->k = bank[j]->k; bank[j]->tick(x.l); bank[j + 3]->tick(x.r); y = y + St{bank[j]->band, bank[j + 3]->band} * (bank[j]->k * (j == 0 ? 1.6f : 1.1f)); }
                return mix(x, y, p2); }
            case 5: { u.f1.set(700, 0.5, sr); u.f2.g = u.f1.g; u.f2.k = u.f1.k; u.f1.tick(x.l); u.f2.tick(x.r);
                const float tilt = (p0 - 0.5f) * 2, lo = std::pow(10.0f, -tilt * 6 / 20), hi = std::pow(10.0f, tilt * 6 / 20);
                St y{u.f1.low * lo + (x.l - u.f1.low) * hi, u.f2.low * lo + (x.r - u.f2.low) * hi};
                if (p1 > 0.01f) { u.g1.set(20 * std::pow(40.0, p1), 0.7, sr); u.g2.g = u.g1.g; u.g2.k = u.g1.k; u.g1.tick(y.l); u.g2.tick(y.r); y = {u.g1.high, u.g2.high}; }
                if (p2 < 0.99f) { u.f3.set(600 * std::pow(33.0, p2), 0.7, sr); u.g3.g = u.f3.g; u.g3.k = u.f3.k; u.f3.tick(y.l); u.g3.tick(y.r); y = {u.f3.low, u.g3.low}; }
                return y; }
            case 6: { const float level = std::max(std::fabs(x.l), std::fabs(x.r));
                follow(u.env, level, 0.0005 + 0.06 * p1 * p1, 0.03 + 0.7 * p2 * p2);
                const float db = 20 * std::log10(u.env + 1e-6f), thr = -8 - 30 * p0, ratio = 2 + 6 * p0, knee = 8;
                float over = db - thr; over = over < -knee / 2 ? 0 : over > knee / 2 ? over : (over + knee / 2) * (over + knee / 2) / (2 * knee);
                const float g = std::pow(10.0f, (-over * (1 - 1 / ratio) + 30 * p0 * (1 - 1 / ratio) * 0.55f) / 20);
                return x * g; }
            case 7: { const float level = std::max(std::fabs(x.l), std::fabs(x.r));
                follow(u.env, level, 0.0004, 0.08); follow(u.env2, level, 0.025, 0.12);
                const float diff = std::clamp((u.env - u.env2) / (u.env + 1e-4f), 0.0f, 1.0f);
                const float db = (p0 - 0.5f) * 24 * diff + (p1 - 0.5f) * 18 * (1 - diff);
                return x * (std::pow(10.0f, db / 20) * (0.5f + p2)); }
            case 8: { const double div = p1 < 0.33 ? 2.0 : p1 < 0.67 ? 1.0 : 0.5;          // beats per duck
                double t = std::fmod(beat / div, 1.0); if (t < 0) t += 1;
                const double rise = 0.25 + 0.7 * p2, e = std::min(1.0, t / rise), in = std::min(1.0, t * div / (beatsPerSample * sr * 0.004));
                const float target = float(1 - p0 * (in * (1 - e * e * (3 - 2 * e)) + (1 - in) * 0.0));
                u.env += (target - u.env) * float(1 - std::exp(-1.0 / (0.002 * sr)));
                return x * u.env; }
            case 9: { const double semis = std::round((p0 - 0.5f) * 24), detune = p1 * 0.012;
                const double base = std::pow(2.0, semis / 12);
                const St y{u.shiftL.process(x.l, base * (1 + detune)), u.shiftR.process(x.r, base * (1 - detune))};
                return mix(x, y, p2); }
            case 10: { u.a.push(x.l); u.b.push(x.r);
                const double size = sr * (0.03 + 0.22 * p1); run(1.0 / (0.03 + 0.22 * p1));
                St y{};
                for (int g = 0; g < 4; ++g) {
                    double ph = u.phase + g * 0.25; ph -= std::floor(ph);
                    const uint32_t cycle = uint32_t(u.counter + (u.phase + g * 0.25 >= 1 ? 1 : 0)) * 2654435761u + uint32_t(g) * 97u;
                    const double r1 = ((cycle >> 8) & 1023) / 1023.0, r2 = ((cycle >> 18) & 1023) / 1023.0;
                    const double back = 4 + size + p2 * r1 * sr * 1.2 - ph * size * 0.0;
                    const float w = float(std::sin(kPi * ph)), pan = float(0.5 + (r2 - 0.5) * p2);
                    y.l += u.a.tap(back) * w * w * (1 - pan); y.r += u.b.tap(back) * w * w * pan;
                }
                if (u.phase < 1.0 / ((0.03 + 0.22 * p1) * sr)) u.counter += 1;
                return mix(x, y, p0); }
            case 11: { const double grid = p1 < 0.33 ? 0.25 : p1 < 0.67 ? 0.5 : 1.0;
                const int len = int(std::min(grid / beatsPerSample, sr * 2.3));
                if (u.counter <= 0 || u.counter >= len || u.sliceLen != len) {          // new slice on the grid
                    u.counter = 0; u.sliceLen = len;
                    const bool was = u.frozen; u.frozen = std::fabs(u.noise()) < p2; if (!was) u.hold = 0;
                }
                if (!u.frozen || u.hold < len) { u.a.push(x.l); u.b.push(x.r); }
                St y = x;
                if (u.frozen) {
                    if (u.hold >= len) { const int pos = int(u.counter); const float fade = float(std::min({1.0, pos / (sr * 0.004), (len - pos) / (sr * 0.004)}));
                        y = mix(x, St{u.a.at(len - pos), u.b.at(len - pos)} * fade, p0); }
                    u.hold += 1;
                } else u.hold = 0;
                u.counter += 1; return y; }
            case 12: { run(0.1 + 2.5 * p1 * p1); u.a.push(x.l); u.b.push(x.r);
                auto voice = [&](Line& l, double off) { return 0.5f * (l.tap(sr * (0.012 + 0.006 * p0 * lfo(0, off))) + l.tap(sr * (0.019 + 0.007 * p0 * lfo(0, off + 0.37)))); };
                const St y{voice(u.a, 0.0), voice(u.b, 0.25)};
                return {x.l * (1 - 0.4f * p2) + y.l * p2, x.r * (1 - 0.4f * p2) + y.r * p2}; }
            case 13: { run(0.05 + 3 * p1 * p1);
                const float yl = u.a.tap(sr * (0.0035 + 0.003 * lfo(0, 0))), yr = u.b.tap(sr * (0.0035 + 0.003 * lfo(0, 0.25)));
                u.a.push(x.l + yl * p0 * 0.9f); u.b.push(x.r + yr * p0 * 0.9f);
                return mix(x, St{0.6f * (x.l + yl), 0.6f * (x.r + yr)}, p2); }
            case 14: { run(0.05 + 3 * p1 * p1);
                auto chain = [&](float in, float* z, float& last, double off) {
                    const double hz = 200 * std::pow(20.0, 0.5 + 0.5 * p0 * lfo(0, off)), t = std::tan(kPi * std::min(hz, sr * 0.4) / sr);
                    const float c = float((t - 1) / (t + 1)); float v = in + last * p2 * 0.85f;
                    for (int i = 0; i < 6; ++i) { const float o = c * v + z[i]; z[i] = v - c * o; v = o; }
                    last = v; return 0.6f * (in + v);
                };
                return {chain(x.l, u.zL, u.lastL, 0), chain(x.r, u.zR, u.lastR, 0.25)}; }
            case 15: { float mid = 0.5f * (x.l + x.r), side = 0.5f * (x.l - x.r);
                u.a.push(mid); side = side * p0 * 2 + (u.a.tap(sr * (0.002 + 0.018 * p1)) - mid) * 0.35f * p0 * (p1 > 0.01f ? 1.0f : 0.0f);
                u.f1.set(40 + 260 * p2, 0.7, sr); u.f1.tick(side); side = p2 > 0.01f ? u.f1.high : side;
                return {mid + side, mid - side}; }
            case 16: { const float steps = std::pow(2.0f, 15 - 12 * p0);
                u.counter += 1; if (u.counter >= 1 + p1 * p1 * 30) { u.counter -= 1 + p1 * p1 * 30; u.lastL = std::round(x.l * steps) / steps; u.lastR = std::round(x.r * steps) / steps; }
                u.f1.set(sr * 0.45 / (1 + p1 * 5), 0.7, sr); u.f2.g = u.f1.g; u.f2.k = u.f1.k; u.f1.tick(u.lastL); u.f2.tick(u.lastR);
                return mix(x, St{u.f1.low, u.f2.low}, p2); }
            case 17: { run(0.55); u.hold += 6.3 / sr; if (u.hold >= 1) u.hold -= 1;
                u.a.push(x.l); u.b.push(x.r);
                const double wob = sr * (0.006 + p0 * (0.0025 * lfo(0, 0) + 0.00012 * std::sin(2 * kPi * u.hold)));
                St y{u.a.tap(wob), u.b.tap(wob)};
                u.f1.set(18000 * std::pow(0.18, p2), 0.6, sr); u.f2.g = u.f1.g; u.f2.k = u.f1.k; u.f1.tick(std::tanh(y.l * (1 + p2)) / (1 + 0.5f * p2)); u.f2.tick(std::tanh(y.r * (1 + p2)) / (1 + 0.5f * p2));
                const float r = u.noise(), crackle = std::fabs(r) > 0.9996f ? r * 0.5f : 0.0f;
                const float dust = (r * 0.012f + crackle) * p1 * p1;
                return {u.f1.low + dust, u.f2.low + dust * 0.8f}; }
            case 24: { const St w = u.reverb.process(x, 0.15f + 0.45f * p1, 0.25f + 1.5f * p1, p2); return {x.l * (1 - 0.5f * p0) + w.l * p0 * 1.4f, x.r * (1 - 0.5f * p0) + w.r * p0 * 1.4f}; }
            case 25: { const float oct = u.shiftL.process(u.lastL, 2.0);
                u.f1.set(5000, 0.7, sr); u.f1.tick(oct);
                const float feed = u.f1.low * p1 * 0.55f;
                const St w = u.reverb.process({x.l + feed, x.r + feed}, 0.75f, 1.5f + 7 * p2, 0.35f);
                u.lastL = std::tanh(0.5f * (w.l + w.r));
                return {x.l * (1 - 0.5f * p0) + w.l * p0, x.r * (1 - 0.5f * p0) + w.r * p0}; }
            case 26: { const St w = u.reverb.process(x, 0.95f, 1.0f + 10 * p1 * p1, p2); return {x.l * (1 - 0.5f * p0) + w.l * p0, x.r * (1 - 0.5f * p0) + w.r * p0}; }
            default: return x;
        }
    }

    St master(St x) {
        Node& eq = nodes[27]; Node& gate = nodes[28]; Node& lim = nodes[29];
        if (eq.gain > 0) {
            auto db = [](float v) { return std::pow(10.0f, (v - 0.5f) * 24 / 20); };
            eq.f1.set(220, 0.6, sr); eq.f2.g = eq.f1.g; eq.f2.k = eq.f1.k; eq.g1.set(3800, 0.6, sr); eq.g2.g = eq.g1.g; eq.g2.k = eq.g1.k;
            auto band = [&](float in, Svf& lo, Svf& hi) { lo.tick(in); hi.tick(in); const float l = lo.low, h = hi.high, m = in - l - h; return l * db(eq.p[0]) + m * db(eq.p[1]) + h * db(eq.p[2]); };
            x = mix(x, {band(x.l, eq.f1, eq.g1), band(x.r, eq.f2, eq.g2)}, eq.gain);
        }
        if (gate.gain > 0) {
            const float level = std::max(std::fabs(x.l), std::fabs(x.r)), thr = std::pow(10.0f, (-70 + 50 * gate.p[0]) / 20);
            gateEnv = std::max(level, gateEnv * float(std::exp(-1.0 / (0.02 * sr))));
            if (gateEnv > thr) gateHold = int(sr * 0.05); else if (gateEnv < thr * 0.7f && gateHold > 0) --gateHold;
            const float target = gateHold > 0 ? 1.0f : 1.0f - gate.p[2];
            gateGain += (target - gateGain) * float(1 - std::exp(-1.0 / ((target > gateGain ? 0.002 : 0.03 + 0.5 * gate.p[1]) * sr)));
            x = x * (1 + (gateGain - 1) * gate.gain);
        }
        // look-ahead limiter (always delays by `look`, so latency never changes)
        const float boost = 1 + lim.gain * (std::pow(10.0f, lim.p[0] * 12 / 20) - 1);
        const float ceiling = lim.gain > 0.5f ? std::pow(10.0f, (-12.3f + 12 * lim.p[2]) / 20) : 0.966f;
        x = x * boost;
        const float peak = std::max(std::fabs(x.l), std::fabs(x.r)), want = peak > ceiling ? ceiling / peak : 1.0f;
        if (want < limTarget) { limTarget = want; limStep = (limGain - want) / float(look); limHold = look; }
        if (limGain > limTarget) limGain = std::max(limTarget, limGain - limStep);
        if (limHold > 0) --limHold; else { limTarget = 1; limGain += (1 - limGain) * float(1 - std::exp(-1.0 / ((0.04 + 0.4 * lim.p[1]) * sr))); limTarget = std::min(1.0f, std::max(limGain, want)); }
        limL.push(x.l); limR.push(x.r);
        St out{limL.at(look + 1) * limGain, limR.at(look + 1) * limGain};
        out.l = std::clamp(out.l, -ceiling, ceiling); out.r = std::clamp(out.r, -ceiling, ceiling);
        return out;
    }

    double sr = 48000, beat = 0, beatsPerSample = 0; int look = 72; bool first = true;
    std::array<Node, kStations> nodes;
    std::array<float, kLines> inGain{}, soloGain{}, carried{};
    std::array<std::array<float, kLines>, kLines> edge{}, loopDc{}, loopDcIn{};
    std::array<std::array<Line, kLines>, kLines> loopBuf;
    Line inL, inR;
    Line ringL, ringR, dryL, dryR, limL, limR; float ringBackL = 0, ringBackR = 0;
    float fed = 0.5f, wetMix = 1, gateEnv = 0, gateGain = 1, limGain = 1, limTarget = 1, limStep = 0; int gateHold = 0, limHold = 0;
};

struct Tweak { int station, param; float value; };
struct Route { const char* name; uint32_t inputs; std::vector<std::pair<int, int>> transfers; std::vector<int> on;
    std::vector<Tweak> tweaks = {}; float dryWet = 1.0f, feedback = 0.5f; };
inline const std::vector<Route>& routes() {
    static const std::vector<Route> list = {
        {"Первый поезд", 1u << Red, {{Red, Blue}}, {0, 26}},
        {"Шиммер-экспресс", 1u << Violet, {{Violet, Blue}}, {12, 25}},
        {"Бас в тоннеле", 1u << Red, {{Red, Green}, {Green, Yellow}}, {0, 1, 3, 6}},
        {"Кольцевой даб", 1u << Green, {{Green, Brown}, {Brown, Blue}}, {3, 19, 21, 23, 26}},
        {"Старый вагон", 1u << Cyan, {}, {16, 17}},
        {"Час пик", (1u << Red) | (1u << Yellow), {{Yellow, Cyan}}, {2, 6, 7, 8, 15}},
        {"Ночная петля", 1u << Orange, {{Orange, Brown}, {Brown, Blue}, {Blue, Orange}}, {10, 20, 22, 25}},
        {"Депо (пусто)", 1u << Red, {}, {}},
        {"Тёплая лампа", (1u << Red), {}, {1}, {{1, 0, 0.3f}, {1, 2, 0.7f}}, 1.0f, 0.5f},
        {"Кассетный мастер", (1u << Red), {{Red, Cyan}}, {0, 17, 16}, {{0, 0, 0.25f}, {16, 0, 0.15f}, {17, 1, 0.15f}}, 1.0f, 0.5f},
        {"Дисторшн в депо", (1u << Red), {{Red, Green}}, {2, 5}, {{2, 0, 0.6f}}, 0.8f, 0.5f},
        {"Телефонная будка", (1u << Green), {}, {5, 4}, {{5, 1, 0.45f}, {5, 2, 0.45f}}, 1.0f, 0.5f},
        {"Подводный переход", (1u << Green), {{Green, Blue}}, {3, 24}, {{3, 0, 0.3f}, {3, 1, 0.2f}, {24, 0, 0.35f}}, 1.0f, 0.5f},
        {"Фильтр-качели", (1u << Green), {}, {3}, {{3, 0, 0.45f}, {3, 1, 0.55f}, {3, 2, 0.7f}}, 1.0f, 0.5f},
        {"Говорящий поезд", (1u << Red), {{Red, Green}}, {0, 4}, {{4, 1, 0.75f}, {4, 2, 0.85f}}, 1.0f, 0.5f},
        {"Клубный насос", (1u << Yellow), {}, {8, 6}, {{8, 0, 0.75f}}, 1.0f, 0.5f},
        {"Ударный удар", (1u << Yellow), {{Yellow, Red}}, {7, 6, 0}, {{7, 0, 0.85f}, {0, 0, 0.3f}}, 1.0f, 0.5f},
        {"Нью-йоркская параллель", (1u << Red) | (1u << Yellow), {}, {6, 2}, {{6, 0, 0.85f}, {6, 1, 0.1f}}, 0.6f, 0.5f},
        {"Октава вниз", (1u << Orange), {}, {9}, {{9, 0, 0.0f}, {9, 2, 0.45f}}, 1.0f, 0.5f},
        {"Квинта в небо", (1u << Orange), {{Orange, Blue}}, {9, 25}, {{9, 0, 0.85f}, {9, 2, 0.4f}}, 1.0f, 0.5f},
        {"Зерновой туман", (1u << Orange), {{Orange, Blue}}, {10, 26}, {{10, 0, 0.7f}, {10, 2, 0.7f}, {26, 0, 0.45f}}, 1.0f, 0.5f},
        {"Глитч-контролёр", (1u << Orange), {{Orange, Cyan}}, {11, 16}, {{11, 2, 0.6f}}, 1.0f, 0.5f},
        {"Широкий хорус", (1u << Violet), {}, {12}, {{12, 0, 0.6f}, {12, 2, 0.55f}}, 1.0f, 0.5f},
        {"Реактивный тоннель", (1u << Violet), {{Violet, Blue}}, {13, 24}, {{13, 0, 0.8f}, {13, 1, 0.12f}}, 1.0f, 0.5f},
        {"Фазер 70-х", (1u << Violet), {}, {14}, {{14, 2, 0.6f}}, 1.0f, 0.5f},
        {"Стерео простор", (1u << Cyan), {}, {15}, {{15, 0, 0.85f}, {15, 1, 0.3f}}, 1.0f, 0.5f},
        {"Восемь бит", (1u << Cyan), {}, {16}, {{16, 0, 0.65f}, {16, 1, 0.55f}}, 1.0f, 0.5f},
        {"Пыльная пластинка", (1u << Cyan), {{Cyan, Green}}, {17, 5}, {{17, 0, 0.3f}, {17, 2, 0.6f}, {5, 2, 0.6f}}, 1.0f, 0.5f},
        {"Короткий слэпбэк", (1u << Brown), {}, {18}, {{18, 0, 0.7f}}, 0.4f, 0.3f},
        {"Пунктирный дилей", (1u << Brown), {}, {20, 22}, {{20, 0, 0.6f}, {22, 0, 0.4f}}, 0.45f, 0.5f},
        {"Пинг-понг Кольцо", (1u << Brown), {}, {19, 21, 23}, {}, 0.45f, 0.5f},
        {"Полное кольцо", (1u << Brown), {{Brown, Blue}}, {18, 19, 20, 21, 22, 23, 26}, {}, 0.5f, 0.6f},
        {"Маленькая комната", (1u << Blue), {}, {24}, {{24, 0, 0.25f}, {24, 1, 0.2f}}, 1.0f, 0.5f},
        {"Концертный зал", (1u << Blue), {}, {26}, {{26, 0, 0.35f}, {26, 1, 0.7f}}, 1.0f, 0.5f},
        {"Бесконечный шиммер", (1u << Blue), {}, {25}, {{25, 0, 0.55f}, {25, 1, 0.7f}, {25, 2, 0.85f}}, 0.7f, 0.5f},
        {"Лоу-фай хип-хоп", (1u << Green), {{Green, Yellow}, {Yellow, Cyan}}, {3, 6, 16, 17}, {{3, 0, 0.65f}, {16, 0, 0.2f}, {16, 1, 0.2f}}, 1.0f, 0.5f},
        {"Синт-вейв", (1u << Violet), {{Violet, Brown}, {Brown, Blue}}, {12, 19, 21, 26}, {{26, 0, 0.3f}}, 0.6f, 0.5f},
        {"Даб сирена", (1u << Green), {{Green, Brown}, {Brown, Blue}, {Blue, Green}}, {3, 20, 21, 24}, {{3, 0, 0.5f}, {3, 1, 0.6f}}, 0.55f, 0.55f},
        {"Космическая стыковка", (1u << Orange), {{Orange, Violet}, {Violet, Blue}}, {9, 14, 25}, {{9, 0, 1.0f}}, 0.6f, 0.5f},
        {"Вокал в метро", (1u << Red), {{Red, Yellow}, {Yellow, Blue}}, {1, 6, 24}, {{1, 0, 0.2f}, {24, 0, 0.22f}}, 1.0f, 0.5f},
        {"Драм-шина", (1u << Yellow), {{Yellow, Red}, {Red, Green}}, {7, 6, 0, 5}, {{0, 0, 0.25f}}, 1.0f, 0.5f},
        {"Конечная станция", (1u << Violet), {{Violet, Orange}, {Orange, Brown}, {Brown, Blue}}, {12, 10, 22, 25}, {}, 0.55f, 0.55f},
    };
    return list;
}
inline Settings settingsFor(const Route& r) {
    Settings s; s.inputs = r.inputs;
    for (auto& t : r.transfers) s.link(t.first, t.second, true);
    for (int k : r.on) s.on[size_t(k)] = true;
    s.on[27] = s.on[29] = true;
    for (auto& t : r.tweaks) s.value[size_t(t.station)][size_t(t.param)] = t.value;
    s.dryWet = r.dryWet; s.feedback = r.feedback;
    return s;
}
}
