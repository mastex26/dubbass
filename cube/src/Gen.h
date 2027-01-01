// CubeMIDI pattern generator. Plain C++17, deterministic from (settings, seed).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace cube {
enum Instrument { Synth, Bass, Lead, Hat, Piano, Chords, Guitar, Brass, Pad, kInstruments };
enum Genre { Phonk, Trap, Hyperpop, Cosmic, Rnb, Edm, Dnb, Breaks, kGenres };
enum Role { Melody, Rolls, Counter, Block, Space, Arp, kRoles };
constexpr int kScales = 7, kSteps = 16;

struct Settings {
    int instrument = Lead, genre = Phonk, key = 0, scale = 1, role = Melody, bars = 4;
    float density = 0.5f, complexity = 0.5f, swing = 0.0f, humanize = 0.2f;
    bool glide = true;
    uint32_t seed = 1;
};
struct Note { float start, len; int pitch, vel; bool slide; };        // start and len in quarter notes
using Notes = std::vector<Note>;

struct Rnd {
    uint32_t s;
    explicit Rnd(uint32_t seed) : s(seed * 2654435761u + 0x9e3779b9u) { if (!s) s = 1; for (int i = 0; i < 4; ++i) next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    int to(int n) { return n > 1 ? int(next() % uint32_t(n)) : 0; }
    bool chance(float p) { return uni() < p; }
};

inline const std::vector<int>& scaleNotes(int scale) {
    static const std::vector<int> s[kScales] = { {0,2,4,5,7,9,11}, {0,2,3,5,7,8,10}, {0,2,3,5,7,8,11}, {0,2,3,5,7,9,10}, {0,1,3,5,7,8,10}, {0,3,5,7,10}, {0,2,4,7,9} };
    return s[std::clamp(scale, 0, kScales - 1)];
}
inline const std::vector<int>& parentNotes(int scale) { return scaleNotes(scale == 5 ? 1 : scale == 6 ? 0 : scale); }   // chords need 7 notes
inline int degreePitch(const std::vector<int>& s, int root, int d) {
    const int n = int(s.size()), oct = d >= 0 ? d / n : -((-d + n - 1) / n);
    return root + 12 * oct + s[size_t(d - oct * n)];
}
inline bool inScale(const Settings& x, int pitch) {
    const int pc = ((pitch - x.key) % 12 + 12) % 12;
    for (int v : parentNotes(x.scale)) if (v == pc) return true;
    return false;
}
inline int registerOf(int instrument) {
    static const int r[kInstruments] = {60, 36, 72, 60, 60, 60, 48, 60, 60};
    return r[std::clamp(instrument, 0, int(kInstruments) - 1)];
}
inline std::array<int, 4> progression(int genre, uint32_t seed) {
    static const int p[kGenres][3][4] = {
        {{0,0,5,6}, {0,3,5,4}, {0,0,1,0}},  {{0,5,3,4}, {0,5,2,6}, {0,3,0,5}},
        {{0,4,5,3}, {3,4,2,5}, {5,3,0,4}},  {{0,2,5,3}, {0,6,3,5}, {5,2,3,0}},
        {{3,4,2,5}, {1,4,0,5}, {3,2,1,0}},  {{5,3,0,4}, {0,4,5,3}, {0,5,3,6}},
        {{0,6,5,6}, {0,3,6,2}, {0,5,6,0}},  {{0,3,0,4}, {0,6,3,0}, {0,1,3,4}}};
    Rnd r(seed ^ 0xC0DEu); const int* row = p[std::clamp(genre, 0, int(kGenres) - 1)][r.to(3)];
    return {row[0], row[1], row[2], row[3]};
}
inline const char* rhythmFor(int genre, Rnd& r) {                     // 16 steps: x = onset
    static const char* p[kGenres][4] = {
        {"x..x..x.x..x..x.", "x.xx..x.x.xx..x.", "x..x..x...x.x...", "xx.x..x.xx.x..x."},
        {"x.....x...x..x..", "x..x....x.x.....", "x.x...x.....x.x.", "x......xx...x..."},
        {"x.xxx.x.x.xxx.xx", "xx.xx.xx.xx.x.x.", "x.x.xx.xx.x.xxxx", "xxx.x.x.xxx.x..."},
        {"x.......x.......", "x.....x.....x...", "x...........x...", "x.........x....."},
        {"x..x..x....x..x.", ".x..x.x...x..x..", "x......x..x.x...", "x..x.....xx...x."},
        {"x.x.x.x.x.x.x.x.", "..x...x...x...x.", "x..x..x.x..x..x.", "x.xx.xx.x.xx.xx."},
        {"x.....x...x.....", "x..x......x..x..", "x...x.....x...x.", ".x....x...x..x.."},
        {"x..x..x...x..x..", "x.x....x.x..x...", "x...x..x..x...x.", "..x..x..x..x.x.."}};
    return p[std::clamp(genre, 0, int(kGenres) - 1)][r.to(4)];
}
inline float weight(int step) { return step == 0 ? 1.0f : step % 8 == 0 ? 0.9f : step % 4 == 0 ? 0.7f : step % 2 == 0 ? 0.45f : 0.2f; }

// onsets of one bar: genre template, thinned or filled by density, syncopated by complexity
inline std::vector<int> onsets(const char* tmpl, float density, float complexity, Rnd& r) {
    std::array<bool, kSteps> on{};
    for (int i = 0; i < kSteps; ++i) on[size_t(i)] = tmpl[i] == 'x';
    for (int i = 1; i < kSteps; ++i) {
        const float w = weight(i);
        if (on[size_t(i)]) { if (density < 0.5f && r.chance((0.5f - density) * 1.8f * (1.1f - w))) on[size_t(i)] = false; }
        else if (density > 0.5f && r.chance((density - 0.5f) * 1.5f * (0.35f + w))) on[size_t(i)] = true;
    }
    for (int i = 4; i < kSteps; i += 2)
        if (on[size_t(i)] && !on[size_t(i - 1)] && r.chance(complexity * 0.25f)) { on[size_t(i)] = false; on[size_t(i - 1)] = true; }
    std::vector<int> out;
    for (int i = 0; i < kSteps; ++i) if (on[size_t(i)]) out.push_back(i);
    if (out.empty()) out.push_back(0);
    return out;
}

struct Builder {
    const Settings& x; Notes notes;
    int root() const { return registerOf(x.instrument) + x.key - (x.key > 7 ? 12 : 0); }
    void add(float start, float len, int pitch, int vel, bool slide = false) {
        while (pitch > 103) pitch -= 12; while (pitch < 24) pitch += 12;
        notes.push_back({start, len, pitch, std::clamp(vel, 1, 127), slide});
    }

