#pragma once
#include "Engine.h"
namespace desmo {
struct Preset { const char* name; const char* formula; std::vector<std::pair<const char*, float>> values; const char* category = "Classic"; };
inline const std::vector<Preset>& factoryPresets() {
    static const std::vector<Preset> list = {
        {"Neon Saw", "sin(x) + sin(2x)/2 + sin(3x)/3 + sin(4x)/4 + a*sin(5x + 3t)/3 + b*sin(7x - 2t)/4", {{"reverb",.25f},{"chorus",.35f},{"width",.7f},{"cutoff",.7f},{"envCut",.25f}}},
        {"Acid Growl", "tanh(3sin(x + 4a*sin(2x + t)) + b*sin(3x))", {{"cutoff",.45f},{"reso",.7f},{"envCut",.4f},{"envA",.5f},{"drive",.45f},{"subLevel",.7f},{"reverb",.08f},{"glide",.25f},{"modDecay",.45f}}},
        {"Glass Pluck", "sin(x + 2a*sin(3x)*(1-t/5)) + 0.5sin(7x)*b", {{"decay",.3f},{"sustain",0},{"release",.45f},{"texture",.35f},{"reverb",.55f},{"subLevel",.1f},{"envA",.6f},{"modDecay",.2f},{"modSustain",0},{"cutoff",.9f}}},
        {"Deep Reese", "sin(x) + 0.7sin(2x + sin(t)) + 0.4sin(3x - 2t*a) + 0.2sin(5x + t)", {{"subLevel",.9f},{"cutoff",.5f},{"drive",.35f},{"width",.8f},{"humanize",.5f},{"reverb",.05f}}},
        {"Dream Pad", "sin(x + a*sin(2x + t)) + 0.3sin(3x + 2b*cos(t/2))", {{"attack",.55f},{"release",.65f},{"reverb",.65f},{"chorus",.6f},{"width",.85f},{"subLevel",.25f},{"cutoff",.65f}}},
        {"Chaos Lead", "sign(sin(x))*0.6 + sin(2x + 3a*chaos) + b*frac(3x/(2pi))", {{"glide",.3f},{"drive",.4f},{"distType",1},{"reso",.45f},{"cutoff",.62f},{"envCut",.3f},{"texture",.25f}}},
        {"Init Sine", "sin(x)", {{"texture",0},{"drive",0},{"subLevel",0},{"chorus",0},{"reverb",0},{"comp",0},{"cutoff",1},{"envCut",0}}},
        {"Mint Laser", "sin(x + 3a*sin(2x)) + 0.3sin(5x)", {{"cutoff",0.8f},{"drive",0.3f},{"glide",0.2f},{"chorus",0.3f},{"reverb",0.2f}}, "Leads"},
        {"Magenta Square", "sign(sin(x))*0.7 + 0.3sin(3x + t)", {{"cutoff",0.55f},{"reso",0.35f},{"envCut",0.3f},{"glide",0.15f},{"reverb",0.2f}}, "Leads"},
        {"Sync Screamer", "sin(x*(1+3a)) * (1 - frac(x/(2pi)))", {{"a",0.6f},{"envA",0.5f},{"modDecay",0.55f},{"drive",0.45f},{"cutoff",0.7f}}, "Leads"},
        {"Vocal Ahh", "sin(x) + 0.8sin(3x + sin(t*2)) + 0.6sin(4x)*a + 0.2sin(9x)", {{"mode",1},{"cutoff",0.55f},{"reso",0.55f},{"chorus",0.4f},{"glide",0.3f}}, "Leads"},
        {"Hard Trance", "frac(x/(2pi))*2-1 + a*(frac(x/pi)*2-1)", {{"a",0.5f},{"width",0.8f},{"chorus",0.5f},{"reverb",0.3f},{"cutoff",0.72f}}, "Leads"},
        {"Chip Hero", "sign(sin(x) - a*0.8)", {{"a",0.5f},{"drive",0.1f},{"cutoff",0.9f},{"subLevel",0.2f},{"reverb",0.1f}}, "Leads"},
        {"Fold Solo", "sin(sin(x)*(2+6a) + 0.5sin(2x))", {{"a",0.4f},{"envA",0.35f},{"cutoff",0.75f},{"glide",0.25f},{"reverb",0.25f}}, "Leads"},
        {"Theremin", "sin(x + 0.2sin(2x))", {{"glide",0.6f},{"humanize",0.7f},{"attack",0.3f},{"sustain",1},{"release",0.45f},{"reverb",0.55f},{"subLevel",0.1f}}, "Leads"},
        {"Sub Monolith", "sin(x) + 0.15sin(2x)", {{"subLevel",0.6f},{"texture",0},{"cutoff",0.5f},{"reverb",0},{"chorus",0},{"comp",0.4f}}, "Basses"},
        {"Rubber Acid", "frac(x/(2pi))*2-1", {{"cutoff",0.35f},{"reso",0.78f},{"envCut",0.55f},{"modDecay",0.3f},{"modSustain",0},{"drive",0.3f},{"glide",0.2f},{"reverb",0.05f}}, "Basses"},
        {"Square Thump", "sign(sin(x))*0.8 + 0.4sin(x)", {{"cutoff",0.4f},{"envCut",0.35f},{"decay",0.35f},{"sustain",0.5f},{"reverb",0},{"chorus",0}}, "Basses"},
        {"Metal Pipe", "sin(x + 5a*sin(3.0x)*exp(-t*2)) + 0.3sin(5x)", {{"a",0.5f},{"cutoff",0.6f},{"drive",0.4f},{"reverb",0.1f},{"subLevel",0.6f}}, "Basses"},
        {"Neuro Talk", "sin(x + 3a*sin(x + 4sin(t*6))) + b*sin(2x)", {{"a",0.6f},{"cutoff",0.55f},{"reso",0.5f},{"drive",0.5f},{"distType",1},{"reverb",0.05f},{"width",0.6f}}, "Basses"},
        {"Wobble Core", "sin(x + 2sin(2x)*(0.5+0.5sin(t*8))) + 0.5sin(3x)*sin(t*8)", {{"cutoff",0.5f},{"reso",0.55f},{"drive",0.4f},{"subLevel",0.8f},{"reverb",0}}, "Basses"},
        {"Tape Upright", "sin(x) + 0.4sin(2x)*exp(-t*3) + 0.2sin(3x)*exp(-t*5)", {{"decay",0.5f},{"sustain",0.35f},{"release",0.25f},{"cutoff",0.55f},{"texture",0.2f},{"reverb",0.1f}}, "Basses"},
        {"Distorted 808", "tanh(2sin(x)*(1+2exp(-t*20)))", {{"subLevel",0.3f},{"decay",0.65f},{"sustain",0.3f},{"release",0.4f},{"drive",0.35f},{"cutoff",0.5f},{"reverb",0},{"texture",0}}, "Basses"},
        {"Crystal Drop", "sin(x + 3a*sin(4x)*exp(-t*6))", {{"decay",0.3f},{"sustain",0},{"release",0.4f},{"reverb",0.5f},{"cutoff",0.85f}}, "Plucks"},
        {"Neon Marimba", "sin(x) + 0.5sin(4x)*exp(-t*12) + 0.2sin(10x)*exp(-t*25)", {{"decay",0.32f},{"sustain",0},{"release",0.35f},{"reverb",0.3f},{"texture",0.25f},{"cutoff",0.9f}}, "Plucks"},
        {"Zither Wire", "frac(x/(2pi))*2-1 + 0.3sin(7x)*exp(-t*8)", {{"decay",0.35f},{"sustain",0},{"release",0.4f},{"envCut",0.5f},{"cutoff",0.4f},{"modDecay",0.25f},{"modSustain",0},{"reverb",0.35f}}, "Plucks"},
        {"Bubble Pop", "sin(x + 6exp(-t*18))", {{"decay",0.22f},{"sustain",0},{"release",0.25f},{"reverb",0.3f},{"cutoff",0.8f},{"subLevel",0.1f}}, "Plucks"},
        {"Pizzi Math", "sin(x) + sin(2x)/2*exp(-t*9) + sin(3x)/3*exp(-t*14)", {{"decay",0.25f},{"sustain",0},{"release",0.2f},{"reverb",0.25f},{"cutoff",0.7f}}, "Plucks"},
        {"Trance Stab", "frac(x/(2pi))*2-1 + 0.7(frac(x/pi)*2-1) + 0.3sin(3x+t)", {{"decay",0.34f},{"sustain",0.05f},{"release",0.35f},{"cutoff",0.45f},{"envCut",0.55f},{"modDecay",0.3f},{"modSustain",0},{"width",0.85f},{"chorus",0.45f},{"reverb",0.4f}}, "Plucks"},
        {"Coin Box", "sign(sin(x + 3floor(min(t*14,1))))*0.6", {{"decay",0.3f},{"sustain",0},{"release",0.3f},{"reverb",0.15f},{"cutoff",0.9f},{"subLevel",0}}, "Plucks"},
        {"Glass Bell", "sin(x + 2a*sin(3.5x)*exp(-t)) + 0.3sin(2.76x)*exp(-t*2)", {{"decay",0.6f},{"sustain",0},{"release",0.65f},{"reverb",0.6f},{"cutoff",0.9f},{"subLevel",0}}, "Plucks"},
        {"Aurora", "sin(x + a*sin(x + t/2)) + 0.5sin(2x + sin(t/3)) + 0.25sin(3x - t/4)", {{"attack",0.6f},{"release",0.7f},{"reverb",0.7f},{"chorus",0.6f},{"width",0.9f},{"subLevel",0.2f}}, "Pads"},
        {"Choir Of Numbers", "sin(x) + 0.6sin(2x + 2sin(t*1.3)) + 0.4sin(5x + sin(t*0.7))*a", {{"attack",0.5f},{"release",0.65f},{"mode",1},{"cutoff",0.55f},{"reso",0.3f},{"reverb",0.65f},{"chorus",0.55f}}, "Pads"},
        {"Warm Analog", "sin(x) + sin(2x)/2.5 + sin(3x)/4 + sin(4x)/7 + 0.1sin(x*5+t)", {{"attack",0.45f},{"release",0.6f},{"cutoff",0.5f},{"chorus",0.6f},{"reverb",0.45f},{"humanize",0.45f},{"width",0.8f}}, "Pads"},
        {"Frozen Lake", "sin(x) + 0.3sin(6x + 3sin(t/2)) + 0.2sin(11x - t)*b", {{"attack",0.65f},{"release",0.75f},{"reverb",0.8f},{"cutoff",0.75f},{"width",0.9f},{"subLevel",0.1f}}, "Pads"},
        {"Dusk Strings", "frac(x/(2pi))*2-1 + 0.5(frac(x/(2pi)+t/7)*2-1)", {{"attack",0.5f},{"release",0.6f},{"cutoff",0.45f},{"chorus",0.7f},{"reverb",0.5f},{"width",0.85f},{"subLevel",0.3f}}, "Pads"},
        {"Slow Morph", "sin(x + 4(0.5+0.5sin(t/3))*sin(2x))", {{"attack",0.55f},{"release",0.7f},{"cutoff",0.6f},{"reverb",0.6f},{"chorus",0.5f}}, "Pads"},
        {"Breathing Metal", "sin(x + a*sin(7x)*sin(t)) + 0.4sin(2x)", {{"attack",0.6f},{"release",0.7f},{"texture",0.35f},{"reverb",0.7f},{"cutoff",0.65f}}, "Pads"},
        {"Tape Memory", "sin(x) + 0.35sin(3x + sin(5t)*0.4) + 0.1frac(x/pi)", {{"attack",0.3f},{"release",0.55f},{"cutoff",0.4f},{"humanize",0.8f},{"chorus",0.65f},{"reverb",0.4f},{"drive",0.3f}}, "Pads"},
        {"Soft EP", "sin(x + 1.2a*sin(x)*exp(-t*2)) + 0.2sin(14x)*exp(-t*20)", {{"decay",0.6f},{"sustain",0.25f},{"release",0.35f},{"chorus",0.5f},{"reverb",0.3f},{"subLevel",0.1f}}, "Keys"},
        {"Drawbar", "sin(x) + 0.7sin(2x) + 0.5sin(3x) + 0.3sin(4x) + 0.25sin(8x)", {{"attack",0},{"sustain",1},{"release",0.12f},{"chorus",0.55f},{"reverb",0.2f},{"cutoff",0.9f},{"subLevel",0.3f}}, "Keys"},
        {"FM Piano", "sin(x + 2exp(-t*3)*sin(x)) + 0.3sin(x + exp(-t*8)*sin(14x))", {{"decay",0.65f},{"sustain",0.15f},{"release",0.35f},{"reverb",0.3f},{"chorus",0.3f},{"cutoff",0.85f}}, "Keys"},
        {"Clav Bite", "sign(sin(x))*0.5 + sin(3x)*0.4 + sin(5x)*0.3", {{"decay",0.4f},{"sustain",0.15f},{"release",0.15f},{"envCut",0.5f},{"cutoff",0.45f},{"reso",0.4f},{"modDecay",0.25f}}, "Keys"},
        {"Music Box", "sin(x) + 0.4sin(3x)*exp(-t*4) + 0.3sin(6.27x)*exp(-t*9)", {{"decay",0.55f},{"sustain",0},{"release",0.6f},{"reverb",0.55f},{"subLevel",0},{"cutoff",0.95f}}, "Keys"},
        {"Reed Organ", "tanh(2sin(x) + sin(2x) + 0.5sin(3x + t))", {{"attack",0.15f},{"sustain",0.9f},{"release",0.2f},{"cutoff",0.6f},{"chorus",0.4f},{"reverb",0.35f}}, "Keys"},
        {"Data Storm", "sin(x + 8chaos*sin(floor(t*9)*x/3))", {{"drive",0.3f},{"reso",0.5f},{"cutoff",0.65f},{"reverb",0.5f},{"texture",0.5f}}, "FX"},
        {"Riser Function", "sin(x*(1+min(t,4))) + 0.3sin(3x + t*9)", {{"attack",0.5f},{"release",0.6f},{"reverb",0.6f},{"chorus",0.5f},{"subLevel",0}}, "FX"},
        {"Geiger Hum", "sin(x) + 0.5*(chaos)*sign(sin(13x + 20t))", {{"texture",0.7f},{"cutoff",0.5f},{"reverb",0.45f}}, "FX"},
        {"Alien Radio", "sin(x + 5sin(t*3 + sin(x*2))*a)", {{"mode",1},{"cutoff",0.6f},{"reso",0.7f},{"reverb",0.55f},{"glide",0.5f}}, "FX"},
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
