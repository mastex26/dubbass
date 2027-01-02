#include "../src/Presets.h"
#include <cstdio>
#include <memory>
using namespace chrono_fx;
static int fails = 0;
static void check(bool ok, const char* what, double v = 0) { if (!ok) { std::printf("FAIL %s (%g)\n", what, v); ++fails; } }
// a little loop: kick on beats, hats, a held chord
static void music(std::vector<float>& l, std::vector<float>& r, double sr, double seconds) {
    pc::Rng rng; const double beat = sr * 60 / 128;
    for (int i = 0; i < int(seconds * sr); ++i) {
        const double b = std::fmod(double(i), beat) / sr, h = std::fmod(double(i), beat / 4) / sr, t = i / sr;
        const float kick = float(std::sin(2 * pc::kPi * (50 * b + 3 * (1 - std::exp(-b * 30)))) * std::exp(-b * 9)) * 0.5f;
        const float hat = rng.bi() * float(std::exp(-h * 90)) * 0.12f;
        const float chord = float(std::sin(2 * pc::kPi * 220 * t) + std::sin(2 * pc::kPi * 277 * t) + std::sin(2 * pc::kPi * 330 * t)) * 0.07f;
        l.push_back(kick + hat + chord); r.push_back(kick + hat * 0.6f + chord);
    }
}
int main() {
    const double sr = 48000;
    std::vector<float> l0, r0; music(l0, r0, sr, 8);
    check(factory().size() >= 60, "60+ presets", double(factory().size()));
    for (auto& p : factory()) {
        for (bool hq : {false, true}) {
            auto e = std::make_unique<Engine>(); e->prepare(sr, hq); e->set(valuesFor(p)); const auto pat = Patterns::parse(p.patterns);
            check(pat.text() == p.patterns, "pattern text round trip");
            auto l = l0, r = r0; float peak = 0, change = 0; bool finite = true;
            for (int at = 0; at + 512 <= int(l.size()); at += 512) e->process(l.data() + at, r.data() + at, 512, 128, at * 128 / (60 * sr), pat);
            double diff = 0, total = 0;
            for (size_t i = 64; i < l.size() - 512; ++i) { if (!std::isfinite(l[i]) || !std::isfinite(r[i])) finite = false; peak = std::max({peak, std::fabs(l[i]), std::fabs(r[i])}); const double d = l[i] - l0[i - size_t(e->latency())] * 0.98; diff += d * d; total += l[i] * l[i]; }
            check(finite && peak <= 0.967f, p.name, peak);
            const double rms = std::sqrt(total / double(l.size()));
            check(rms > 0.04, p.name, rms);
            if (std::sqrt(diff / double(l.size())) <= 0.02) std::printf("weak: %s\n", p.name);
            check(std::sqrt(diff / double(l.size())) > 0.02, "does something", std::sqrt(diff / double(l.size())));
            (void) change;
            std::vector<float> zl(512), zr(512); float tail = 1;
            for (int k = 0; k < int(40 * sr / 512) && !e->sleeping(); ++k) { std::fill(zl.begin(), zl.end(), 0.0f); std::fill(zr.begin(), zr.end(), 0.0f); e->process(zl.data(), zr.data(), 512, 128, -1, pat); tail = std::max(std::fabs(zl[0]), std::fabs(zr[0])); }
            check(e->sleeping(), p.name, tail);
        }
    }
    { // nothing painted, nothing switched on: the signal passes untouched (only the limiter delay)
        auto e = std::make_unique<Engine>(); e->prepare(sr, true); Values v = valuesFor(factory()[0]); for (int m = 0; m < kModules; ++m) v[size_t(param(m, On))] = 0;
        e->set(v); auto l = l0, r = r0; Patterns pat; e->process(l.data(), r.data(), int(l.size()), 128, 0, pat);
        const int d = e->latency(); double worst = 0; for (size_t i = size_t(d); i < l.size(); ++i) worst = std::max(worst, std::fabs(double(l[i]) - l0[i - size_t(d)] * 0.98));
        check(worst < 0.001, "bypass is clean", worst);
    }
    { // every module in every mode, fully painted, extreme settings, short fades
        for (int m = 0; m < kModules; ++m) for (int mode = 0; mode < int(params()[size_t(param(m, Mode))].hi) + 1; ++mode) for (float edge : {0.0f, 1.0f}) {
            Values v = valuesFor(factory()[0]); for (int k = 0; k < kModules; ++k) v[size_t(param(k, On))] = 0;
            v[size_t(param(m, On))] = 1; v[size_t(param(m, Mode))] = float(mode); v[size_t(param(m, Amount))] = 1; v[size_t(param(m, Tone))] = edge; v[size_t(param(m, Speed))] = edge * 2;
            v[Attack] = 0.5f; v[Release] = 1; v[Output] = 1;
            Patterns pat; for (int i = 0; i < 16; ++i) pat.v[size_t(m)][size_t(i)] = (i % 3) ? 1.0f : 0.0f;
            auto e = std::make_unique<Engine>(); e->prepare(44100, edge > 0.5f); e->set(v); auto l = l0, r = r0;
            e->process(l.data(), r.data(), 44100 * 3, 174, -1, pat);
            bool ok = true; double total = 0; for (int i = 0; i < 44100 * 3; ++i) { if (!std::isfinite(l[size_t(i)]) || std::fabs(l[size_t(i)]) > 0.967f) ok = false; total += l[size_t(i)] * l[size_t(i)]; }
            check(ok && total > 1, params()[size_t(param(m, Mode))].name, mode);
        }
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
