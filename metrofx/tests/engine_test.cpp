#include "../src/Engine.h"
#include <cstdio>
#include <memory>
#include <string>
using namespace metro;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static std::vector<float> signal(int n, double sr, float amp) {
    std::vector<float> v(static_cast<size_t>(n)); for (int i = 0; i < n; ++i) v[size_t(i)] = amp * float(0.6 * std::sin(2 * kPi * 110 * i / sr) + 0.4 * std::sin(2 * kPi * 1730 * i / sr)); return v;
}
struct Out { std::vector<float> l, r; float peak = 0; };
static Out run(Engine& e, const Settings& s, const std::vector<float>& in, int block = 256) {
    Out o{in, in, 0};
    for (size_t i = 0; i < in.size(); i += size_t(block)) e.process(&o.l[i], &o.r[i], int(std::min(in.size() - i, size_t(block))), s, 128, -1);
    for (size_t i = 0; i < in.size(); ++i) { if (!std::isfinite(o.l[i]) || !std::isfinite(o.r[i])) { o.peak = 1e9f; break; } o.peak = std::max({o.peak, std::fabs(o.l[i]), std::fabs(o.r[i])}); }
    return o;
}
// largest difference from the input delayed by the reported latency
static float nullError(const Out& o, const std::vector<float>& in, int latency) {
    float m = 0; for (size_t i = size_t(latency) + 2000; i < in.size(); ++i) m = std::max(m, std::fabs(o.l[i] - in[i - size_t(latency)])); return m;
}
int main() {
    auto e = std::make_unique<Engine>();
    const double sr = 48000; e->prepare(sr); const auto in = signal(24000, sr, 0.4f);
    // bit-transparent when every station is off, on each line, and dry
    for (int line = 0; line < kLines; ++line) { Settings s; s.inputs = 1u << line; e->prepare(sr); const float err = nullError(run(*e, s, in), in, e->latency()); if (err > 1e-4f) printf("line %d error %f\n", line, err); CHECK(err < 1e-4f); }
    { Settings s; s.inputs = 1; s.link(Red, Blue, true); e->prepare(sr); CHECK(nullError(run(*e, s, in), in, e->latency()) < 1e-4f); }
    { // two parallel branches stay phase aligned: sum of two equal copies / sqrt(2)
      Settings s; s.inputs = (1u << Red) | (1u << Green); e->prepare(sr); const auto o = run(*e, s, in);
      float m = 0; for (size_t i = size_t(e->latency()) + 2000; i < in.size(); ++i) m = std::max(m, std::fabs(o.l[i] - std::sqrt(2.0f) * in[i - size_t(e->latency())])); CHECK(m < 1e-4f); }
    { Settings s; s.dryWet = 0; for (auto& on : s.on) on = true; e->prepare(sr); CHECK(nullError(run(*e, s, in), in, e->latency()) < 1e-4f); }
    // every station on its own, at default and extreme settings
    for (int k = 0; k < kStations; ++k) for (float v : {-1.0f, 0.0f, 1.0f}) {
        Settings s; const int line = stations()[size_t(k)].line; s.inputs = 1u << (line == Master ? Green : line); s.on[size_t(k)] = true;
        if (v >= 0) s.value[size_t(k)] = {v, v, v};
        for (double rate : {44100.0, 96000.0}) { e->prepare(rate); const auto o = run(*e, s, signal(int(rate), rate, 0.7f), 61); CHECK(o.peak <= 0.967f);
            if (v < 0) { float energy = 0; for (size_t i = o.l.size() / 2; i < o.l.size(); ++i) energy = std::max(energy, std::fabs(o.l[i])); if (energy < 0.02f) printf("%s silent\n", stations()[size_t(k)].id); CHECK(energy > 0.02f); } }
    }
    { // everything on, every transfer and loop, full feedback: bounded, and it dies away
      Settings s; s.inputs = 0xff; s.transfers = ~uint64_t(0); s.feedback = 1; for (auto& on : s.on) on = true; for (auto& v : s.value) v = {1, 1, 1};
      e->prepare(sr); CHECK(run(*e, s, signal(96000, sr, 1.0f)).peak <= 0.967f); CHECK(run(*e, s, std::vector<float>(48000, 0.0f)).peak <= 0.967f); }
    { // switching stations and routes does not click
      Settings a; a.inputs = 1u << Green; a.on[3] = false; e->prepare(sr); const auto sine = [&] { std::vector<float> v(48000); for (int i = 0; i < 48000; ++i) v[size_t(i)] = 0.5f * float(std::sin(2 * kPi * 100 * i / sr)); return v; }();
      Out o{sine, sine, 0}; Settings b = a; b.on[15] = true; b.inputs |= 1u << Cyan; b.link(Green, Cyan, true);
      for (int i = 0; i < 48000; i += 480) e->process(&o.l[size_t(i)], &o.r[size_t(i)], 480, (i / 4800) % 2 ? b : a, 128, -1);
      float jump = 0; for (size_t i = 3000; i < o.l.size(); ++i) jump = std::max(jump, std::fabs(o.l[i] - o.l[i - 1])); printf("largest step while switching: %f\n", jump); CHECK(jump < 0.03f); }
    for (const auto& r : routes()) { e->prepare(sr); const auto o = run(*e, settingsFor(r), signal(96000, sr, 0.5f)); CHECK(o.peak > 0.05f && o.peak <= 0.967f); }
    printf(fails ? "%d failures\n" : "all tests passed\n", fails); return fails != 0;
}
