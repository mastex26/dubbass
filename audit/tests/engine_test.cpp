#include "../src/Analyzer.h"
#include <cstdio>
#include <cstdlib>
using namespace audit;
static int fails = 0;
static void check(bool ok, const char* what, double v = 0) { if (!ok) { std::printf("FAIL %s (%g)\n", what, v); ++fails; } }
static float noise() { return float(std::rand()) / float(RAND_MAX) * 2 - 1; }
struct Audio { std::vector<float> l, r; };
// kick, snare, hats, bass and pink-ish pads: a reasonably balanced loop
static Audio good(double sr, double seconds) {
    Audio a; std::srand(7); const double beat = sr * 0.5;
    double pink[2][3] = {{0}};
    Biquad padCut[2] = {Biquad::highpass(160, sr), Biquad::highpass(160, sr)}, drumCut = Biquad::lowpass(3500, sr), hatCut = Biquad::highpass(6000, sr);
    for (int i = 0; i < int(seconds * sr); ++i) {
        const double t = i / sr, b = std::fmod(double(i), beat) / sr, h = std::fmod(double(i), beat / 2) / sr, s = std::fmod(double(i) + beat, beat * 2) / sr;
        const float kick = float(std::sin(2 * kPi * (50 * b + 2.5 * (1 - std::exp(-b * 35)))) * std::exp(-b * 10)) * 0.3f;
        const float snare = float(drumCut.run(noise())) * float(std::exp(-s * 22)) * 0.14f, hat = float(hatCut.run(noise())) * float(std::exp(-h * 80)) * 0.015f;
        const float bass = float(std::sin(2 * kPi * 55 * t)) * 0.06f * float(std::min(1.0, b * 6));
        float pad[2];
        for (int c = 0; c < 2; ++c) { const double w = noise(); pink[c][0] = 0.99765 * pink[c][0] + w * 0.099046; pink[c][1] = 0.963 * pink[c][1] + w * 0.2965164; pink[c][2] = 0.57 * pink[c][2] + w * 1.0526913; pad[c] = float(pink[c][0] + pink[c][1] + pink[c][2] + w * 0.1848) * 0.045f; pad[c] = float(padCut[c].run(pad[c])); }
        const float m = kick + snare + hat + bass;
        a.l.push_back(m + pad[0]); a.r.push_back(m + pad[1]);
    }
    return a;
}
static std::vector<Candle> run(const Audio& a, double sr, Profile p = {}) {
    Analyzer an; an.prepare(sr); an.setProfile(p); std::vector<Candle> out;
    for (size_t at = 0; at + 512 <= a.l.size(); at += 512) an.push(a.l.data() + at, a.r.data() + at, 512, 120, double(at) * 2 / sr, [&](const Candle& c) { out.push_back(c); });
    return out;
}
static double mean(const std::vector<Candle>& c) { double s = 0; for (auto& x : c) s += x.score; return c.empty() ? 0 : s / c.size(); }
static bool has(const std::vector<Candle>& c, int issue) { int n = 0; for (auto& x : c) if (x.points[size_t(issue)] > 0) ++n; return n > int(c.size()) / 2; }
static void show(const char* name, const std::vector<Candle>& c) {
    if (c.empty()) { std::printf("%s: nothing\n", name); return; }
    const auto& x = c.back();
    std::printf("%-10s score %5.1f  lufs %6.1f tp %5.1f crest %4.1f corr %5.2f low %6.1f genre %d |", name, mean(c), x.lufs, x.truePeak, x.crest, x.corr, x.lowSide, x.genre);
    for (int i = 0; i < kIssues; ++i) if (x.points[size_t(i)] > 0) std::printf(" %d:%.1f(%.1f)", i, x.points[size_t(i)], x.value[size_t(i)]);
    std::printf("\n");
}
int main() {
    const double sr = 48000;
    const auto base = good(sr, 8);
    const auto g = run(base, sr); show("good", g);
    check(g.size() >= 7, "candles", double(g.size())); check(mean(g) > 55 && mean(g) < 98, "good mix scores well", mean(g));
    {
        auto a = base; for (auto* ch : {&a.l, &a.r}) for (auto& v : *ch) v = std::clamp(v * 5, -1.0f, 1.0f);
        const auto c = run(a, sr); show("clipped", c); check(has(c, Clipping), "clipping found"); check(has(c, Squashed), "squashed found"); check(mean(c) < 20, "clipped scores low", mean(c));
    }
    {
        auto a = base; for (auto& v : a.r) v = -v; for (size_t i = 0; i < a.r.size(); ++i) a.r[i] = -a.l[i] * 0.9f;
        const auto c = run(a, sr); show("antiphase", c); check(has(c, AntiPhase), "anti-phase found"); check(mean(c) < 40, "anti-phase scores low", mean(c));
    }
    {
        auto a = base; Biquad f = Biquad::lowpass(450, sr, 2), h = Biquad::highpass(180, sr, 2), f2 = f, h2 = h;
        for (size_t i = 0; i < a.l.size(); ++i) { a.l[i] = std::clamp(a.l[i] * 0.6f + float(h.run(f.run(a.l[i]))) * 2.5f, -0.9f, 0.9f); a.r[i] = std::clamp(a.r[i] * 0.6f + float(h2.run(f2.run(a.r[i]))) * 2.5f, -0.9f, 0.9f); }
        const auto c = run(a, sr); show("muddy", c); check(has(c, Mud), "mud found"); check(mean(c) < mean(g) - 10, "mud costs", mean(c));
    }
    {
        auto a = base; for (size_t i = 0; i < a.l.size(); ++i) { const float w = float(std::sin(2 * kPi * 45 * i / sr)) * 0.2f; a.l[i] += w; a.r[i] -= w; }
        const auto c = run(a, sr); show("widesub", c); check(has(c, WideSub), "wide sub found");
    }
    {
        auto a = base; for (size_t i = 0; i < a.l.size(); ++i) { const float w = float(std::sin(2 * kPi * 2600 * i / sr)) * 0.25f; a.l[i] += w; a.r[i] += w; }
        const auto c = run(a, sr); show("whistle", c); check(has(c, Resonance), "resonance found"); check(std::fabs(c.back().value[Resonance] - 2600) < 30, "resonance frequency", c.back().value[Resonance]);
    }
    { // meters: a full-scale 997 Hz sine in both channels reads about -0.7 LUFS; inter-sample peaks are seen
        Audio a; for (int i = 0; i < 48000 * 3; ++i) { const float v = float(std::sin(2 * kPi * 997 * i / sr)) * 0.5f; a.l.push_back(v); a.r.push_back(v); }
        const auto c = run(a, sr); check(std::fabs(c.back().lufs - (-6.0f)) < 0.3f, "lufs", c.back().lufs); check(std::fabs(c.back().truePeak + 6.02f) < 0.2f, "true peak", c.back().truePeak);
        Audio q; for (int i = 0; i < 48000 * 3; ++i) { const float v = float(std::sin(kPi * 0.5 * i + kPi * 0.25)); q.l.push_back(v); q.r.push_back(v); }
        const auto d = run(q, sr); check(d.back().truePeak > -0.3f, "inter-sample peak", d.back().truePeak);
    }
    { Audio z; z.l.assign(48000 * 3, 0); z.r.assign(48000 * 3, 0); check(run(z, sr).empty(), "silence is skipped"); }
    check(run(good(44100, 4), 44100).size() >= 3, "44.1 kHz");
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
