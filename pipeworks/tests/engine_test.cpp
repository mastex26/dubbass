#include "../src/Presets.h"
#include "../../msx/Hq.h"
#include <cstdio>
#include <memory>
using namespace pw;
static int fails = 0;
static void check(bool ok, const char* what, double v = 0) { if (!ok) { std::printf("FAIL %s (%g)\n", what, v); ++fails; } }
struct Out { std::vector<float> l, r; float peak = 0, step = 0; bool finite = true; };
template <class E> void run(E& e, Out& o, double seconds, double sr) {
    float a[240], b[240];
    for (int done = 0; done < int(seconds * sr); done += 240) {
        e.process(a, b, 240, 130, -1);
        for (int i = 0; i < 240; ++i) {
            if (!std::isfinite(a[i]) || !std::isfinite(b[i])) o.finite = false;
            if (!o.l.empty()) o.step = std::max(o.step, std::fabs(a[i] - o.l.back()));
            o.l.push_back(a[i]); o.r.push_back(b[i]); o.peak = std::max({o.peak, std::fabs(a[i]), std::fabs(b[i])});
        }
    }
}
static double rms(const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b && i < x.size(); ++i) s += x[i] * x[i]; return std::sqrt(s / double(b - a)); }
static double goertzel(const std::vector<float>& x, double hz, double sr) {       // amplitude over one second
    double c = 2 * std::cos(2 * pc::kPi * hz / sr), s1 = 0, s2 = 0;
    for (size_t i = 24000; i < 24000 + size_t(sr); ++i) { const double s = x[i] + c * s1 - s2; s2 = s1; s1 = s; }
    return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) * 2 / sr;
}
int main() {
    const double sr = 48000;
    for (auto& p : factory()) {
        for (bool hq : {false, true}) {
            auto u = std::make_unique<msx::Hq<Engine>>(); u->engine.set(valuesFor(p)); u->prepare(sr, hq); Out o;
            u->engine.noteOn(36, 1); run(u->engine.rate() > sr ? *u : *u, o, 0.8, sr);
            check(o.finite && o.peak <= 0.967f, p.name, o.peak); check(rms(o.l, 0, 14400) > 0.05, p.name, rms(o.l, 0, 14400));
            u->engine.noteOff(36); Out t; run(*u, t, 6, sr); check(rms(t.l, t.l.size() - 4800, t.l.size()) < 1e-4, p.name, rms(t.l, t.l.size() - 4800, t.l.size()));
        }
    }
    { // everything at maximum
        Values v; for (int i = 0; i < kNumParams; ++i) v[size_t(i)] = params()[size_t(i)].hi;
        for (int c = 0; c < 4; ++c) { v[Character] = float(c); auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o; for (int n : {12, 60, 96}) { e->noteOn(n, 1); run(*e, o, 0.3, sr); } check(o.finite && o.peak <= 0.967f, "max", o.peak); }
    }
    { // C is in tune and the low end stays mono even with everything wide open
        Values v = valuesFor(factory()[8]); v[Punch] = 0; v[Reese] = 1; v[Detune] = 1; v[Loft] = 1; v[Glide] = 0;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o; e->noteOn(36, 1); run(*e, o, 2, sr);
        const double c2 = 65.406, at = goertzel(o.l, c2, sr); check(at > 0.05, "sub level at C2", at); check(at > 4 * goertzel(o.l, c2 * 1.03, sr), "in tune with C", at);
        std::vector<float> side(o.l.size()); for (size_t i = 0; i < side.size(); ++i) side[i] = o.l[i] - o.r[i];
        check(goertzel(side, c2, sr) < at * 0.05, "mono sub", goertzel(side, c2, sr) / at);
    }
    { // no click on note cut with release at zero; legato does not retrigger; sleep
        Values v = valuesFor(factory()[32]); v[Release] = 0; v[Glide] = 0;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o; e->noteOn(36, 1); run(*e, o, 0.505, sr); const float before = o.step; e->noteOff(36); run(*e, o, 0.2, sr);
        check(o.step <= before * 1.5f + 0.01f, "release click", o.step / before);
        v[Legato] = 1; v[Style] = 0; v[Decay] = 0.3f; e->set(v); e->prepare(sr); Out p; e->noteOn(36, 1); run(*e, p, 0.5, sr); e->noteOn(48, 1); run(*e, p, 0.1, sr);
        check(rms(p.l, 24000, p.l.size()) < rms(p.l, 2400, 7200) * 0.5, "legato keeps decaying");
        e->noteOff(36); e->noteOff(48); run(*e, p, 8, sr); check(e->sleeping(), "sleeps"); e->noteOn(36, 1); Out q; run(*e, q, 0.3, sr); check(q.peak > 0.1f, "wakes");
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
