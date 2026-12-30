#include "../src/Presets.h"
#include <cstdio>
using namespace desmo;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static float run(Engine& e, int n) {
    std::vector<float> l(n), r(n); e.process(l.data(), r.data(), n); float pk = 0;
    for (int i = 0; i < n; ++i) { if (!std::isfinite(l[i]) || !std::isfinite(r[i])) return 1e9f; pk = std::max({pk, std::fabs(l[i]), std::fabs(r[i])}); }
    return pk;
}
int main() {
    Formula f; Vars v; v.x = 2; v.a = 3;
    CHECK(f.compile("2x + 1") && f.eval(v) == 5); CHECK(f.compile("ax") && f.eval(v) == 6);
    CHECK(f.compile("-x^2") && f.eval(v) == -4); CHECK(f.compile("f(x,t) = max(x, a) * mod(7, 4)") && f.eval(v) == 9);
    for (const char* bad : {"", "sin(", "sin x", "foo(x)", "1+*2", "x)", "((((", "min(1)"}) CHECK(!f.compile(bad));
    std::string deep(300, '('); CHECK(!f.compile(deep)); CHECK(!f.compile(std::string(300, '-') + "x"));
    std::string err; Macro m;
    for (const char* bad : {"1/x", "sqrt(-1)", "ln(x-10)", "exp(1000x)"}) CHECK(!buildWavetable(bad, m, err) && !err.empty());
    for (const auto& pre : factoryPresets()) {
        Params p; for (auto& kv : pre.values) setValue(p, kv.first, kv.second);
        auto t = buildWavetable(pre.formula, macroOf(p), err); CHECK(t != nullptr); if (!t) { printf("%s: %s\n", pre.name, err.c_str()); continue; }
        for (double sr : {44100.0, 96000.0}) {
            Engine e; e.prepare(sr); e.setTable(t); e.setParams(p); CHECK(run(e, 2000) == 0);
            e.noteOn(48, 1); const float pk = run(e, int(sr / 2)); CHECK(pk > 0.03f); CHECK(pk <= 0.967f);
            e.noteOff(48); run(e, int(sr * 10)); CHECK(e.activeVoices() == 0);
        }
    }
    { // extremes and more notes than voices
        Params p;
#define X(id, name, lo, hi, def) p.id = float(hi);
        DESMO_PARAMS(X)
#undef X
        auto t = buildWavetable("tan(x)+chaos+a*b*c*d", macroOf(p), err); CHECK(t != nullptr);
        Engine e; e.prepare(48000); e.setTable(t); e.setParams(p);
        for (int n = 0; n < 128; n += 3) e.noteOn(n, 1);
        CHECK(run(e, 4800) <= 0.967f); CHECK(e.activeVoices() == kVoices); e.sustain(true); e.allNotesOff(); run(e, 48000 * 12); CHECK(e.activeVoices() == 0);
    }
    printf(fails ? "%d failures\n" : "all tests passed\n", fails); return fails != 0;
}
