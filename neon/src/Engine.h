// NeonMix: listen to the whole track, then a match EQ, 3-band dynamics, M/S width, warmth and a limiter. Plain C++17.
#pragma once
#include "../../polychrome/src/Dsp.h"
#include <string>
#include <cstdio>
#include <cstdlib>

namespace neon {
using pc::St; using pc::kPi; using pc::lerp; using pc::clamp01;
constexpr int kBands = 8, kGenres = 12, kReference = kGenres;
static const double kHz[kBands] = {45, 90, 180, 360, 720, 1800, 4500, 11000};

inline float db(double x) { return float(20 * std::log10(x + 1e-9)); }
inline float power(double x) { return float(10 * std::log10(x + 1e-12)); }
inline float gain(float d) { return std::pow(10.0f, d / 20.0f); }
inline float coef(double seconds, double sr) { return float(1 - std::exp(-1.0 / std::max(1.0, seconds * sr))); }

struct Biquad {
    enum Type { LP, HP, BP, Peak, LowShelf, HighShelf };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2 + 1e-25; z2 = b2 * x - a2 * y; return y; }
    void set(Type t, double hz, double q, double sr, double dB = 0) {
        const double w = 2 * kPi * std::min(hz, sr * 0.45) / sr, c = std::cos(w), s = std::sin(w), al = s / (2 * q), A = std::pow(10.0, dB / 40), sq = 2 * std::sqrt(A) * al;
        double n0 = 1, n1 = 0, n2 = 0, d0 = 1 + al, d1 = -2 * c, d2 = 1 - al;
        switch (t) {
            case LP: n0 = (1 - c) / 2; n1 = 1 - c; n2 = n0; break;
            case HP: n0 = (1 + c) / 2; n1 = -(1 + c); n2 = n0; break;
            case BP: n0 = al; n2 = -al; break;
            case Peak: n0 = 1 + al * A; n1 = -2 * c; n2 = 1 - al * A; d0 = 1 + al / A; d2 = 1 - al / A; break;
            case LowShelf: n0 = A * ((A + 1) - (A - 1) * c + sq); n1 = 2 * A * ((A - 1) - (A + 1) * c); n2 = A * ((A + 1) - (A - 1) * c - sq);
                           d0 = (A + 1) + (A - 1) * c + sq; d1 = -2 * ((A - 1) + (A + 1) * c); d2 = (A + 1) + (A - 1) * c - sq; break;
            case HighShelf: n0 = A * ((A + 1) + (A - 1) * c + sq); n1 = -2 * A * ((A - 1) + (A + 1) * c); n2 = A * ((A + 1) + (A - 1) * c - sq);
                            d0 = (A + 1) - (A - 1) * c + sq; d1 = 2 * ((A - 1) - (A + 1) * c); d2 = (A + 1) - (A - 1) * c - sq; break;
        }
        b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0;
    }
    double magnitude2(double hz, double sr) const {
        const double w = 2 * kPi * hz / sr, c = std::cos(w), c2 = std::cos(2 * w), s = std::sin(w), s2 = std::sin(2 * w);
        const double nr = b0 + b1 * c + b2 * c2, ni = b1 * s + b2 * s2, dr = 1 + a1 * c + a2 * c2, di = a1 * s + a2 * s2;
        return (nr * nr + ni * ni) / (dr * dr + di * di);
    }
};

