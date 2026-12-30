#pragma once
#include "Engine.h"
namespace desmo {
struct Preset { const char* name; const char* formula; std::vector<std::pair<const char*, float>> values; };
inline const std::vector<Preset>& factoryPresets() {
    static const std::vector<Preset> list = {
        {"Neon Saw", "sin(x) + sin(2x)/2 + sin(3x)/3 + sin(4x)/4 + a*sin(5x + 3t)/3 + b*sin(7x - 2t)/4", {{"reverb",.25f},{"chorus",.35f},{"width",.7f},{"cutoff",.7f},{"envCut",.25f}}},
        {"Acid Growl", "tanh(3sin(x + 4a*sin(2x + t)) + b*sin(3x))", {{"cutoff",.45f},{"reso",.7f},{"envCut",.4f},{"envA",.5f},{"drive",.45f},{"subLevel",.7f},{"reverb",.08f},{"glide",.25f},{"modDecay",.45f}}},
        {"Glass Pluck", "sin(x + 2a*sin(3x)*(1-t/5)) + 0.5sin(7x)*b", {{"decay",.3f},{"sustain",0},{"release",.45f},{"texture",.35f},{"reverb",.55f},{"subLevel",.1f},{"envA",.6f},{"modDecay",.2f},{"modSustain",0},{"cutoff",.9f}}},
        {"Deep Reese", "sin(x) + 0.7sin(2x + sin(t)) + 0.4sin(3x - 2t*a) + 0.2sin(5x + t)", {{"subLevel",.9f},{"cutoff",.5f},{"drive",.35f},{"width",.8f},{"humanize",.5f},{"reverb",.05f}}},
        {"Dream Pad", "sin(x + a*sin(2x + t)) + 0.3sin(3x + 2b*cos(t/2))", {{"attack",.55f},{"release",.65f},{"reverb",.65f},{"chorus",.6f},{"width",.85f},{"subLevel",.25f},{"cutoff",.65f}}},
        {"Chaos Lead", "sign(sin(x))*0.6 + sin(2x + 3a*chaos) + b*frac(3x/(2pi))", {{"glide",.3f},{"drive",.4f},{"distType",1},{"reso",.45f},{"cutoff",.62f},{"envCut",.3f},{"texture",.25f}}},
        {"Init Sine", "sin(x)", {{"texture",0},{"drive",0},{"subLevel",0},{"chorus",0},{"reverb",0},{"comp",0},{"cutoff",1},{"envCut",0}}},
    };
    return list;
}
inline void setValue(Params& p, const std::string& id, float v) {
#define X(pid, name, lo, hi, def) if (id == #pid) p.pid = v;
    DESMO_PARAMS(X)
#undef X
}
inline float getValue(const Params& p, const std::string& id) {
#define X(pid, name, lo, hi, def) if (id == #pid) return p.pid;
    DESMO_PARAMS(X)
#undef X
    return 0;
}
inline Macro macroOf(const Params& p) { return {p.a, p.b, p.c, p.d, {{p.envA, p.envB, p.envC, p.envD}}}; }
}
