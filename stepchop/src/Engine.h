// StepChop 2000 core: slicer, sampler, sequencer, recorder, groove generator. Plain C++17.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace chop {

constexpr int kLanes = 4;                                   // kick, snare, hat, perc (left, down, up, right)
constexpr int kLaneNotes[kLanes] = {60, 62, 64, 65};        // C5 D5 E5 F5 in FL Studio
constexpr double kPi = 3.14159265358979323846;

struct Rng { uint32_t s; explicit Rng(uint32_t seed) : s(seed * 2654435761u + 1) {} 
    double next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s / 4294967296.0; }
    int below(int n) { return std::min(n - 1, int(next() * n)); } };

struct Slice { int start = 0, end = 0, lane = 0; };
struct Kit {
    std::string name; double rate = 44100; std::vector<float> left, right; std::vector<Slice> slices;
    int size() const { return int(left.size()); }
    // variant-th slice of a lane (wraps). Returns -1 if the lane is empty.
    int sliceFor(int lane, int variant) const {
        int count = 0; for (auto& s : slices) count += s.lane == lane;
        if (!count) return -1;
        int want = variant % count;
        for (int i = 0; i < int(slices.size()); ++i) if (slices[i].lane == lane && want-- == 0) return i;
        return -1;
    }
};

// Balance a loaded loop: gentle compression, then normalise.
inline void conditionLoop(Kit& k) {
    float peak = 0; for (int i = 0; i < k.size(); ++i) peak = std::max({peak, std::fabs(k.left[i]), std::fabs(k.right[i])});
    if (peak < 1e-6f) return;
    double env = 0; const double att = std::exp(-1.0 / (0.004 * k.rate)), rel = std::exp(-1.0 / (0.09 * k.rate));
    float out = 0;
    for (int i = 0; i < k.size(); ++i) {
        k.left[i] /= peak; k.right[i] /= peak;
        const double in = std::max(std::fabs(k.left[i]), std::fabs(k.right[i]));
        env = in + (env - in) * (in > env ? att : rel);
        const float g = env > 0.35 ? float(std::pow(env / 0.35, -0.4)) : 1.0f;
        k.left[i] *= g; k.right[i] *= g;
        out = std::max({out, std::fabs(k.left[i]), std::fabs(k.right[i])});
    }
    for (int i = 0; i < k.size(); ++i) { k.left[i] *= 0.95f / out; k.right[i] *= 0.95f / out; }
}

// Which arrow a hit belongs to, from the balance of low and high energy in its first 60 ms.
inline int classify(const Kit& k, int start, int end) {
    const int n = std::min(end - start, int(0.06 * k.rate));
    double low = 0, lp = 0, total = 1e-12, diff = 0, prev = 0;
    const double a = 1 - std::exp(-2 * kPi * 140 / k.rate);
    for (int i = start; i < start + n; ++i) {
        const double x = 0.5 * (k.left[i] + k.right[i]);
        lp += (x - lp) * a; low += lp * lp; total += x * x; diff += (x - prev) * (x - prev); prev = x;
    }
    const double lowShare = low / total, bright = diff / total;       // bright: 0 (dull) .. 4 (nyquist)
    if (lowShare > 0.45) return 0;
    if (bright > 1.3) return 2;
    if (bright > 0.12) return 1;
    return 3;
}

// Transient detection: a jump of short-term energy over the recent average.
inline void autoSlice(Kit& k) {
    k.slices.clear();
    const int hop = std::max(1, int(k.rate * 0.005)), n = k.size();
    std::vector<double> e; double prevX = 0;
    for (int p = 0; p + hop <= n; p += hop) {
        double s = 0; for (int i = p; i < p + hop; ++i) { const double x = 0.5 * (k.left[i] + k.right[i]), d = x - prevX; prevX = x; s += x * x + d * d; }
        e.push_back(std::sqrt(s / hop));
    }
    std::vector<int> starts;
    for (int i = 0; i < int(e.size()); ++i) {
        double avg = 0; for (int j = std::max(0, i - 6); j < i; ++j) avg += e[j] / 6;
        if (e[i] > 0.04 && e[i] > avg * 1.7 + 0.02 && (starts.empty() || i * hop - starts.back() > int(0.07 * k.rate))) {
            int p = i * hop;                                             // step back to the attack
            for (int back = 0; back < hop && p > 0 && std::fabs(k.left[p]) + std::fabs(k.right[p]) > 0.01f; ++back) --p;
            starts.push_back(p);
        }
    }
    if (starts.empty()) starts.push_back(0);
    if (starts.size() > 64) starts.resize(64);
    for (size_t i = 0; i < starts.size(); ++i) {
        const int end = i + 1 < starts.size() ? starts[i + 1] : n;
        if (end - starts[i] > 32) k.slices.push_back({starts[i], end, classify(k, starts[i], end)});
    }
}