// shape: how each band sits against pink noise, dB. width: side against mid, dB. crest: peak-to-loudness, dB.
struct Genre { const char* name; float shape[kBands]; float width, crest, x, y; };      // x dark..bright, y calm..loud
inline const Genre* genres() {
    static const Genre g[kGenres] = {
        {"Нейтральный",     {0, 1.5f, 0.5f, 0, 0, -0.5f, -1.5f, -4}, -12, 12, 0.50f, 0.45f},
        {"Pop",             {0, 2.5f, 1, -1, 0, 0, -1, -3},          -10, 10, 0.64f, 0.52f},
        {"Rock",            {-2, 1.5f, 2, 0.5f, 0.5f, 0.5f, -1, -5}, -10, 11, 0.43f, 0.53f},
        {"Trap",            {5, 5, 0, -2.5f, -2, -1, -1, -3},        -11,  9, 0.34f, 0.66f},
        {"EDM",             {3, 4, 0, -2, -1, 0, 0, -2},              -8,  8, 0.68f, 0.77f},
        {"Phonk",           {4, 5, 2, 0, -0.5f, -0.5f, -2, -5},      -13,  7, 0.20f, 0.82f},
        {"Brazilian Phonk", {5, 5, 1, -1, 0.5f, 1.5f, 0, -3},        -14,  6, 0.46f, 0.94f},
        {"Hyperpop",        {2, 3, 0, -1.5f, 0, 1, 1.5f, -0.5f},      -9,  7, 0.86f, 0.80f},
        {"Jersey Club",     {4, 4.5f, 0.5f, -1.5f, -0.5f, 0, -0.5f, -2.5f}, -11, 8, 0.55f, 0.63f},
        {"Pluggnb",         {3, 3, 0, -1.5f, -1, -1.5f, -2, -4},      -9, 11, 0.28f, 0.36f},
        {"Digicore",        {2, 3.5f, 0, -2, -0.5f, 0.5f, 1, -1},     -9,  8, 0.76f, 0.66f},
        {"Breakcore",       {1, 3, 1, -0.5f, 0, 0.5f, 0.5f, -2},     -10,  8, 0.70f, 0.90f},
    };
    return g;
}

struct Analysis {
    bool ok = false; float lufs = -70, peak = -70, width = -40, crest = 12, trim = 0, result = -70;
    std::array<float, kBands> shape {}; std::array<float, 3> level {};                   // level: RMS of low/mid/high, dBFS
    std::vector<float> seconds;                                                          // loudness of every second
    std::string text() const {
        if (!ok) return {};
        std::string s; char b[32];
        auto put = [&](float v) { std::snprintf(b, sizeof b, "%d ", int(std::lround(v * 100))); s += b; };   // integers: no locale surprises
        put(lufs); put(peak); put(width); put(crest); put(trim); put(result); for (float v : shape) put(v); for (float v : level) put(v); for (float v : seconds) put(v);
        return s;
    }
    static Analysis parse(const std::string& s) {
        std::vector<float> v; const char* p = s.c_str(); char* end = nullptr;
        for (long x = std::strtol(p, &end, 10); end != p; x = std::strtol(p, &end, 10)) { v.push_back(float(x) / 100); p = end; }
        Analysis a; if (v.size() < 6 + kBands + 3) return a;
        a.lufs = v[0]; a.peak = v[1]; a.width = v[2]; a.crest = v[3]; a.trim = v[4]; a.result = v[5];
        for (int i = 0; i < kBands; ++i) a.shape[size_t(i)] = v[size_t(6 + i)];
        for (int i = 0; i < 3; ++i) a.level[size_t(i)] = v[size_t(6 + kBands + i)];
        a.seconds.assign(v.begin() + 6 + kBands + 3, v.end()); a.ok = true; return a;
    }
};

// ITU-style K-weighting plus 400 ms blocks with the two loudness gates
struct Loudness {
    Biquad shelf[2], high[2]; std::vector<float> blocks; double sum = 0; int n = 0, len = 19200;
    void prepare(double sr) {
        len = int(sr * 0.4); sum = 0; n = 0; blocks.clear();
        for (int c = 0; c < 2; ++c) { shelf[c] = {}; high[c] = {}; shelf[c].set(Biquad::HighShelf, 1682, 0.7072, sr, 4.0); high[c].set(Biquad::HP, 38.1, 0.5003, sr); }
    }
    void push(float l, float r) {
        const double a = high[0].run(shelf[0].run(l)), b = high[1].run(shelf[1].run(r));
        sum += a * a + b * b;
        if (++n >= len) { blocks.push_back(float(sum / len)); sum = 0; n = 0; }
    }
    float integrated() const {
        double s = 0; int c = 0; for (float b : blocks) if (power(b) - 0.691f > -70) { s += b; ++c; }
        if (c == 0) return -70;
        const float gate = power(s / c) - 10;
        double t = 0; int k = 0; for (float b : blocks) if (power(b) >= gate && power(b) - 0.691f > -70) { t += b; ++k; }
        return k ? power(t / k) - 0.691f : -70;
    }
};

