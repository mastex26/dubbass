#include "../src/Engine.h"
#include <cstdio>
using namespace chop;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    for (int style = 0; style < 3; ++style) {
        auto k = makeKit(style); CHECK(!k->slices.empty());
        for (int lane = 0; lane < 4; ++lane) CHECK(k->sliceFor(lane, 0) >= 0);
        // the slicer finds the hits again, and tells kicks from hats
        Kit copy = *k; autoSlice(copy);
        CHECK(copy.slices.size() + 3 >= k->slices.size()); CHECK(copy.slices.size() <= k->slices.size() + 3);
        int right = 0, total = 0;
        for (auto& truth : k->slices) for (auto& found : copy.slices) if (std::abs(found.start - truth.start) < 900) { ++total; right += found.lane == truth.lane; break; }
        printf("%s: found %zu of %zu, lanes right %d of %d\n", k->name.c_str(), copy.slices.size(), k->slices.size(), right, total);
        CHECK(total > 0 && right * 10 >= total * 7);
    }
    { Kit silent; silent.left.assign(1000, 0); silent.right = silent.left; conditionLoop(silent); autoSlice(silent); CHECK(silent.slices.size() == 1);
      Kit empty; autoSlice(empty); CHECK(empty.slices.empty()); CHECK(empty.sliceFor(0, 0) == -1); }
    auto kit = makeKit(0);
    { Player p; p.prepare(48000); std::vector<float> l(48000), r(48000);
      for (int lane = 0; lane < 4; ++lane) p.trigger(*kit, {0, lane, 0, 1, 0, 0, 0, .25f, false}, 0);
      p.render(*kit, l.data(), r.data(), 48000, 0); CHECK(p.active() == 0); CHECK(l[0] == 0 || std::fabs(l[0]) < 0.05f);
      float pk = 0; for (float x : l) { CHECK(std::isfinite(x)); pk = std::max(pk, std::fabs(x)); } CHECK(pk > 0.2f);
      p.trigger(*kit, {0, 1, 0, 1, 0, 0, 0, .25f, false}, 0); p.trigger(*kit, {0, 1, 0, 1, 0, 0, 0, .25f, false}, 0); p.render(*kit, l.data(), r.data(), 1000, 0); CHECK(p.active() == 1); }
    { Pattern pat; autoBeat(pat, 1, 0, 0); CHECK(!pat.events.empty());
      pat.bars = 4; autoBeat(pat, 2, 0, 0); magic(pat, 3, 0, 0, 1);
      for (auto& e : pat.events) CHECK(e.beat >= 0 && e.beat < 16);
      auto before = pat.events; magic(pat, 9, 0b0001, 0b0100, 1);
      auto pick = [](const std::vector<Event>& v) { std::vector<Event> o; for (auto& e : v) if (frozen(e, 1, 4)) o.push_back(e); return o; };
      CHECK(pick(before) == pick(pat.events)); CHECK(!(before == pat.events));
      auto held = pat.events; autoBeat(pat, 10, 0b1111, 0); CHECK(held == pat.events);
      // every event fires exactly once per loop, whatever the block size
      for (int block : {1, 64, 511}) { int count = 0; const double bps = 174.0 / 60 / 44100; double beat = 0;
        while (beat < 16 - 1e-9) { const int n = std::min(block, int(std::llround((16 - beat) / bps))); if (n <= 0) break; eventsInBlock(pat, beat, bps, n, [&](const Event&, int o) { CHECK(o >= 0 && o < n); ++count; }); beat += n * bps; }
        CHECK(count == int(pat.events.size())); } }
    { std::vector<Event> hits = {{-0.05, 0}, {1.02, 1}, {1.01, 1}, {4.13, 2}};
      auto q = quantise(hits, 1, 0.25); CHECK(q.events.size() == 3); CHECK(q.events[0].beat == 0); CHECK(q.events[1].beat == 0.25); CHECK(q.events[2].beat == 1.0); }
    { Event e; for (int lane = 0; lane < 4; ++lane) for (int v = 0; v < 4; ++v) { CHECK(noteToEvent(eventToNote({0, lane, v}), e)); CHECK(e.lane == lane && e.variant == v); }
      CHECK(noteToEvent(48, e) && e.reverse); CHECK(!noteToEvent(61, e)); }
    for (const auto& g : grooves()) {
        const auto p = groovePattern(g); CHECK(!p.events.empty()); CHECK(p.bars >= 1 && std::string(g.hits).size() % 16 == 0 && std::string(g.hats).size() == std::string(g.hits).size());
        for (auto& e : p.events) CHECK(e.beat >= 0 && e.beat < p.beats());
    }
    printf(fails ? "%d failures\n" : "all tests passed\n", fails); return fails != 0;
}