// Built-in breaks, synthesised so that nothing is sampled from a record.
inline std::shared_ptr<Kit> makeKit(int style, double rate = 44100) {
    auto k = std::make_shared<Kit>();
    static const char* names[3] = {"Dusty Funk", "Jungle Rush", "Boom Room"};
    static const char* grid[3] = {"K.h.S.hK.hKS.h.P", "K.hKS.hS.SKhS.hP", "K..hS..K.K.hS.hP"};
    const double bpm[3] = {98, 165, 86}, tune[3] = {1.0, 1.25, 0.82};
    k->name = names[style]; k->rate = rate;
    const int step = int(60.0 / bpm[style] / 4 * rate);
    k->left.assign(size_t(step) * 16, 0); k->right = k->left;
    Rng r(uint32_t(style) + 11);
    for (int s = 0; s < 16; ++s) {
        const char c = grid[style][s]; if (c == '.') continue;
        int len = 1; while (s + len < 16 && grid[style][s + len] == '.') ++len;
        const int lane = c == 'K' ? 0 : c == 'S' ? 1 : c == 'h' ? 2 : 3, total = step * len;
        double prev = 0, lp = 0;
        for (int i = 0; i < total; ++i) {
            const double t = i / rate, noise = r.next() * 2 - 1, hp = noise - prev; prev = noise;
            double x = 0;
            if (lane == 0) x = std::tanh(2.2 * std::sin(2 * kPi * tune[style] * (48 * t + 3.2 * (1 - std::exp(-t * 34))))) * std::exp(-t * 9) + 0.25 * noise * std::exp(-t * 300);
            if (lane == 1) { lp += (noise - lp) * 0.45; x = 0.75 * lp * std::exp(-t * 17) + 0.5 * std::sin(2 * kPi * 190 * tune[style] * t) * std::exp(-t * 24); }
            if (lane == 2) x = 0.4 * hp * std::exp(-t * 55);
            if (lane == 3) x = 0.55 * (std::sin(2 * kPi * 540 * tune[style] * t) + 0.6 * std::sin(2 * kPi * 807 * tune[style] * t)) * std::exp(-t * 20);
            x = std::round(x * 1800) / 1800 * std::min(1.0, (total - i) / (0.004 * rate));    // a bit of old sampler grit
            const size_t at = size_t(step) * s + i;
            k->left[at] = float(x); k->right[at] = float(x);
        }
        k->slices.push_back({step * s, step * s + total, lane});
    }
    conditionLoop(*k);
    return k;
}

// ---------------------------------------------------------------- pattern
struct Event {
    double beat = 0; int lane = 0, variant = 0; float vel = 0.9f, pan = 0, pitch = 0, slide = 0, length = 0.25f; bool reverse = false;
    bool operator==(const Event& o) const { return beat == o.beat && lane == o.lane && variant == o.variant && vel == o.vel && pan == o.pan && pitch == o.pitch && slide == o.slide && length == o.length && reverse == o.reverse; }
};
struct Pattern { int bars = 1; std::vector<Event> base, events; double beats() const { return bars * 4.0; } };

inline void sortEvents(std::vector<Event>& v) { std::stable_sort(v.begin(), v.end(), [](const Event& a, const Event& b) { return a.beat < b.beat; }); }
inline bool frozen(const Event& e, int barMask, int laneMask) { return (barMask >> int(e.beat / 4)) & 1 || (laneMask >> e.lane) & 1; }