class Meter {
public:
    void prepare(double rate) {
        sr = rate; loud.prepare(sr); n = 0; peak = 0; mid = side = 0; count = 0; secondSum = 0; secondN = 0; seconds.clear();
        band.fill(0); split = {}; low = {};
        for (int i = 0; i < kBands; ++i) { filter[i] = {}; filter[i].set(Biquad::BP, kHz[i], 1.1, sr); }
        const double cut[2] = {150, 2500};
        for (int i = 0; i < 2; ++i) for (int k = 0; k < 2; ++k) { lp[i][k] = {}; hp[i][k] = {}; lp[i][k].set(Biquad::LP, cut[i], 0.7071, sr); hp[i][k].set(Biquad::HP, cut[i], 0.7071, sr); }
        for (int k = 0; k < 2; ++k) { midHp[k] = {}; sideHp[k] = {}; midHp[k].set(Biquad::HP, 150, 0.7071, sr); sideHp[k].set(Biquad::HP, 150, 0.7071, sr); }
    }
    void push(float l, float r) {
        if (!std::isfinite(l) || !std::isfinite(r)) l = r = 0;
        loud.push(l, r);
        const double m = 0.5 * (l + r), s = 0.5 * (l - r);
        pending += m * m + s * s; peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
        for (int i = 0; i < kBands; ++i) { const double y = filter[i].run(m); pendingBand[size_t(i)] += y * y; }
        const double lo = lp[0][1].run(lp[0][0].run(m)), rest = hp[0][1].run(hp[0][0].run(m)), md = lp[1][1].run(lp[1][0].run(rest)), hi = hp[1][1].run(hp[1][0].run(rest));
        pendingSplit[0] += lo * lo; pendingSplit[1] += md * md; pendingSplit[2] += hi * hi;
        const double wm = midHp[1].run(midHp[0].run(m)), ws = sideHp[1].run(sideHp[0].run(s)); pendingMid += wm * wm; pendingSide += ws * ws;
        if (++n >= int(sr * 0.1)) block();
    }
    Analysis finish() {
        if (n > int(sr * 0.02)) block();
        Analysis a; a.lufs = loud.integrated(); a.peak = db(peak); a.seconds = seconds;
        if (count < sr * 3 || a.lufs < -55) return a;                // too short or silence
        std::array<float, kBands> d {}; float mean = 0;
        for (int i = 0; i < kBands; ++i) {
            double ref = 0; for (double f = 20; f < std::min(20000.0, sr * 0.45); f *= 1.02) ref += filter[i].magnitude2(f, sr);
            d[size_t(i)] = power(band[size_t(i)] / count) - power(ref);
        }
        for (int i = 1; i < 7; ++i) mean += d[size_t(i)] / 6;
        for (int i = 0; i < kBands; ++i) a.shape[size_t(i)] = std::clamp(d[size_t(i)] - mean, -24.0f, 24.0f);
        for (int i = 0; i < 3; ++i) a.level[size_t(i)] = power(split[size_t(i)] / count);
        a.width = std::clamp(power(side / (mid + 1e-12)), -40.0f, 6.0f);
        a.crest = std::clamp(a.peak - a.lufs, 3.0f, 24.0f);
        a.ok = true; return a;
    }
private:
    void block() {                                                   // 100 ms; near-silent ones do not count
        if (pending / n > 1e-6) {
            for (int i = 0; i < kBands; ++i) band[size_t(i)] += pendingBand[size_t(i)];
            for (int i = 0; i < 3; ++i) split[size_t(i)] += pendingSplit[size_t(i)];
            mid += pendingMid; side += pendingSide; count += n;
        }
        secondSum += pending; secondN += n;
        if (secondN >= int(sr * 0.999) && seconds.size() < 900) { seconds.push_back(std::max(-70.0f, power(secondSum / secondN))); secondSum = 0; secondN = 0; }
        pending = pendingMid = pendingSide = 0; pendingBand.fill(0); pendingSplit = {}; n = 0;
    }
    double sr = 48000, mid = 0, side = 0, count = 0, pending = 0, pendingMid = 0, pendingSide = 0, secondSum = 0;
    int n = 0, secondN = 0; float peak = 0;
    std::array<double, kBands> band {}, pendingBand {}; std::array<double, 3> split {}, pendingSplit {}; St low;
    Biquad filter[kBands], lp[2][2], hp[2][2], midHp[2], sideHp[2]; Loudness loud; std::vector<float> seconds;
};