    void hats(int bar, Rnd& r) {
        const float b = bar * 4.0f; const int pitch = 60;
        float grid = x.genre == Cosmic || x.density < 0.25f ? 0.5f : 0.25f;
        if (x.density > 0.75f && (x.genre == Dnb || x.genre == Hyperpop || x.genre == Edm)) grid = 0.25f;
        const bool lastBar = (bar % 4) == 3 || (x.bars == 2 && bar == 1);
        for (float t = 0; t < 3.999f;) {
            const bool beatStart = std::fabs(t - std::floor(t)) < 0.01f || std::fabs(t - std::floor(t) - 0.5f) < 0.01f;
            const float rollP = (x.role == Rolls ? 0.35f : 0.12f) * (0.3f + x.complexity * 1.4f) * (lastBar && t >= 3 ? 2.2f : 1.0f);
            if (beatStart && t <= 3.5f && r.chance(rollP)) {
                const int kind = r.to(4);                                 // 32nds, triplets, 24ths, pitched 32nds
                const float step = kind == 1 ? 1.0f / 6 : kind == 2 ? 1.0f / 12 : 0.125f;
                const int count = int(std::lround(0.5f / step));
                const int bend = kind == 3 || x.complexity > 0.7f ? (r.chance(0.5f) ? 1 : -1) : 0;
                for (int i = 0; i < count; ++i) add(b + t + i * step, step * 0.9f, pitch + bend * i, 55 + 55 * (i + 1) / count);
                t += 0.5f; continue;
            }
            const bool accent = std::fabs(t - std::floor(t + 0.01f)) < 0.01f;
            const bool skip = !accent && r.chance(std::max(0.0f, 0.55f - x.density) + (x.genre == Breaks ? 0.15f : 0.0f));
            if (!skip) add(b + t, grid * 0.8f, pitch, accent ? 108 : 70 + r.to(20));
            t += grid;
        }
    }

