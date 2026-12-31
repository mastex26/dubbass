#include "../src/Presets.h"
#include <chrono>
#include <cstdio>
using namespace pc;
static int fails = 0;
static void check(bool ok, const char* what, double v = 0) { if (!ok) { std::printf("FAIL %s (%g)\n", what, v); ++fails; } }
struct Out { std::vector<float> l, r; float peak = 0; bool finite = true; float maxStep = 0; };
static void run(Engine& e, Out& o, double seconds, double sr) {
    float a[256], b[256];
    for (int done = 0; done < int(seconds * sr); done += 256) {
        e.process(a, b, 256, 138, -1);
        for (int i = 0; i < 256; ++i) {
            if (!std::isfinite(a[i]) || !std::isfinite(b[i])) o.finite = false;
            if (!o.l.empty()) o.maxStep = std::max(o.maxStep, std::fabs(a[i] - o.l.back()));
            o.l.push_back(a[i]); o.r.push_back(b[i]); o.peak = std::max({o.peak, std::fabs(a[i]), std::fabs(b[i])});
        }
    }
}
static double rms(const std::vector<float>& x, size_t from, size_t to) { double s = 0; for (size_t i = from; i < to && i < x.size(); ++i) s += x[i] * x[i]; return std::sqrt(s / double(to - from)); }
// autocorrelation peak near the expected period, returns detected Hz
static double pitchOf(const std::vector<float>& x, size_t from, double expected, double sr) {
    const double p = sr / expected; double best = -1e30; int lag = 0;
    auto ac = [&](int k) { double s = 0; for (size_t i = from; i < from + 16384; ++i) s += x[i] * x[i + size_t(k)]; return s; };
    for (int k = int(p * 0.9); k <= int(p * 1.1) + 1; ++k) { const double v = ac(k); if (v > best) { best = v; lag = k; } }
    const double a = ac(lag - 1), c = ac(lag + 1), off = 0.5 * (a - c) / (a - 2 * best + c);
    return sr / (lag + off);
}
int main() {
    for (double sr : {44100.0, 96000.0}) {
        auto e = std::make_unique<Engine>(); e->prepare(sr);
        Out silent; run(*e, silent, 0.3, sr); check(silent.peak == 0, "silent without notes", silent.peak);
        for (auto& p : factory()) {
            e->set(valuesFor(p)); e->prepare(sr); Out o;
            e->noteOn(48, 0.9f); e->noteOn(55, 0.8f); e->noteOn(63, 0.8f); run(*e, o, 1.5, sr);
            check(o.finite, p.name); check(o.peak <= 0.967f, p.name, o.peak); check(rms(o.l, 0, o.l.size()) > 0.02, p.name, rms(o.l, 0, o.l.size()));
            std::printf("%-22s peak %.3f rms %.3f\n", p.name, o.peak, rms(o.l, 0, o.l.size()));
        }
        // everything at maximum, far more notes than voices
        Values v; for (int i = 0; i < kNumParams; ++i) v[size_t(i)] = params()[size_t(i)].hi; v[Mono] = 0; v[ArpMode] = 0;
        e->set(v); e->prepare(sr); Out o; for (int n = 20; n < 110; n += 2) e->noteOn(n, 1); run(*e, o, 1.0, sr);
        check(o.finite && o.peak <= 0.967f, "max everything", o.peak); check(e->activeVoices() == Engine::kVoices, "16 voices", e->activeVoices());
    }
    const double sr = 48000;
    // tuning of both layers
    for (int layer = 0; layer < 2; ++layer) for (int note : {45, 69, 84}) for (float x : {0.1f, 0.5f, 0.9f}) {
        Values v = defaults(); v[Unison] = 1; v[Laser] = 0; v[Wave] = 0; v[MorphX] = x; v[AirLevel] = 0; v[Chorus] = v[Delay] = v[Reverberation] = 0; v[Tail] = 0.7f;
        v[OscLevel] = layer == 0 ? 1.0f : 0.0f; v[ResoLevel] = layer == 0 ? 0.0f : 1.0f; v[Crystal] = 0.9f;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o; e->noteOn(note, 1); run(*e, o, 1.0, sr);
        const double want = 440 * std::pow(2.0, (note - 69) / 12.0), got = pitchOf(o.l, 9600, want, sr);
        check(std::fabs(1200 * std::log2(got / want)) < 8, layer ? "resonator tuning (cents)" : "oscillator tuning (cents)", 1200 * std::log2(got / want));
    }
    { // release ends, voices free themselves
        Values v = defaults(); v[Tail] = 0.1f; v[Delay] = v[Reverberation] = 0;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o; e->noteOn(60, 1); run(*e, o, 0.5, sr); e->noteOff(60); run(*e, o, 1.0, sr);
        check(e->activeVoices() == 0, "release frees voice"); check(rms(o.l, o.l.size() - 4800, o.l.size()) < 1e-4, "silent after release");
    }
    { // mono legato: one voice, falls back to the held note
        Values v = defaults(); v[Mono] = 1;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o;
        e->noteOn(48, 1); run(*e, o, 0.2, sr); e->noteOn(60, 1); run(*e, o, 0.2, sr); check(e->activeVoices() == 1, "mono uses one voice");
        e->noteOff(60); run(*e, o, 0.2, sr); check(e->activeVoices() == 1, "mono falls back"); e->noteOff(48); run(*e, o, 3, sr); check(e->activeVoices() == 0, "mono releases");
    }
    { // gate chops, sustain pedal holds
        Values v = defaults(); v[ArpMode] = 4; v[Gate] = 0.3f; v[Tail] = 0.05f; v[Delay] = v[Reverberation] = 0;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o; e->noteOn(60, 1); e->noteOn(67, 1); run(*e, o, 1.0, sr);
        const size_t step = size_t(sr * 60 / 138 / 4); double on = 0, off = 0;
        for (int s = 0; s < 8; ++s) { on += rms(o.l, s * step + 200, s * step + step / 4); off += rms(o.l, s * step + step * 3 / 4, (s + 1) * step); }
        check(on > off * 3, "gate chops", on / (off + 1e-9));
        e->noteOff(60); e->noteOff(67); run(*e, o, 0.5, sr); check(e->activeVoices() == 0, "arp stops");
        e->set(defaults()); e->prepare(sr); Out p; e->setSustain(true); e->noteOn(60, 1); e->noteOff(60); run(*e, p, 0.5, sr);
        check(rms(p.l, p.l.size() - 4800, p.l.size()) > 0.02, "pedal holds"); e->setSustain(false); run(*e, p, 3, sr); check(e->activeVoices() == 0, "pedal releases");
    }
    { // no clicks when stealing voices on a smooth tone
        Values v = defaults(); v[Wave] = 0; v[Unison] = 1; v[ResoLevel] = v[AirLevel] = 0; v[Punch] = 0.6f; v[Tail] = 0.8f; v[Volume] = 0.4f; v[Delay] = v[Reverberation] = v[Chorus] = 0; v[Maximizer] = 0;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o; for (int n = 0; n < 24; ++n) { e->noteOn(48 + n, 0.7f); run(*e, o, 0.05, sr); }
        std::printf("largest step while stealing %f\n", o.maxStep); check(o.maxStep < 0.2f, "steal click", o.maxStep);
    }
    { // HQ path: bounded, in tune; smart sleep after silence and instant wake
        Values v = defaults(); v[Unison] = 1; v[Laser] = 0; v[Wave] = 0; v[ResoLevel] = v[AirLevel] = 0; v[Delay] = v[Reverberation] = v[Chorus] = 0; v[Tail] = 0.1f;
        auto s = std::make_unique<Synth>(); s->engine.set(v); s->prepare(sr, true); std::vector<float> l(48000), r(48000);
        s->engine.noteOn(69, 1); s->process(l.data(), r.data(), 48000, 120, -1);
        float peak = 0; for (float x : l) peak = std::max(peak, std::fabs(x));
        check(peak > 0.05f && peak <= 0.967f, "HQ level", peak); check(std::fabs(1200 * std::log2(pitchOf(l, 9600, 440, sr) / 440)) < 8, "HQ tuning");
        s->engine.noteOff(69); for (int i = 0; i < 6; ++i) s->process(l.data(), r.data(), 48000, 120, -1);
        check(s->engine.sleeping(), "sleeps"); s->engine.noteOn(60, 1); s->process(l.data(), r.data(), 4800, 120, -1);
        check(!s->engine.sleeping() && rms(l, 1000, 4800) > 0.02, "wakes");
    }
    { // CPU
        Values v = defaults(); v[Unison] = 8;
        auto e = std::make_unique<Engine>(); e->set(v); e->prepare(sr); Out o;
        for (int n = 0; n < 6; ++n) e->noteOn(48 + n * 4, 0.8f);
        const auto t = std::chrono::steady_clock::now(); run(*e, o, 4, sr);
        std::printf("6 notes: %.1f%% of a core\n", 100 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count() / 4);
    }
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails ? 1 : 0;
}