// Ghost notes, velocity/pan variation, and a fill at the end of the last bar. Frozen bars and lanes stay as they are.
inline void magic(Pattern& p, uint32_t seed, int barMask, int laneMask, float amount) {
    Rng r(seed);
    std::vector<Event> out;
    for (auto& e : p.events) if (frozen(e, barMask, laneMask)) out.push_back(e);
    std::vector<Event> fresh;
    const double fillFrom = p.beats() - 1.0; const int fillType = r.below(3);
    for (Event e : p.base) {
        e.vel = float(std::clamp(e.vel * (1.0 + (r.next() - 0.5) * 0.35 * amount), 0.2, 1.0));
        if (e.lane >= 2) e.pan = float((r.next() - 0.5) * 1.2 * amount);
        if (e.beat < fillFrom || amount <= 0) fresh.push_back(e);
    }
    for (int i = 0; i < p.bars * 16; ++i) {                              // ghosts on empty 16ths
        const double beat = i * 0.25; const double roll = r.next(); const int lane = r.next() < 0.6 ? 1 : 2, variant = r.below(4);
        const bool taken = std::any_of(p.base.begin(), p.base.end(), [&](const Event& e) { return std::fabs(e.beat - beat) < 0.12 && e.lane <= 1; });
        if (!taken && beat < fillFrom && roll < 0.22 * amount) fresh.push_back({beat, lane, variant, float(0.18 + 0.2 * r.next()), 0, 0, 0, 0.25f, false});
    }
    if (amount > 0) {
        if (fillType == 0) for (int i = 0; i < 8; ++i) fresh.push_back({fillFrom + i * 0.125, 1, 0, 0.35f + 0.08f * i, 0, float(i * 0.5), 0, 0.125f, false});   // ratchet
        if (fillType == 1) for (int i = 0; i < 4; ++i) fresh.push_back({fillFrom + i * 0.25, i < 2 ? 0 : 1, i, 0.9f, 0, 0, 0, 0.25f, i % 2 == 1});           // reverse
        if (fillType == 2) { for (int i = 0; i < 6; ++i) fresh.push_back({fillFrom + i / 6.0, 3, i, 0.75f, (i % 2 ? 0.6f : -0.6f), 0, -7, 1.0f / 6, false}); }  // pitch slide
    }
    for (auto& e : fresh) if (!frozen(e, barMask, laneMask)) out.push_back(e);
    sortEvents(out); p.events = out;
}

// A new basic groove in the unfrozen parts.
inline void autoBeat(Pattern& p, uint32_t seed, int barMask, int laneMask) {
    Rng r(seed);
    std::vector<Event> base;
    for (auto& e : p.base) if (frozen(e, barMask, laneMask)) base.push_back(e);
    std::vector<Event> keep;
    for (auto& e : p.events) if (frozen(e, barMask, laneMask)) keep.push_back(e);
    std::vector<Event> made;
    const int kickA = r.below(3), kickB = r.below(3), hatStep = r.next() < 0.7 ? 2 : 1;
    for (int bar = 0; bar < p.bars; ++bar) {
        const double o = bar * 4.0;
        auto add = [&](int step, int lane, float vel, int variant) { made.push_back({o + step * 0.25, lane, variant, vel, 0, 0, 0, 0.25f, false}); };
        add(0, 0, 1.0f, 0); add(4, 1, 0.95f, 0); add(12, 1, 0.95f, 1);
        const int extra[3][2] = {{10, 7}, {6, 11}, {8, 10}};
        for (int s : extra[bar % 2 ? kickB : kickA]) add(s, 0, 0.85f, 1);
        for (int s = 0; s < 16; s += hatStep) add(s, 2, s % 4 == 0 ? 0.7f : 0.45f, s / 2 % 2);
        if (r.next() < 0.5) add(15, 3, 0.7f, r.below(3));
    }
    for (auto& e : made) if (!frozen(e, barMask, laneMask)) { base.push_back(e); keep.push_back(e); }
    sortEvents(base); sortEvents(keep); p.base = base; p.events = keep;
}

// Recorded hits (beats from the record start) -> a quantised loop.
inline Pattern quantise(const std::vector<Event>& hits, int bars, double grid) {
    Pattern p; p.bars = bars;
    for (Event e : hits) {
        e.beat = std::fmod(std::max(0.0, std::round(e.beat / grid) * grid), p.beats());
        const bool duplicate = std::any_of(p.base.begin(), p.base.end(), [&](const Event& o) { return o.lane == e.lane && std::fabs(o.beat - e.beat) < 1e-9; });
        if (!duplicate) p.base.push_back(e);
    }
    sortEvents(p.base); p.events = p.base;
    return p;
}

