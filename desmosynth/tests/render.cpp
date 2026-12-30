// demo.wav: a short phrase with several factory presets
#include "../src/Presets.h"
#include <cstdint>
#include <cstdio>
using namespace desmo;
int main() {
    const int sr = 44100; std::vector<int16_t> pcm; std::vector<float> l(512), r(512); Engine e; e.prepare(sr);
    auto render = [&](double sec) { for (int n = int(sec * sr); n > 0; n -= 512) { const int k = std::min(n, 512); e.process(l.data(), r.data(), k); for (int i = 0; i < k; ++i) { pcm.push_back(int16_t(l[i] * 32000)); pcm.push_back(int16_t(r[i] * 32000)); } } };
    for (int index : {0, 1, 2, 3, 4}) {
        const auto& pre = factoryPresets()[index]; Params p; for (auto& kv : pre.values) setValue(p, kv.first, kv.second);
        std::string err; e.reset(); e.setTable(nullptr); e.setTable(buildWavetable(pre.formula, macroOf(p), err)); e.setParams(p);
        const bool bass = index == 1 || index == 3;
        if (index == 4) { for (int n : {48, 55, 60, 63}) e.noteOn(n, .8f); render(2.5); e.allNotesOff(); render(1.5); continue; }
        for (int n : {0, 0, 12, 3, 7, 10, 0, 5}) { const int note = (bass ? 36 : 60) + n; e.noteOn(note, .9f); render(0.22); e.noteOff(note); render(0.03); }
        render(1.0);
    }
    FILE* f = fopen("demo.wav", "wb"); const uint32_t data = uint32_t(pcm.size() * 2);
    auto w32 = [&](uint32_t x) { fwrite(&x, 4, 1, f); }; auto w16 = [&](uint16_t x) { fwrite(&x, 2, 1, f); };
    fputs("RIFF", f); w32(36 + data); fputs("WAVEfmt ", f); w32(16); w16(1); w16(2); w32(sr); w32(sr * 4); w16(4); w16(16); fputs("data", f); w32(data);
    fwrite(pcm.data(), 2, pcm.size(), f); fclose(f);
}