    std::vector<int> chordAt(int degree, int centre, bool seventh) const {
        const auto& s = parentNotes(x.scale);
        std::vector<int> c;
        for (int i = 0; i < (seventh ? 4 : 3); ++i) {
            int p = degreePitch(s, x.key + 12 * (centre / 12), degree + 2 * i);
            while (p < centre - 5) p += 12; while (p > centre + 8) p -= 12;   // inversion nearest the centre
            c.push_back(p);
        }
        std::sort(c.begin(), c.end());
        return c;
    }

    void chords(int bar, int degree, Rnd& r) {
        const float b = bar * 4.0f;
        const bool space = x.role == Space || x.instrument == Pad && x.genre == Cosmic;
        const bool seventh = x.genre == Rnb || x.genre == Cosmic || x.complexity > 0.65f;
        const int centre = std::max(registerOf(x.instrument), 55) + 2;
        auto c = chordAt(degree, centre, seventh);
        if (x.instrument == Bass) {                                       // bass plays the root and octave
            const int p = degreePitch(parentNotes(x.scale), root(), degree);
            const auto on = onsets(x.genre == Cosmic ? "x.......x......." : "x.....x...x.....", x.density, x.complexity, r);
            for (size_t i = 0; i < on.size(); ++i) {
                const int end = i + 1 < on.size() ? on[i + 1] : kSteps;
                add(b + on[i] * 0.25f, (end - on[i]) * 0.24f, p + (i % 3 == 2 ? 12 : 0), i == 0 ? 112 : 92);
            }
            return;
        }
        if (space) {
            for (size_t i = 0; i < c.size(); ++i) add(b + 0.06f * float(i) * x.complexity, 4.12f - 0.06f * float(i), c[i], 62 + int(i) * 6);
            add(b, 4.0f, c[0] - 12, 70);
            if (x.density > 0.3f) {                                       // a slow voice moving on top
                int top = c.back() + 12; const auto& s = parentNotes(x.scale);
                for (float t = x.density > 0.7f ? 1.0f : 2.0f; t < 4; t += x.density > 0.7f ? 1.0f : 1.5f) {
                    const int p = degreePitch(s, x.key + 12 * (top / 12), degree + 2 * r.to(4) + (r.chance(x.complexity * 0.5f) ? 1 : 0));
                    add(b + t, std::min(1.6f, 4 - t), p, 55 + r.to(25), x.glide);
                }
            }
            return;
        }
        static const char* stabs[kGenres] = {"x..x..x.........", "x.........x.....", "x..x..x..x..x.x.", "x...............", "x......x..x.....", "..x...x...x...x.", "x.....x.........", "x..x......x..x.."};
        const char* tmpl = x.density < 0.3f ? "x..............." : stabs[x.genre];
        const auto on = onsets(tmpl, x.density < 0.3f ? 0.5f : x.density * 0.8f + 0.1f, x.complexity * 0.6f, r);
        const bool shortStab = x.genre == Phonk || x.genre == Edm || x.genre == Hyperpop;
        for (size_t i = 0; i < on.size(); ++i) {
            const int end = i + 1 < on.size() ? on[i + 1] : kSteps;
            float len = (end - on[i]) * 0.25f; if (shortStab) len = std::min(len * 0.8f, 0.6f);
            const bool down = x.instrument == Guitar && on[i] % 4 != 0;
            for (size_t v = 0; v < c.size(); ++v) {
                const float strum = x.instrument == Guitar ? 0.022f * float(down ? c.size() - 1 - v : v) : 0.0f;
                add(b + on[i] * 0.25f + strum, std::max(0.1f, len - strum - 0.02f), c[v], (i == 0 ? 96 : 80) + r.to(10) - int(v) * 2);
            }
        }
        if (x.instrument == Piano) add(b, 3.8f, c[0] - 12, 85);
    }