// ---------------------------------------------------------------- factory grooves
struct Groove { const char* name; int kit; int bpm; const char* hits; const char* hats; };
inline const std::vector<Groove>& grooves() {
    static const std::vector<Groove> list {
    {"Funk: Sunday Break", 0, 98, "K..S..KS..K.S..P", "h.h.h.h.h.h.h.h."},
    {"Funk: Pocket", 0, 94, "K...S..K.KK.S...", "hhHhhhHhhhHhhhHh"},
    {"Funk: Ghost Walk", 0, 102, "K..S.S.KS.K.S.S.", "h.h.h.h.h.h.h.h."},
    {"Funk: Two Step", 0, 104, "K...S.....K.S..P", "..h...h...h...h."},
    {"Funk: Late Night", 0, 86, "K......KK.S....P", "h.h.h.h.h.h.h.hh"},
    {"Funk: Breakdown", 0, 100, "K.K.S..K..K.S.TT", "h.h.h.h.h.h.h..."},
    {"Funk: Long Phrase", 0, 98, "K...S..K..K.S...K...S..KK.K.S.SS", "h.h.h.h.h.h.h.h.h.h.h.h.h.h.hhhh"},
    {"Jungle: Classic Roll", 1, 170, "K.K.S..S.SKKS..S", "h.h.h.h.h.h.h.h."},
    {"Jungle: Amen Run", 1, 168, "K.K.S..S.SK.S.S.K.K.S..S.SKKS.TT", "h.h.h.h.h.h.h.h.h.h.h.h.h.h.h..."},
    {"Jungle: Skitter", 1, 174, "K.....S..SK..S.P", "hhhhhhhhhhhhhhhh"},
    {"Jungle: Liquid", 1, 172, "K...S.....K.S...", "..h...h.h.h...h."},
    {"Jungle: Reverse Trip", 1, 166, "K.K.R...K.K.S..R", "h.h.h.h.h.h.h.h."},
    {"Jungle: Stutter", 1, 170, "K.TTS..K.KTTS.TT", "h...h...h...h..."},
    {"Boom: Golden Era", 2, 90, "K..K..S.K.K...S.", "h.h.h.h.h.h.h.h."},
    {"Boom: Head Nod", 2, 86, "K.....S...K...S.", "h.h.h.hhh.h.h.h."},
    {"Boom: Dusty Swing", 2, 88, "K..K..S..KK...SP", "h..hh..hh..hh..h"},
    {"Boom: Half Time", 2, 80, "K.......S.....K.", "h.h.h.h.h.h.h.h."},
    {"Boom: Basement", 2, 92, "KK....S.....K.S.", "h.h.H.h.h.h.H.h."},
    {"Electro: Four Floor", 2, 124, "K...K...K...K...", "..H...H...H...H."},
    {"Electro: Clap House", 0, 126, "K...S...K...S...", "hhHhhhHhhhHhhhHh"},
    {"Electro: Breaks 2000", 1, 130, "K..K..S...K.S...", "h.h.h.h.h.h.h.h."},
    {"Electro: DDR Challenge", 1, 140, "K.S.K.KSK.S.KKSP", "h.h.h.h.h.h.h.h."},
    {"Electro: Trap Hats", 2, 140, "K......KS.....K.", "h.h.h.hhh.h.hhhh"},
    {"Electro: Garage", 0, 132, "K..S....K.KS...P", "..h.h.....h.h..h"},
    };
    return list;
}
inline Pattern groovePattern(const Groove& g) {
    Pattern p; const std::string hits = g.hits, hats = g.hats; p.bars = int(hits.size()) / 16;
    for (size_t i = 0; i < hits.size(); ++i) {
        const double beat = i * 0.25; const int variant = int(i / 4) % 2;
        auto add = [&](double at, int lane, float vel, float length, bool reverse) { p.base.push_back({at, lane, variant, vel, 0, 0, 0, length, reverse}); };
        const char c = hits[i];
        if (c == 'K') add(beat, 0, i % 4 == 0 ? 1.0f : 0.85f, 0.25f, false);
        if (c == 'S') add(beat, 1, i % 8 == 4 ? 0.95f : 0.45f, 0.25f, false);
        if (c == 'R') add(beat, 1, 0.9f, 0.25f, true);
        if (c == 'T') { add(beat, 1, 0.55f, 0.125f, false); add(beat + 0.125, 1, 0.75f, 0.125f, false); }
        if (c == 'P') add(beat, 3, 0.7f, 0.25f, false);
        const char h = i < hats.size() ? hats[i] : '.';
        if (h != '.') add(beat, 2, h == 'H' ? 0.85f : i % 4 == 0 ? 0.65f : 0.42f, 0.25f, false);
    }
    sortEvents(p.base); p.events = p.base;
    return p;
}

// ---------------------------------------------------------------- playback
struct Options { bool choke = true, gate = false; float volume = 0.85f, duck = 0.5f; };

