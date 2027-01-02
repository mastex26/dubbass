#include "../src/Presets.h"
#include <cstdio>
using namespace neon;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)
// a quiet 30 s loop: kick, sub, dull chords, hats, and a louder second half
static void song(std::vector<float>& l, std::vector<float>& r, double sr) {
    pc::Rng rnd; float prev = 0, soft = 0;
    for (size_t i = 0; i < l.size(); ++i) {
        const double t = i / sr, beat = std::fmod(t, 0.5), half = std::fmod(t, 0.25);
        const float kick = float(std::sin(2 * pc::kPi * (50 * beat + 2.5 * (1 - std::exp(-beat * 35)))) * std::exp(-beat * 9)) * 0.22f;
        const float n = rnd.bi(); const float hat = (n - prev) * float(std::exp(-half * 55)) * 0.025f; prev = n;
        soft += (rnd.bi() - soft) * 0.06f;
        const float pad = float(std::sin(2 * pc::kPi * 220 * t) + std::sin(2 * pc::kPi * 277 * t) + std::sin(2 * pc::kPi * 330 * t) + 0.4 * std::sin(2 * pc::kPi * 1320 * t)) * 0.02f;
        const float lift = t > 15 ? 1.5f : 0.8f;
        l[i] = (kick + hat + pad + soft * 0.08f) * lift; r[i] = (kick + hat * 0.6f + pad * 0.7f + soft * 0.08f) * lift;
    }
}
int main() {
    const double sr = 44100;
    std::vector<float> l(size_t(sr * 30)), r(l.size()); song(l, r, sr);
    Analysis a = analyse(l.data(), r.data(), l.size(), sr);
    std::printf("input lufs %.1f peak %.1f width %.1f crest %.1f shape", a.lufs, a.peak, a.width, a.crest); for (float s : a.shape) std::printf(" %.1f", s); std::printf("\n");
    CHECK(a.ok && a.lufs > -35 && a.lufs < -10 && a.seconds.size() >= 29, "analysis");
    const auto sec = sections(a); CHECK(lookup(sec, 25) > 0.6f && lookup(sec, 5) < 0.2f && lookup(sec, -1) == 0, "sections %f %f", lookup(sec, 25), lookup(sec, 5));
    Analysis none; CHECK(!analyse(std::vector<float>(200000).data(), std::vector<float>(200000).data(), 200000, sr).ok, "silence");
    for (auto& p : factory()) {
        Values v = defaults(); for (auto& s : p.set) v[size_t(s.first)] = s.second;
        for (bool ultra : {true, false}) {
            Analysis b = a; calibrate(b, v, none, l.data(), r.data(), l.size(), sr, ultra);
            Chain c; c.prepare(sr, ultra); c.set(derive(v, b, none, 0)); Loudness out; out.prepare(sr); float peak = 0; bool ok = true;
            for (size_t i = 0; i < l.size(); ++i) { const St y = c.process({l[i], r[i]}); ok = ok && std::isfinite(y.l) && std::isfinite(y.r); peak = std::max({peak, std::fabs(y.l), std::fabs(y.r)}); out.push(y.l, y.r); }
            std::printf("%-26s %-5s target %5.1f got %5.1f peak %.2f dB\n", p.name, ultra ? "ultra" : "live", targetLufs(v), out.integrated(), db(peak));
            CHECK(ok && db(peak) <= v[Ceiling] + 0.01f, "%s peak %f", p.name, db(peak));
            const float slack = targetLufs(v) > -7 ? 2.5f : 1.0f;
            CHECK(std::fabs(out.integrated() - targetLufs(v)) < slack, "%s loudness %f", p.name, out.integrated());
        }
    }
    // latency: a click comes out exactly where the chain says
    for (bool ultra : {true, false}) {
        Values v = defaults(); v[Amount] = 0; v[Warmth] = 0; v[Punch] = 0;
        Chain c; c.prepare(sr, ultra); c.set(derive(v, none, none, 0)); int best = 0; float top = 0;
        for (int i = 0; i < 2000; ++i) { const float x = i == 500 ? 0.3f : 0.0f; const float y = std::fabs(c.process({x, x}).l); if (y > top) { top = y; best = i; } }
        std::printf("latency %d, click at +%d\n", c.latency(), best - 500); CHECK(std::abs(best - 500 - c.latency()) <= 4, "latency");
    }
    const Analysis back = Analysis::parse(a.text());
    CHECK(back.ok && std::fabs(back.lufs - a.lufs) < 0.02f && back.seconds.size() == a.seconds.size(), "round trip");
    std::printf(fails ? "%d failed\n" : "all tests passed\n", fails);
    return fails != 0;
}