    void arp(int bar, int degree, Rnd& pattern, Rnd& r) {
        const float b = bar * 4.0f;
        auto c = chordAt(degree, registerOf(x.instrument), x.genre == Rnb || x.genre == Cosmic || x.complexity > 0.6f);
        std::vector<int> pool;
        const int octaves = x.instrument == Bass ? 1 : 1 + int(x.complexity * 2.4f);
        for (int o = 0; o < octaves; ++o) for (int p : c) pool.push_back(p + 12 * o);
        const float step = x.density < 0.3f ? 0.5f : x.density < 0.72f ? 0.25f : x.density < 0.9f ? 1.0f / 6 : 0.125f;
        const int shape = pattern.to(4), n = int(pool.size());
        int i = 0;
        for (float t = 0; t < 3.999f; t += step, ++i) {
            int k = i % n;
            if (shape == 1) k = n - 1 - k;
            if (shape == 2) { const int cycle = std::max(1, 2 * n - 2); k = i % cycle; if (k >= n) k = cycle - k; }
            if (shape == 3) k = (i * 3 + (i / 4)) % n;
            if (x.complexity > 0.5f && r.chance((x.complexity - 0.5f) * 0.25f)) continue;
            add(b + t, step * (x.genre == Cosmic ? 1.4f : 0.85f), pool[size_t(k)], (std::fabs(t - std::floor(t)) < 0.01f ? 104 : 76) + r.to(12));
        }
    }