class Player {
public:
    Options options;
    void prepare(double sampleRate) { sr = sampleRate; stop(); }
    void stop() { for (auto& v : voices) v.on = false; duckGain = 1; }
    void release(int lane) { for (auto& v : voices) if (v.on && v.lane == lane && options.gate) v.fade = std::min(v.fade, 0.999); }
    // length in seconds; 0 = play the whole slice
    void trigger(const Kit& kit, const Event& e, double length) {
        const int index = kit.sliceFor(e.lane, e.variant); if (index < 0) return;
        const Slice s = kit.slices[size_t(index)];
        if (options.choke) for (auto& v : voices) if (v.on && v.lane == e.lane) v.fade = std::min(v.fade, 0.999);
        if (e.lane == 0 && e.vel > 0.5f) duckGain = 1.0 - 0.6 * options.duck;
        Voice* v = &voices[0];
        for (auto& c : voices) { if (!c.on) { v = &c; break; } if (c.age > v->age) v = &c; }
        *v = Voice{}; v->on = true; v->lane = e.lane; v->start = s.start; v->end = std::min(s.end, kit.size()); v->reverse = e.reverse;
        v->step = kit.rate / sr * std::pow(2.0, e.pitch / 12.0);                        // native speed: tempo never changes it
        v->slide = e.slide; v->pos = 0; v->vel = e.vel * e.vel * 0.85f + 0.15f * e.vel;
        v->panL = float(std::cos((e.pan + 1) * kPi / 4) * 1.41421356); v->panR = float(std::sin((e.pan + 1) * kPi / 4) * 1.41421356);
        v->gateLeft = options.gate && length > 0 ? int(length * sr) : -1;
    }
    // adds into the buffers. bend: live pitch bend in semitones
    void render(const Kit& kit, float* l, float* r, int n, double bend) {
        const double bendRatio = std::pow(2.0, bend / 12.0), duckBack = 1 - std::exp(-1.0 / (0.07 * sr));
        for (int i = 0; i < n; ++i) {
            duckGain += (1 - duckGain) * duckBack;
            for (auto& v : voices) if (v.on) {
                const double length = v.end - v.start;
                if (v.pos >= length - 1 || v.end > kit.size()) { v.on = false; continue; }
                const double p = v.reverse ? v.end - 1 - v.pos : v.start + v.pos;
                const int a = std::clamp(int(p), 0, kit.size() - 1), b = std::min(a + 1, kit.size() - 1); const float f = float(p - a);
                const double rate = v.step * std::pow(2.0, v.slide * std::min(1.0, v.age / (0.18 * sr)) / 12.0) * bendRatio;
                const double outLeft = (length - 1 - v.pos) / rate;                    // output samples to the slice end
                double g = std::min({1.0, (v.age + 1) / (0.002 * sr), outLeft / (0.004 * sr)});   // micro fades
                if (v.gateLeft == 0) v.fade = std::min(v.fade, 0.999);
                if (v.gateLeft > 0) --v.gateLeft;
                if (v.fade < 1) { v.fade -= 1.0 / (0.004 * sr); if (v.fade <= 0) { v.on = false; continue; } }
                g *= v.fade * v.vel * options.volume * (v.lane == 0 ? 1.0 : duckGain);
                l[i] += float((kit.left[a] + f * (kit.left[b] - kit.left[a])) * g * v.panL);
                r[i] += float((kit.right[a] + f * (kit.right[b] - kit.right[a])) * g * v.panR);
                v.pos += rate; ++v.age;
            }
        }
    }
    int active() const { int n = 0; for (auto& v : voices) n += v.on; return n; }
private:
    struct Voice { bool on = false, reverse = false; int lane = 0, start = 0, end = 0, age = 0, gateLeft = -1; double pos = 0, step = 1, fade = 1; float vel = 1, panL = 1, panR = 1, slide = 0; };
    std::array<Voice, 32> voices; double sr = 44100, duckGain = 1;
};

// Calls fn(event, sampleOffset) for every event that starts inside this block.
template <class Fn> void eventsInBlock(const Pattern& p, double beat, double beatsPerSample, int n, Fn fn) {
    const double L = p.beats(), from = beat - 1e-7, to = beat + n * beatsPerSample - 1e-7;
    for (const auto& e : p.events) {
        const double t = e.beat + std::ceil((from - e.beat) / L) * L;
        if (t < to) fn(e, std::clamp(int((t - beat) / beatsPerSample), 0, n - 1));
    }
}

// MIDI mapping: C5..F5 play the arrows, octaves above pick other slices, the octave below plays reversed.
inline bool noteToEvent(int note, Event& e) {
    for (int lane = 0; lane < kLanes; ++lane)
        for (int octave = -1; octave < 4; ++octave)
            if (note == kLaneNotes[lane] + 12 * octave) { e.lane = lane; e.variant = std::max(0, octave); e.reverse = octave < 0; return true; }
    return false;
}
inline int eventToNote(const Event& e) { return kLaneNotes[e.lane] + 12 * (e.reverse ? -1 : e.variant % 4); }
}