// ---- parameters
enum Param { GenreP, Platform, Amount, Tone, Space, Punch, Warmth, Louder, Sections,
             Eq0, Comp0 = Eq0 + kBands, /* per band: threshold, ratio, attack, release, gain */
             PunchLow = Comp0 + 15, PunchMid, MonoHz, Air, Ceiling, kParams };
using Values = std::array<float, kParams>;
inline float platformLufs(int i) { static const float t[4] = {-14, -16, -8, -5}; return t[std::clamp(i, 0, 3)]; }

// everything the chain needs, worked out from the knobs and what was heard
struct Settings {
    std::array<float, kBands> eq {};
    float thr[3] {}, ratio[3] {1, 1, 1}, attack[3] {}, release[3] {}, makeup[3] {};
    float punch[2] {}, width = 0, monoHz = 120, air = 0, drive = 0, input = 0, ceiling = -1;
};
inline float targetLufs(const Values& v) { return platformLufs(int(v[Platform] + 0.5f)) + v[Louder]; }
inline Settings derive(const Values& v, const Analysis& a, const Analysis& ref, float section) {
    Settings s;
    const int g = int(v[GenreP] + 0.5f);
    const bool useRef = g == kReference && ref.ok;
    const Genre& genre = genres()[g < kGenres ? g : 0];
    const float amt = v[Amount] / 100, tone = v[Tone] / 100, punch = v[Punch] / 100;
    for (int i = 0; i < kBands; ++i) {
        float x = 0;
        if (a.ok) x = std::clamp(((useRef ? ref.shape[size_t(i)] : genre.shape[i]) - a.shape[size_t(i)]) * 0.6f, -6.0f, i == 0 || i == 7 ? 3.5f : 5.0f) * amt;
        s.eq[size_t(i)] = std::clamp(x + tone * 4.0f * (float(i) - 3.5f) / 3.5f + v[size_t(Eq0 + i)], -12.0f, 12.0f);
    }
    const float crest = useRef ? ref.crest : genre.crest;
    const float dense = a.ok ? clamp01((a.crest - crest + 3) / 9) : 0.0f;               // how much tighter it has to get
    for (int b = 0; b < 3; ++b) {
        const float level = a.ok ? a.level[size_t(b)] : -18;
        s.thr[b] = level + 5 - 4 * dense * amt + v[size_t(Comp0 + b * 5)];
        s.ratio[b] = std::clamp((a.ok ? 1 + (0.4f + 2.0f * dense) * amt : 1.0f) * v[size_t(Comp0 + b * 5 + 1)], 1.0f, 8.0f);
        static const float att[3] = {28, 14, 4}, rel[3] = {180, 130, 90};
        s.attack[b] = att[b] * v[size_t(Comp0 + b * 5 + 2)] * (1 + punch);
        s.release[b] = rel[b] * v[size_t(Comp0 + b * 5 + 3)];
        s.makeup[b] = (s.ratio[b] - 1) * 0.7f + v[size_t(Comp0 + b * 5 + 4)];
    }
    const float drop = v[Sections] > 0.5f ? section : 0.0f;
    s.punch[0] = punch * 0.7f + drop * 0.12f + v[PunchLow] / 100; s.punch[1] = punch * 0.5f + drop * 0.1f + v[PunchMid] / 100;
    const float match = a.ok ? std::clamp(((useRef ? ref.width : genre.width) - a.width) * 0.5f, -3.0f, 4.0f) * amt : 0.0f;
    s.width = match + (v[Space] - 50) / 50 * 5 + drop * 1.2f;
    s.monoHz = v[MonoHz]; s.air = v[Air]; s.drive = v[Warmth] / 100;
    s.input = a.ok ? targetLufs(v) - a.lufs + a.trim : v[Louder];
    s.ceiling = v[Ceiling];
    return s;
}

