#include "../src/Presets.h"
#include <cstdio>
#include <string>
using namespace dust;
static int fails = 0;
static void check(bool ok, const char* what, double v = 0) { if (!ok) { std::printf("FAIL %s (%g)\n", what, v); ++fails; } }
static float peakOf(const std::vector<float>& x, size_t a, size_t b) { float p = 0; for (size_t i = a; i < b && i < x.size(); ++i) { if (!std::isfinite(x[i])) return 1e9f; p = std::max(p, std::fabs(x[i])); } return p; }
int main() {
    const double sr = 44100;
    for (auto& p : factory()) {
        const Values v = valuesFor(p); const std::string cat = p.category;
        for (int m = 0; m < kModules; ++m) {
            if (m == Atmos) continue;
            const Clip c = renderClip(v, Module(m), 128, sr); const float pk = peakOf(c.l, 0, c.l.size());
            check(pk <= 0.967f, p.name, pk);
            if ((cat == "Risers" && m == Riser) || (cat == "Impacts" && m == Impact) || (cat == "Fills" && m == Fill)) check(pk > 0.15f, p.name, pk);
        }
        auto u = std::make_unique<Unit>(); u->engine.set(v); u->prepare(sr, false); Clip a; a.l.assign(size_t(sr * 3), 0); a.r = a.l;
        u->engine.start(Atmos); for (size_t i = 0; i + 441 <= a.l.size(); i += 441) u->process(a.l.data() + i, a.r.data() + i, 441, 128, -1);
        const float pk = peakOf(a.l, 0, a.l.size()); check(pk <= 0.967f, p.name, pk); if (cat == "Atmos") check(pk > 0.04f, p.name, pk);
        std::printf("%-8s %-28s atm %.2f\n", p.category, p.name, pk);
    }
    { // lengths are exact and the drop cut is silent
        Values v = valuesFor(factory()[0]); v[RiseLen] = 1; v[RiseCut] = 2; v[Space] = 0; v[RiseLevel] = 1; v[RiseStart] = 0; v[RiseEnd] = 1;
        const Clip c = renderClip(v, Riser, 120, 48000); check(c.l.size() == 192000, "riser length", double(c.l.size()));
        check(peakOf(c.l, 170000, 179000) > 0.1f, "riser loud before cut"); check(peakOf(c.l, 182000, c.l.size()) < 0.01f, "drop cut silent", peakOf(c.l, 182000, c.l.size()));
    }
    { // auto-arrange: fill in the last bar of each 4, impact on the downbeat; transport stop ends it
        Values v = valuesFor(factory()[0]); v[Auto] = 1; v[AutoAtm] = 0; v[AutoRise] = 0; v[AutoFill] = 1; v[AutoHit] = 1; v[FillLen] = 1; v[Space] = 0;
        auto u = std::make_unique<Unit>(); u->engine.set(v); u->prepare(48000, false);
        std::vector<float> l(512), r(512); float early = 0, late = 0, down = 0; double ppq = 0; const double step = 512 * 120.0 / 60 / 48000;
        while (ppq < 17) { u->process(l.data(), r.data(), 512, 120, ppq); const float pk = peakOf(l, 0, 512); if (ppq > 1 && ppq < 11) early = std::max(early, pk); if (ppq > 12.2 && ppq < 15.8) late = std::max(late, pk); if (ppq > 16.05) down = std::max(down, pk); ppq += step; }
        check(early < 1e-4f, "quiet before fill", early); check(late > 0.1f, "fill plays", late); check(down > 0.2f, "impact on drop", down); check(u->engine.impacts() == 1, "one impact", u->engine.impacts());
    }
    { // MIDI octaves, sleep and wake
        auto u = std::make_unique<Unit>(); Values v = valuesFor(factory()[0]); v[Space] = 0.1f; u->engine.set(v); u->prepare(48000, true);
        std::vector<float> l(48000), r(48000);
        u->engine.noteOn(36); u->process(l.data(), r.data(), 48000, 120, -1); check(peakOf(l, 0, l.size()) > 0.02f, "atmosphere note");
        u->engine.noteOff(36); for (int i = 0; i < 9; ++i) u->process(l.data(), r.data(), 48000, 120, -1); check(u->engine.sleeping(), "sleeps");
        u->engine.noteOn(60); u->process(l.data(), r.data(), 48000, 120, -1); check(!u->engine.sleeping() && peakOf(l, 0, l.size()) > 0.2f, "wakes on impact");
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
