#include "../src/Presets.h"
#include "../src/Synth.h"
#include <cstdio>
#include <memory>
#include <set>
using namespace cube;
static int fails = 0;
static void check(bool ok, const char* what, double v = 0) { if (!ok) { std::printf("FAIL %s (%g)\n", what, v); ++fails; } }
static void valid(const Settings& x, const Notes& n, const char* what) {
    check(!n.empty(), what);
    for (auto& a : n) {
        check(a.start >= 0 && a.len > 0 && a.start + a.len <= x.bars * 4 + 0.001f, what, a.start + a.len);
        check(a.pitch >= 12 && a.pitch <= 108 && a.vel >= 1 && a.vel <= 127, what, a.pitch);
        if (x.instrument != Hat) check(inScale(x, a.pitch), what, a.pitch);
        for (auto& b : n) if (&a != &b && a.pitch == b.pitch) check(a.start + a.len <= b.start + 0.001f || b.start + b.len <= a.start + 0.001f, "overlap", a.start);
    }
    std::set<int> held;
    for (auto& e : events(x, n)) { if (e.status == 0x90) held.insert(e.d1); if (e.status == 0x80) held.erase(e.d1); check(e.beat >= 0 && e.beat < x.bars * 4, "event time", e.beat); }
    check(held.empty(), "stuck notes", double(held.size()));
}
int main() {
    for (auto& p : factory()) {
        const auto v = valuesFor(p); const auto x = settingsFor(v); const auto n = generate(x);
        valid(x, n, p.name);
        check(pack(generate(x)) == pack(n), "deterministic");
        check(pack(unpack(pack(n))) == pack(n), "pack round trip");
        auto synth = std::make_unique<Voices>(); synth->prepare(48000); synth->set(int(v[Sound]), v[Reverb], v[Volume]);
        const auto ev = events(x, n); size_t next = 0; float peak = 0; double sum = 0; const double perBeat = 48000 * 60 / 130.0;
        for (int s = 0; s < int(x.bars * 4 * perBeat); ++s) {
            while (next < ev.size() && ev[next].beat * perBeat <= s) { const auto& e = ev[next++]; if (e.status == 0x90) synth->noteOn(e.d1, e.d2); else if (e.status == 0x80) synth->noteOff(e.d1); }
            const auto o = synth->tick(); peak = std::max({peak, std::fabs(o.l), std::fabs(o.r)}); sum += o.l * o.l;
            check(std::isfinite(o.l), "finite"); if (!std::isfinite(o.l)) break;
        }
        const double rms = std::sqrt(sum / (x.bars * 4 * perBeat));
        std::printf("%-34s notes %3d  peak %.2f rms %.3f\n", p.name, int(n.size()), peak, rms);
        check(peak <= 0.967f && rms > 0.008, p.name, rms);
    }
    for (int i = 0; i < kInstruments; ++i) for (int g = 0; g < kGenres; ++g) for (int r = 0; r < kRoles; ++r) for (uint32_t seed : {1u, 7u, 999u}) {
        Settings x; x.instrument = i; x.genre = g; x.role = r; x.seed = seed; x.bars = 1 << (seed % 4); x.key = int(seed % 12); x.scale = int((seed + g) % kScales);
        x.density = seed % 3 * 0.5f; x.complexity = (seed + 1) % 3 * 0.5f; x.humanize = 1; x.swing = 1;
        const auto n = generate(x);
        valid(x, n, "sweep");
    }
    Settings x; x.bars = 4; x.seed = 3;
    const auto a = generate(x); Settings y = x; y.seed = 4;
    const auto b = generate(y, a, 0b0101);
    auto bar = [](const Notes& n, int k) { Notes o; for (auto& v : n) if (int((v.start + 0.06f) / 4) == k) { o.push_back(v); o.back().len = 1; } return pack(o); };
    check(bar(a, 0) == bar(b, 0) && bar(a, 2) == bar(b, 2), "locked bars stay"); check(bar(a, 1) != bar(b, 1), "free bars change");
    const auto m = mutate(x, a, 5, 0b0001);
    check(pack(m) != pack(a), "mutate changes"); check(bar(m, 0) == bar(a, 0), "mutate respects lock");
    size_t same = 0; for (auto& n : a) for (auto& k : m) if (n.start == k.start && n.pitch == k.pitch) { ++same; break; }
    check(same > a.size() * 6 / 10, "mutate keeps motif", double(same) / a.size());
    valid(x, m, "mutated");
    std::printf(fails ? "%d FAILED\n" : "all tests passed\n", fails);
    return fails != 0;
}