// interpolator for 2x: 32 samples at the doubled rate
struct Up {
    pc::Decimator f;
    static float out(const pc::Decimator& d) { float s = 0; const float* h = d.hist.data() + d.pos; for (int i = 0; i < pc::Decimator::kTaps; ++i) s += d.fir[size_t(i)] * h[i]; return s; }
    void run(float x, float& a, float& b) { f.push(2 * x); a = out(f); f.push(0); b = out(f); }
};

class Chain {
public:
    float reduction[3] {}, limiting = 0;
    // ultra: 2x oversampled warmth and look-ahead limiter. Live: no delay at all.
    void prepare(double rate, bool ultra_) {
        sr = rate; ultra = ultra_; tick = 0; first = true;
        for (auto& f : eq) for (auto& x : f) x = {};
        const double cut[2] = {150, 2500};
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < 2; ++i) for (int k = 0; k < 2; ++k) { lp[c][i][k] = {}; hp[c][i][k] = {}; lp[c][i][k].set(Biquad::LP, cut[i], 0.7071, sr); hp[c][i][k].set(Biquad::HP, cut[i], 0.7071, sr); }
            for (int k = 0; k < 2; ++k) { apLp[c][k] = {}; apHp[c][k] = {}; apLp[c][k].set(Biquad::LP, 2500, 0.7071, sr); apHp[c][k].set(Biquad::HP, 2500, 0.7071, sr); }
        }
        for (auto& f : sideHp) { f = {}; }
        airShelf = {};
        env = {}; fast = {}; slow = {}; live = 0;
        if (ultra) { limiter.prepare(sr * 2); upL = {}; upR = {}; downL.clear(); downR.clear(); odd = (limiter.latency() & 1) != 0; lastL = lastR = 0; }
    }
    int latency() const { return ultra ? 32 + (limiter.latency() + (odd ? 1 : 0)) / 2 : 0; }
    void set(const Settings& s) { target = s; if (first) { now = s; first = false; coefficients(); } }
    St process(St in) {
        if (--tick < 0) { tick = 63; smooth(); coefficients(); }
        double ch[2] = {in.l, in.r};
        for (int c = 0; c < 2; ++c) for (int i = 0; i < kBands; ++i) ch[c] = eq[c][i].run(ch[c]);
        double band[3][2];
        for (int c = 0; c < 2; ++c) {
            const double lo = lp[c][0][1].run(lp[c][0][0].run(ch[c])), rest = hp[c][0][1].run(hp[c][0][0].run(ch[c]));
            band[0][c] = apLp[c][1].run(apLp[c][0].run(lo)) + apHp[c][1].run(apHp[c][0].run(lo));   // keep the low band in phase
            band[1][c] = lp[c][1][1].run(lp[c][1][0].run(rest)); band[2][c] = hp[c][1][1].run(hp[c][1][0].run(rest));
        }
        St y;
        for (int b = 0; b < 3; ++b) {
            const float level = float(std::max(std::fabs(band[b][0]), std::fabs(band[b][1])));
            env[size_t(b)] += (level - env[size_t(b)]) * (level > env[size_t(b)] ? up[b] : down[b]);
            const float over = db(env[size_t(b)]) + 3 - now.thr[b];           // bites a little above the average level
            const float slope = 1 - 1 / now.ratio[b];
            const float gr = over < -3 ? 0.0f : over < 3 ? slope * (over + 3) * (over + 3) / 12 : slope * over;
            reduction[b] = gr;
            float shape = 0;
            if (b < 2) {
                fast[size_t(b)] += (level - fast[size_t(b)]) * (level > fast[size_t(b)] ? fastUp : fastDown);
                slow[size_t(b)] += (level - slow[size_t(b)]) * (level > slow[size_t(b)] ? slowUp : slowDown);
                if (slow[size_t(b)] > 0.002f) shape = now.punch[b] * std::clamp(db(fast[size_t(b)]) - db(slow[size_t(b)]), 0.0f, 9.0f) * 0.55f;
            }
            const float g = gain(now.makeup[b] - gr + shape);
            y.l += float(band[b][0]) * g; y.r += float(band[b][1]) * g;
        }
        // mid/side: bass to the middle, width, a little air on the sides
        const float m = 0.5f * (y.l + y.r); double s = 0.5f * (y.l - y.r);
        s = sideHp[1].run(sideHp[0].run(s));
        s = airShelf.run(s) * gain(now.width);
        const float in0 = gain(now.input);
        y.l = (m + float(s)) * in0; y.r = (m - float(s)) * in0;
        const float ceil = gain(now.ceiling);
        if (!ultra) {
            y.l = warm(y.l); y.r = warm(y.r);
            // instant-attack limiting plus a soft knee: nothing to wait for
            const float peak = std::max(std::fabs(y.l), std::fabs(y.r));
            const float want = peak > ceil ? ceil / peak : 1.0f;
            live = want < live || live == 0 ? want : live + (want - live) * liveRelease;
            limiting = -db(live);
            return {std::clamp(y.l * live, -ceil, ceil), std::clamp(y.r * live, -ceil, ceil)};
        }
        float al, bl, ar, br; upL.run(y.l, al, bl); upR.run(y.r, ar, br);
        const float scale = pc::Limiter::kCeiling / (ceil * 0.985f);     // room for the down-sampling filter
        St a = limiter.process({warm(al) * scale, warm(ar) * scale}), b = limiter.process({warm(bl) * scale, warm(br) * scale});
        if (odd) { const St keep = b; b = a; a = {lastL, lastR}; lastL = keep.l; lastR = keep.r; }
        limiting = -db(limiter.held);
        downL.push(a.l / scale); downR.push(a.r / scale);
        const float ol = Up::out(downL), orr = Up::out(downR);
        downL.push(b.l / scale); downR.push(b.r / scale);
        return {std::clamp(ol, -ceil, ceil), std::clamp(orr, -ceil, ceil)};
    }
