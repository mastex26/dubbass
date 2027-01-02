#include "../src/Presets.h"
#include <cstdio>
using namespace vrack;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } } while (0)
static Values with(const Preset& p) { Values v = defaults(); for (auto& s : p.set) v[size_t(s.first)] = s.second; return v; }
// a sung note with vibrato, consonant bursts, pauses and room noise
static void voice(std::vector<float>& x, double sr, double hz, bool hiss = true) {
    pc::Rng rnd; double ph = 0; float prev = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double t = i / sr, beat = std::fmod(t, 1.0);
        const double f = hz * std::pow(2.0, 0.15 * std::sin(2 * pc::kPi * 5 * t) / 12);
        ph += f / sr; if (ph >= 1) ph -= 1;
        float s = 0; for (int h = 1; h <= 12; ++h) s += float(std::sin(2 * pc::kPi * h * ph) / (h * (h == 3 ? 0.7 : 1.0)));
        const float env = beat < 0.7 ? float(std::min(1.0, beat * 40) * std::min(1.0, (0.7 - beat) * 40)) : 0.0f;
        const float n = rnd.bi(); const float hf = n - prev; prev = n;
        x[i] = 0.11f * s * env + (hiss && beat > 0.62 && beat < 0.70 ? 0.08f * hf : 0.0f) + 0.0008f * n;
    }
}
static float zeroHz(const std::vector<float>& x, size_t from, size_t to, double sr) {
    Detector d; d.prepare(sr); std::vector<float> found;
    for (size_t i = from; i < to; ++i) { d.push(x[i]); if (i % 1024 == 0 && d.hz > 0) found.push_back(d.hz); }
    std::sort(found.begin(), found.end()); return found.empty() ? 0 : found[found.size() / 2];
}
int main() {
    const double sr = 48000;
    std::vector<float> dry(size_t(sr * 6)); voice(dry, sr, 214);           // between G#3 (207.7) and A3 (220)
    { Detector d; d.prepare(sr); for (int i = 0; i < 24000; ++i) d.push(dry[size_t(i)]); CHECK(std::fabs(d.hz - 214) < 5, "detector %f", d.hz); }
    for (auto& p : factory()) {
        Engine e; e.set(with(p), Order::parse(p.order)); e.prepare(sr, true);
        auto l = dry, r = dry;
        for (size_t at = 0; at < l.size(); at += 512) { e.set(with(p), Order::parse(p.order)); e.process(l.data() + at, r.data() + at, int(std::min<size_t>(512, l.size() - at)), 140); }
        float peak = 0; double sum = 0, dc = 0; bool ok = true;
        for (size_t i = 0; i < l.size(); ++i) { ok = ok && std::isfinite(l[i]) && std::isfinite(r[i]); peak = std::max({peak, std::fabs(l[i]), std::fabs(r[i])}); sum += double(l[i]) * l[i]; dc += l[i]; }
        const float rms = float(10 * std::log10(sum / l.size() + 1e-12)), in = -19.4f;
        std::printf("%-34s rms %6.1f peak %.3f\n", p.name, rms, peak);
        CHECK(ok && peak <= 0.967f, "%s peak %f", p.name, peak);
        CHECK(rms > in - 10 && rms < in + 12, "%s level %f", p.name, rms);
        CHECK(std::fabs(dc / l.size()) < 0.01, "%s dc", p.name);
    }
    // hard tune pulls the note to the scale
    {
        Values v = defaults(); for (int p = 0; p < kPedals; ++p) v[size_t(param(p, On))] = 0;
        v[size_t(param(Tune, On))] = 1; v[size_t(param(Tune, C))] = 100; v[size_t(param(Tune, B))] = 2; v[size_t(param(Tune, A))] = 9;
        std::vector<float> x(size_t(sr * 3)); voice(x, sr, 214, false); auto y = x;
        Engine e; e.set(v, {}); e.prepare(sr, false); e.process(x.data(), y.data(), int(x.size()), 120);
        const float hz = zeroHz(x, size_t(sr * 1.1), size_t(sr * 1.65), sr);
        std::printf("tuned 214 -> %.1f\n", hz); CHECK(std::fabs(hz - 220) < 2.2f, "tune %f", hz);
        v[size_t(param(Tune, D))] = 12;
        std::vector<float> a(size_t(sr * 3)); voice(a, sr, 214, false); auto b = a; Engine e2; e2.set(v, {}); e2.prepare(sr, false); e2.process(a.data(), b.data(), int(a.size()), 120);
        const float oct = zeroHz(a, size_t(sr * 1.1), size_t(sr * 1.65), sr); std::printf("octave up -> %.1f\n", oct); CHECK(std::fabs(oct - 440) < 8, "shift %f", oct);
    }
    // everything off: the input comes back, late by exactly the reported latency
    for (bool hq : {false, true}) {
        Values v = defaults(); for (int p = 0; p < kPedals; ++p) v[size_t(param(p, On))] = 0;
        Engine e; e.set(v, {}); e.prepare(sr, hq); auto l = dry, r = dry; e.process(l.data(), r.data(), int(l.size()), 120);
        const int lat = e.latency(); float err = 0; for (size_t i = 4000; i < 40000; ++i) err = std::max(err, std::fabs(l[i] - dry[i - size_t(lat)]));
        std::printf("bypass latency %d error %f\n", lat, err); CHECK(err < 0.002f, "bypass %f", err);
    }
    // calibration hears the room and the voice
    {
        Calibrator c; c.start(sr); for (float s : dry) if (c.push(s)) break;
        const auto r = c.result();
        std::printf("calib ok %d noise %.1f voice %.1f f0 %.1f mud %.0f ess %.0f gate %.1f cut %.0f thr %.1f ratio %.1f\n", r.ok, r.noise, r.voice, r.f0, r.mudHz, r.essHz, r.gate, r.lowCut, r.thr, r.ratio);
        CHECK(r.ok && std::fabs(r.f0 - 214) < 6 && r.gate > r.noise && r.gate < r.voice - 15, "calibration");
        Calibrator q; q.start(sr); for (int i = 0; i < int(sr * 5); ++i) q.push(0); CHECK(!q.result().ok, "silence");
    }
    CHECK(Order::parse("543210").text() == "543210" && Order::parse("11").text() == "012345", "order");
    std::printf(fails ? "%d failed\n" : "all tests passed\n", fails);
    return fails != 0;
}