    // melody: a motif in chord-relative scale steps, answered and developed bar by bar
    void melody(int bar, int degree, uint32_t motifSeed, Rnd& r) {
        const float b = bar * 4.0f;
        const auto& s = scaleNotes(x.scale);
        const auto& parent = parentNotes(x.scale);
        const bool counter = x.role == Counter, rolls = x.role == Rolls;
        const bool answer = bar % 2 == 1, climax = x.bars >= 4 && bar % 4 == 3;
        Rnd motif(motifSeed);
        const char* tmpl = rhythmFor(x.genre, motif);
        float dens = x.density;
        if (x.instrument == Bass) dens *= 0.8f; if (counter) dens *= 0.55f; if (x.instrument == Pad) dens *= 0.4f;
        auto on = onsets(tmpl, dens, x.complexity, motif);
        if (answer || climax) {                                           // same opening, new ending
            auto other = onsets(tmpl, dens + (climax ? 0.18f : 0.0f), x.complexity, r);
            on.erase(std::remove_if(on.begin(), on.end(), [](int v) { return v >= 10; }), on.end());
            for (int v : other) if (v >= 10) on.push_back(v);
        }
        const int chordRoot = degreePitch(parent, x.key + 12 * (registerOf(x.instrument) / 12), degree);
        int base = 0; int best = 1000;                                    // scale step closest to the chord root
        for (int d = -8; d <= 14; ++d) { const int p = degreePitch(s, root(), d); if (std::abs(p - chordRoot) < best) { best = std::abs(p - chordRoot); base = d; } }
        int pos = motif.to(3) * 2;
        const int span = x.instrument == Bass ? 4 : 5 + int(x.complexity * 5);
        for (size_t i = 0; i < on.size(); ++i) {
            const int step = on[i], end = i + 1 < on.size() ? on[i + 1] : kSteps;
            Rnd& src = step >= 10 && (answer || climax) ? r : motif;
            const int move = src.chance(x.complexity * 0.35f) ? (src.chance(0.5f) ? 1 : -1) * (2 + src.to(3)) : src.to(3) - 1;
            pos += move;
            if (pos > span) pos = span - 2; if (pos < -3) pos = -1;
            int d = base + (counter ? 2 + pos / 2 : pos);
            if (x.instrument == Bass) d = base + (src.chance(0.6f) ? 0 : pos % 5);
            int p = degreePitch(s, root(), d);
            if (step % 4 == 0) {                                          // strong beats land on chord tones
                const auto c = chordAt(degree, p, false);
                int near = c[0]; for (int v : c) if (std::abs(v - p) < std::abs(near - p)) near = v;
                p = near;
            }
            const bool last = i + 1 == on.size();
            if (last && (climax || (answer && x.bars == 2))) p = degreePitch(parent, x.key + 12 * (registerOf(x.instrument) / 12), 0);
            else if (x.instrument == Bass && src.chance(x.complexity * 0.25f)) p += 12;
            float len = (end - step) * 0.25f;
            const bool slide = x.glide && i > 0 && (x.instrument == Bass || x.instrument == Lead || x.instrument == Synth) && src.chance(0.16f + 0.2f * x.complexity);
            const bool legato = slide || x.genre == Cosmic || x.instrument == Pad || x.instrument == Brass;
            if (!legato) len *= x.genre == Phonk || x.genre == Hyperpop || x.genre == Edm ? 0.7f : 0.9f;
            if (slide && !notes.empty()) { auto& prev = notes.back(); prev.len = std::max(prev.len, b + step * 0.25f - prev.start + 0.08f); }
            const int vel = int(70 + 45 * weight(step)) + src.to(9) - (counter ? 12 : 0);
            if ((rolls || x.complexity > 0.75f) && end - step >= 2 && src.chance(rolls ? 0.35f * (0.4f + x.complexity) : 0.08f)) {
                const float sub = src.chance(0.35f) ? 1.0f / 6 : 0.125f;
                const int count = std::max(2, int(0.5f / sub));
                for (int k = 0; k < count; ++k) add(b + step * 0.25f + k * sub, sub * 0.85f, p + (x.instrument == Lead && k % 2 ? 12 : 0), vel - 25 + 25 * k / count);
                if (len > 0.55f) add(b + step * 0.25f + 0.5f, len - 0.5f, p, vel);
            } else add(b + step * 0.25f, std::max(0.1f, len), p, vel, slide);
        }
    }
};

inline void tidy(Notes& n, float length) {
    n.erase(std::remove_if(n.begin(), n.end(), [&](const Note& a) { return a.start >= length - 0.02f || a.start < 0; }), n.end());
    std::stable_sort(n.begin(), n.end(), [](const Note& a, const Note& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    Notes out;
    for (auto a : n) {
        a.len = std::min(a.len, length - a.start);
        bool dup = false;
        for (auto& b : out) if (b.pitch == a.pitch) {
            if (std::fabs(b.start - a.start) < 0.03f) dup = true;
            else if (b.start + b.len > a.start) b.len = a.start - b.start - 0.005f;
        }
        if (!dup && a.len > 0.02f) out.push_back(a);
    }
    n.swap(out);
}

inline void feel(Notes& n, const Settings& x, uint32_t seed) {
    Rnd r(seed ^ 0xFEE1u);
    for (auto& a : n) {
        const float sixteenth = a.start * 4; const int k = int(std::lround(sixteenth));
        if (std::fabs(sixteenth - float(k)) < 0.01f && (k & 1)) a.start += x.swing * 0.09f;
        if (x.humanize > 0) {
            if (a.start > 0.05f) a.start += (r.uni() - 0.5f) * 0.05f * x.humanize;
            a.vel = std::clamp(a.vel + int((r.uni() - 0.5f) * 36 * x.humanize), 1, 127);
        }
    }
}

// locked bars keep their notes from the previous pattern
inline Notes generate(const Settings& x, const Notes& previous = {}, uint32_t locked = 0) {
    Builder b{x, {}};
    const int bars = std::clamp(x.bars, 1, 8);
    const auto prog = progression(x.genre, x.seed);
    for (int bar = 0; bar < bars; ++bar) {
        if (locked >> bar & 1) continue;
        const int degree = prog[size_t(bar % 4)];
        Rnd r(x.seed * 31 + uint32_t(bar) * 7919u + 5);
        Rnd pattern(x.seed + 77);
        if (x.instrument == Hat) b.hats(bar, r);
        else if (x.role == Block || x.role == Space) b.chords(bar, degree, r);
        else if (x.role == Arp) b.arp(bar, degree, pattern, r);
        else if (x.instrument == Chords && x.role == Melody) b.chords(bar, degree, r);
        else b.melody(bar, degree, x.seed + 1000, r);
    }
    feel(b.notes, x, x.seed);
    for (auto& a : previous) { const int bar = int((a.start + 0.06f) / 4); if (bar < bars && (locked >> bar & 1)) b.notes.push_back(a); }
    tidy(b.notes, bars * 4.0f);
    return b.notes;
}

// light variation: touch 15-20% of the notes, keep the motif
inline Notes mutate(const Settings& x, Notes n, uint32_t seed, uint32_t locked = 0) {
    Rnd r(seed);
    std::vector<size_t> free;
    for (size_t i = 0; i < n.size(); ++i) if (!(locked >> int((n[i].start + 0.06f) / 4) & 1)) free.push_back(i);
    if (free.empty()) return n;
    const int changes = std::max(1, int(std::lround(free.size() * 0.18)));
    Notes extra;
    for (int c = 0; c < changes && !free.empty(); ++c) {
        const size_t at = size_t(r.to(int(free.size()))); Note& a = n[free[at]]; free.erase(free.begin() + long(at));
        const int kind = x.instrument == Hat ? 1 + r.to(3) : r.to(4);
        if (kind == 0) {
            const int dir = r.chance(0.5f) ? 1 : -1; int p = a.pitch + dir, steps = 1 + r.to(2);
            while (steps > 0 && p > 12 && p < 108) { if (inScale(x, p)) --steps; if (steps > 0) p += dir; }
            a.pitch = p;
        } else if (kind == 1) a.vel = std::clamp(a.vel + (r.chance(0.5f) ? 22 : -22), 30, 127);
        else if (kind == 2 && a.len >= 0.2f) { a.len *= 0.5f; extra.push_back({a.start + a.len, a.len, a.pitch, std::max(1, a.vel - 15), false}); }
        else if (a.start > 0.1f) { a.start += (r.chance(0.5f) ? 0.25f : -0.25f); }
    }
    n.insert(n.end(), extra.begin(), extra.end());
    tidy(n, x.bars * 4.0f);
    return n;
}

// ---- MIDI events (shared by live output, preview and the .mid file)
struct Event { double beat; uint8_t status, d1, d2; };
inline std::vector<Event> events(const Settings& x, const Notes& notes) {
    std::vector<Event> ev;
    const double length = x.bars * 4.0;
    const bool mono = x.glide && (x.instrument == Bass || x.instrument == Lead || x.instrument == Synth) && (x.role == Melody || x.role == Rolls || x.role == Counter);
    bool anySlide = false;
    const Note* prev = nullptr;
    for (auto& a : notes) {
        const double off = std::min(length - 0.001, double(a.start + a.len));
        ev.push_back({a.start, 0x90, uint8_t(a.pitch), uint8_t(a.vel)});
        ev.push_back({off, 0x80, uint8_t(a.pitch), 0});
        if (mono && a.slide && prev != nullptr) {                          // bend up or down into the note (range +-2)
            anySlide = true;
            const int from = std::clamp(prev->pitch - a.pitch, -2, 2);
            ev.push_back({std::max(0.0, a.start - 0.002), 0xB0, 65, 127});
            for (int i = 0; i <= 6; ++i) {
                const int bend = std::clamp(8192 + int(from * 4096.0 * (1.0 - i / 6.0)), 0, 16383);
                ev.push_back({a.start + i * 0.03, 0xE0, uint8_t(bend & 127), uint8_t(bend >> 7)});
            }
            ev.push_back({std::min(length - 0.002, a.start + 0.2), 0xB0, 65, 0});
        }
        prev = &a;
    }
    if (anySlide) ev.push_back({0.0, 0xB0, 5, 40});                        // portamento time
    if (x.role == Space || x.instrument == Pad)                            // mod wheel breathes once per bar
        for (int i = 0; i < x.bars * 16; ++i) ev.push_back({i * 0.25, 0xB0, 1, uint8_t(64 - 50 * std::cos(i * 6.2831853 / 16))});
    std::stable_sort(ev.begin(), ev.end(), [](const Event& a, const Event& b) {
        if (a.beat != b.beat) return a.beat < b.beat;
        return (a.status == 0x80) > (b.status == 0x80);
    });
    return ev;
}

inline std::string pack(const Notes& n) {
    std::string s;
    for (auto& a : n) s += std::to_string(int(std::lround(a.start * 960))) + "," + std::to_string(int(std::lround(a.len * 960))) + "," + std::to_string(a.pitch) + "," + std::to_string(a.vel) + "," + (a.slide ? "1" : "0") + ";";
    return s;
}
inline Notes unpack(const std::string& s) {
    Notes n; int v[5] = {0}, k = 0, cur = 0; bool digits = false;
    for (char c : s) {
        if (c >= '0' && c <= '9') { cur = std::min(1000000, cur * 10 + (c - '0')); digits = true; }
        else if (c == ',' || c == ';') {
            if (k < 5 && digits) v[k++] = cur; cur = 0; digits = false;
            if (c == ';') { if (k == 5 && n.size() < 4000 && v[2] < 128 && v[0] < 960 * 32) n.push_back({v[0] / 960.0f, std::max(1, v[1]) / 960.0f, v[2], std::clamp(v[3], 1, 127), v[4] != 0}); k = 0; }
        }
    }
    return n;
}
}