private:
    float warm(float x) const {
        if (now.drive < 0.002f) return x;
        const float g = 1 + now.drive * 1.6f, y = std::tanh(g * x + 0.18f * now.drive) - std::tanh(0.18f * now.drive);
        return lerp(x, y / g * (1 + 0.25f * now.drive), std::min(1.0f, now.drive * 2));
    }
    void smooth() {
        const float k = coef(0.03, sr / 64);
        auto go = [&](float& a, float b) { a += (b - a) * k; };
        for (int i = 0; i < kBands; ++i) go(now.eq[size_t(i)], target.eq[size_t(i)]);
        for (int b = 0; b < 3; ++b) { go(now.thr[b], target.thr[b]); go(now.ratio[b], target.ratio[b]); go(now.attack[b], target.attack[b]); go(now.release[b], target.release[b]); go(now.makeup[b], target.makeup[b]); }
        go(now.punch[0], target.punch[0]); go(now.punch[1], target.punch[1]); go(now.width, target.width); go(now.monoHz, target.monoHz);
        go(now.air, target.air); go(now.drive, target.drive); go(now.input, target.input); go(now.ceiling, target.ceiling);
    }
    void coefficients() {
        for (int i = 0; i < kBands; ++i) {
            const auto type = i == 0 ? Biquad::LowShelf : i == kBands - 1 ? Biquad::HighShelf : Biquad::Peak;
            const double hz = i == 0 ? 60 : i == kBands - 1 ? 9000 : kHz[i];
            for (int c = 0; c < 2; ++c) eq[c][i].set(type, hz, i == 0 || i == kBands - 1 ? 0.7 : 1.0, sr, now.eq[size_t(i)]);
        }
        for (auto& f : sideHp) f.set(Biquad::HP, std::max(20.0f, now.monoHz), 0.7071, sr);
        airShelf.set(Biquad::HighShelf, 7000, 0.7, sr, now.air);
        for (int b = 0; b < 3; ++b) { up[b] = coef(now.attack[b] * 0.001, sr); down[b] = coef(now.release[b] * 0.001, sr); }
        fastUp = coef(0.001, sr); fastDown = coef(0.05, sr); slowUp = coef(0.035, sr); slowDown = coef(0.18, sr); liveRelease = coef(0.08, sr);
    }
    double sr = 48000; bool ultra = false, odd = false, first = true; int tick = 0;
    Settings target, now;
    Biquad eq[2][kBands], lp[2][2][2], hp[2][2][2], apLp[2][2], apHp[2][2], sideHp[2], airShelf;
    std::array<float, 3> env {}; std::array<float, 2> fast {}, slow {};
    float up[3] {}, down[3] {}, fastUp = 0, fastDown = 0, slowUp = 0, slowDown = 0, liveRelease = 0, live = 0, lastL = 0, lastR = 0;
    Up upL, upR; pc::Decimator downL, downR; pc::Limiter limiter;
};

