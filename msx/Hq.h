// HQ mode for any engine with prepare(rate), rate(), latency() and process(l, r, n, bpm, ppq): run at 2x, decimate.
#pragma once
#include "../polychrome/src/Dsp.h"

namespace msx {
template <class Engine> class Hq {
public:
    Engine engine;
    void prepare(double rate, bool highQuality) { hq = highQuality; engine.prepare(rate * (hq ? 2 : 1)); decL.clear(); decR.clear(); }
    int latency() const { return hq ? engine.latency() / 2 + pc::Decimator::kTaps / 4 : engine.latency(); }
    void process(float* left, float* right, int n, double bpm, double ppq) {
        if (!hq) { engine.process(left, right, n, bpm, ppq); return; }
        float a[512], b[512];
        for (int done = 0; done < n;) {
            const int m = std::min(256, n - done);
            engine.process(a, b, m * 2, bpm, ppq < 0 ? ppq : ppq + done * bpm / (60 * engine.rate() / 2));
            for (int i = 0; i < m; ++i) {
                left[done + i] = std::clamp(decL.process(a[2 * i], a[2 * i + 1]), -pc::Limiter::kCeiling, pc::Limiter::kCeiling);
                right[done + i] = std::clamp(decR.process(b[2 * i], b[2 * i + 1]), -pc::Limiter::kCeiling, pc::Limiter::kCeiling);
            }
            done += m;
        }
    }
private:
    bool hq = false; pc::Decimator decL, decR;
};
}