// how much of a "drop" every second is, 0..1 (worked out once: the audio thread only looks it up)
inline std::vector<float> sections(const Analysis& a) {
    std::vector<float> out(a.seconds.size(), 0.0f);
    const size_t n = a.seconds.size(); if (n < 16) return out;
    auto sorted = a.seconds; std::sort(sorted.begin(), sorted.end());
    const float lo = sorted[n / 4], hi = sorted[n * 9 / 10];
    if (hi - lo < 1.5f) return out;
    for (size_t i = 0; i < n; ++i) out[i] = clamp01((a.seconds[i] - lo) / (hi - lo) * 1.4f - 0.3f);
    return out;
}
inline float lookup(const std::vector<float>& s, double t) { const long i = long(std::floor(t)); return i >= 0 && i < long(s.size()) ? s[size_t(i)] : 0.0f; }

// Whole audio in, measurements out, then the loudness is checked by actually running the chain.
inline Analysis analyse(const float* l, const float* r, size_t n, double sr) {
    Meter m; m.prepare(sr);
    for (size_t i = 0; i < n; ++i) m.push(l[i], r[i]);
    return m.finish();
}
inline void calibrate(Analysis& a, const Values& v, const Analysis& ref, const float* l, const float* r, size_t n, double sr, bool ultra) {
    if (!a.ok) return;
    // about forty seconds taken evenly from the whole track
    const size_t piece = size_t(sr * 4); const size_t pieces = std::max<size_t>(1, n / piece), use = std::min<size_t>(10, pieces);
    Loudness in; in.prepare(sr);
    for (size_t k = 0; k < use; ++k) { const size_t at = k * pieces / use * piece; for (size_t i = at; i < std::min(n, at + piece); ++i) in.push(l[i], r[i]); }
    const float offset = in.integrated() - a.lufs;
    a.trim = 0;
    for (int pass = 0; pass < 4; ++pass) {
        Chain c; c.prepare(sr, ultra); c.set(derive(v, a, ref, 0)); Loudness out; out.prepare(sr);
        for (size_t k = 0; k < use; ++k) { const size_t at = k * pieces / use * piece; for (size_t i = at; i < std::min(n, at + piece); ++i) { const St y = c.process({l[i], r[i]}); out.push(y.l, y.r); } }
        a.result = out.integrated() - offset;
        const float miss = targetLufs(v) - a.result;
        if (std::fabs(miss) < 0.25f) break;
        a.trim = std::clamp(a.trim + miss * 1.2f, -8.0f, 12.0f);
    }
}
}
