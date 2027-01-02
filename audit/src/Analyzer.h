// MixAudit analyzer: one Candle per second of programme, with sub-scores and the problems found. Plain C++17.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace audit {
constexpr double kPi = 3.14159265358979323846;
constexpr int kBands = 96, kDots = 96;
enum Issue { Clipping, TruePeakOver, Squashed, TooLoud, Mud, Harsh, Dull, Thin, Boom, Resonance, AntiPhase, WideSub, MonoMix, SoftTransients, Groove, kIssues };
enum Group { Freq, Dyn, Phase, Rhythm, kGroups };
inline Group groupOf(int i) { return i <= TooLoud ? Dyn : i <= Resonance ? Freq : i <= MonoMix ? Phase : Rhythm; }
enum Genre { Auto, Trap, Club, Pop, Acoustic, Ambient, kGenres };

struct Profile { int genre = Auto; int strictness = 1; float targetLufs = -10, ceiling = -0.1f; };
struct Candle {
    float time = 0, bar = 0, score = 0;
    std::array<float, kGroups> sub {};
    std::array<float, kBands> spectrum {};                    // dB, 20 Hz .. 20 kHz
    std::array<float, kIssues> points {}, value {};           // penalty points and the figure behind each
    float lufs = -70, truePeak = -70, crest = 0, corr = 1, lowSide = -60;
    std::array<float, kDots * 2> dots {};                     // goniometer
    int genre = Pop;
};
inline float scoreFor(float points, int strictness) {
    static const float k[3] = {40, 25, 17};
    return 98.0f * std::exp(-std::max(0.0f, points) / k[std::clamp(strictness, 0, 2)]);
}
inline float total(const Candle& c) { float s = 0; for (float p : c.points) s += p; return s; }
// how many percent this problem alone takes off
inline float cost(const Candle& c, int issue, int strictness) { return scoreFor(total(c) - c.points[size_t(issue)], strictness) - scoreFor(total(c), strictness); }
inline float bandHz(int i) { return float(20.0 * std::pow(1000.0, (i + 0.5) / kBands)); }

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run(double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void clear() { z1 = z2 = 0; }
    static Biquad lowpass(double f, double sr, double q = 0.7071) { return make(f, sr, q, false); }
    static Biquad highpass(double f, double sr, double q = 0.7071) { return make(f, sr, q, true); }
    static Biquad make(double f, double sr, double q, bool high) {
        const double w = 2 * kPi * std::min(f, sr * 0.45) / sr, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al;
        Biquad r; r.b0 = (high ? 1 + c : 1 - c) / 2 / a0; r.b1 = (high ? -(1 + c) : 1 - c) / a0; r.b2 = r.b0; r.a1 = -2 * c / a0; r.a2 = (1 - al) / a0; return r;
    }
    static Biquad kShelf(double sr) {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan(kPi * f0 / sr), Vh = std::pow(10.0, G / 20), Vb = std::pow(Vh, 0.4996667741545416), a0 = 1 + K / Q + K * K;
        Biquad r; r.b0 = (Vh + Vb * K / Q + K * K) / a0; r.b1 = 2 * (K * K - Vh) / a0; r.b2 = (Vh - Vb * K / Q + K * K) / a0; r.a1 = 2 * (K * K - 1) / a0; r.a2 = (1 - K / Q + K * K) / a0; return r;
    }
    static Biquad kHigh(double sr) {
        const double K = std::tan(kPi * 38.13547087602444 / sr), Q = 0.5003270373238773, a0 = 1 + K / Q + K * K;
        Biquad r; r.b0 = 1; r.b1 = -2; r.b2 = 1; r.a1 = 2 * (K * K - 1) / a0; r.a2 = (1 - K / Q + K * K) / a0; return r;
    }
};

class Analyzer {
public:
    static constexpr int kFft = 4096;
    void prepare(double rate) {
        sr = rate; step = int(sr);
        for (int i = 0; i < 2; ++i) { shelf[i] = Biquad::kShelf(sr); high[i] = Biquad::kHigh(sr); }
        lowM = lowM2 = Biquad::lowpass(100, sr); lowS = lowS2 = Biquad::lowpass(100, sr);
        window.resize(kFft); for (int i = 0; i < kFft; ++i) window[size_t(i)] = float(0.5 - 0.5 * std::cos(2 * kPi * i / kFft));
        fftBuf.resize(kFft); ring.assign(kFft, {}); power.assign(kFft / 2 + 1, 0); env.reserve(400);
        for (int p = 0; p < 4; ++p) for (int k = 0; k < 12; ++k) {            // 4x interpolator for true peak
            const double t = k - 5.5 - (p - 1.5) / 4.0, sinc = std::fabs(t) < 1e-9 ? 1.0 : std::sin(kPi * t) / (kPi * t);
            fir[size_t(p)][size_t(k)] = float(sinc * (0.54 + 0.46 * std::cos(kPi * t / 6.5)));
        }
        reset();
    }
    void reset() {
        std::fill(ring.begin(), ring.end(), 0.0f); ringAt = 0; hop = 0; hist = {}; histAt = 0; lastResBin = 0; resCount = 0; elapsed = 0; lastGenre = Pop; clearWindow();
    }
    void setProfile(const Profile& p) { profile = p; }

    // ppq < 0 when the host is stopped. Calls done(candle) once per second of signal.
    template <class Fn> void push(const float* l, const float* r, int n, double bpm, double ppq, Fn&& done) {
        bpm = bpm > 20 ? bpm : 120;
        for (int i = 0; i < n; ++i) {
            const float a = std::isfinite(l[i]) ? l[i] : 0.0f, b = std::isfinite(r[i]) ? r[i] : 0.0f;
            const float mid = 0.5f * (a + b), side = 0.5f * (a - b);
            ll += double(a) * a; rr += double(b) * b; lr += double(a) * b;
            for (int c = 0; c < 2; ++c) { const double k = high[c].run(shelf[c].run(c ? b : a)); kw += k * k; }
            const double lm = lowM2.run(lowM.run(mid)), ls = lowS2.run(lowS.run(side)); lowMid += lm * lm; lowSideE += ls * ls;
            peak = std::max({peak, std::fabs(a), std::fabs(b)});
            clipRun = std::fabs(a) >= 0.999f || std::fabs(b) >= 0.999f ? clipRun + 1 : 0; if (clipRun == 3) ++clips;
            hist[0][size_t(histAt)] = a; hist[1][size_t(histAt)] = b; histAt = (histAt + 1) % 12;
            if (std::max(std::fabs(a), std::fabs(b)) > 0.5f * peak) for (int c = 0; c < 2; ++c) for (int p = 0; p < 4; ++p) {
                float v = 0; for (int k = 0; k < 12; ++k) v += hist[size_t(c)][size_t((histAt + k) % 12)] * fir[size_t(p)][size_t(k)];
                truePeak = std::max(truePeak, std::fabs(v));
            }
            ring[size_t(ringAt)] = {a, b}; ringAt = (ringAt + 1) % kFft;
            if (++hop >= kFft / 2) { hop = 0; spectrum(); }
            envAcc += double(mid) * mid; if (++envN >= int(sr * 0.005)) { env.push_back(float(std::sqrt(envAcc / envN))); envAcc = 0; envN = 0; }
            if (samples % std::max(1, step / kDots) == 0) { const int d = samples / std::max(1, step / kDots); if (d < kDots) { dots[size_t(d * 2)] = side; dots[size_t(d * 2 + 1)] = mid; } }
            if (++samples >= step) {
                Candle c;
                if (finish(c, bpm)) {
                    const double at = ppq >= 0 ? ppq + (i + 1) * bpm / (60 * sr) : -1;
                    c.time = float(at >= 0 ? at * 60 / bpm : elapsed); c.bar = float(at >= 0 ? std::floor(at / 4) + 1 : std::floor(elapsed * bpm / 240) + 1);
                    done(c);
                }
                clearWindow();
            }
            elapsed += 1 / sr;
        }
    }

private:
    void clearWindow() {
        samples = 0; ll = rr = lr = kw = lowMid = lowSideE = 0; peak = 0; truePeak = 0; clips = 0; clipRun = 0; frames = 0; envAcc = 0; envN = 0; env.clear(); dots.fill(0);
        std::fill(power.begin(), power.end(), 0.0);
    }
    void spectrum() {
        for (int i = 0; i < kFft; ++i) fftBuf[size_t(i)] = ring[size_t((ringAt + i) % kFft)] * window[size_t(i)];
        for (int i = 1, j = 0; i < kFft; ++i) { int bit = kFft >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(fftBuf[size_t(i)], fftBuf[size_t(j)]); }
        for (int len = 2; len <= kFft; len <<= 1) {
            const std::complex<float> w0(std::cos(float(2 * kPi / len)), -std::sin(float(2 * kPi / len)));
            for (int i = 0; i < kFft; i += len) { std::complex<float> w(1, 0); for (int k = 0; k < len / 2; ++k) { const auto u = fftBuf[size_t(i + k)], v = fftBuf[size_t(i + k + len / 2)] * w; fftBuf[size_t(i + k)] = u + v; fftBuf[size_t(i + k + len / 2)] = u - v; w *= w0; } }
        }
        for (int i = 0; i <= kFft / 2; ++i) power[size_t(i)] += 0.25 * (std::norm(fftBuf[size_t(i)]) + std::norm(fftBuf[size_t((kFft - i) % kFft)])) / (double(kFft) * kFft / 16);
        ++frames;
    }
    double energy(double lo, double hi) const {                        // summed power between two frequencies
        const double bin = sr / kFft; double s = 0;
        for (int i = std::max(1, int(lo / bin)); i <= std::min(kFft / 2, int(hi / bin)); ++i) s += power[size_t(i)];
        return s / std::max(1, frames);
    }
    // level per third octave, averaged over a range, in dB
    double level(double lo, double hi) const {
        double s = 0; int n = 0;
        for (double f = lo; f < hi * 0.999; f *= 1.2599) { s += 10 * std::log10(energy(f, f * 1.2599) + 1e-12); ++n; }
        return s / std::max(1, n);
    }
    bool finish(Candle& c, double bpm) {
        const double n = std::max(1, samples), rms = std::sqrt((ll + rr) / (2 * n));
        if (rms < 0.001 || frames == 0) return false;                  // silence is not judged
        auto db = [](double v) { return float(20 * std::log10(std::max(v, 1e-6))); };
        c.lufs = float(-0.691 + 10 * std::log10(std::max(kw / n, 1e-10)));
        c.truePeak = db(std::max(truePeak, peak)); c.crest = db(peak) - db(rms);
        c.corr = float(lr / std::sqrt(std::max(ll * rr, 1e-20))); c.lowSide = float(std::max(-60.0, std::min(24.0, 10 * std::log10((lowSideE + 1e-12) / (lowMid + 1e-12)))));
        for (int i = 0; i < kBands; ++i) {
            const double f = bandHz(i), half = std::pow(1000.0, 0.5 / kBands);
            const double lo = f / half, hi = f * half, bin = sr / kFft;
            double e = energy(lo, hi);
            if (hi - lo < bin) { const double x = f / bin; const int k = int(x); e = (power[size_t(k)] * (1 - (x - k)) + power[size_t(k + 1)] * (x - k)) / frames; }
            c.spectrum[size_t(i)] = float(10 * std::log10(e + 1e-12));
        }
        c.dots = dots;

        // --- what kind of material is this
        const double ref = level(250, 2000);                           // the middle everything is compared with
        const double low = level(40, 125) - ref, mud = level(200, 400) - level(400, 2000), harsh = level(3000, 8000) - ref, air = level(8000, 16000) - ref;
        int genre = profile.genre;
        if (genre == Auto) {
            genre = low > 13 && c.crest < 14 ? Trap : low > 8 && c.crest < 13 ? Club : c.crest > 18 ? Acoustic : Pop;
            if (std::fabs(c.lufs) > 20 && c.crest > 15) genre = Acoustic;
        }
        c.genre = genre; lastGenre = genre;
        static const double lowMax[kGenres] = {16, 22, 18, 13, 10, 14}, lowMin[kGenres] = {0, 8, 5, 0, -8, -6}, crestMin[kGenres] = {8, 7, 7.5f, 9, 12, 9};
        auto put = [&](int issue, double over, double weight, double value) { if (over > 0) { c.points[size_t(issue)] = float(std::min(60.0, over * weight)); c.value[size_t(issue)] = float(value); } };

        // --- dynamics
        put(Clipping, clips, 4.0, clips);
        put(TruePeakOver, c.truePeak - profile.ceiling, 8.0, c.truePeak);
        put(Squashed, crestMin[genre] - c.crest, 5.0, c.crest);
        put(TooLoud, c.lufs - (profile.targetLufs + 2), 3.0, c.lufs);
        // --- frequency balance (soft slope: small deviations already cost a little)
        put(Mud, mud - 3.0, 2.6, 300);
        put(Harsh, harsh + 2.0, 2.2, 5000);
        put(Dull, -24.0 - air, 1.5, 10000);
        put(Thin, lowMin[genre] - low, 1.6, 80);
        put(Boom, low - lowMax[genre], 2.0, 80);
        // --- a narrow peak standing at one place for several seconds
        {
            const double bin = sr / kFft; int worst = 0; double excess = 0;
            for (int k = int(150 / bin); k < int(6000 / bin); ++k) {
                if (power[size_t(k)] < power[size_t(k - 1)] || power[size_t(k)] < power[size_t(k + 1)]) continue;
                const int w = std::max(6, k / 4); double s = 0; int m = 0;
                for (int j = std::max(1, k - w); j <= std::min(kFft / 2, k + w); ++j) if (std::abs(j - k) > 2) { s += 10 * std::log10(power[size_t(j)] + 1e-12); ++m; }
                const double e = 10 * std::log10(power[size_t(k)] + 1e-12) - s / m;
                if (e > excess && 10 * std::log10(power[size_t(k)] / frames + 1e-12) > ref - 6) { excess = e; worst = k; }
            }
            resCount = excess > 30 && std::abs(worst - lastResBin) <= 1 ? resCount + 1 : 0; lastResBin = worst;
            if (resCount >= 3) put(Resonance, excess - 30, 0.8, worst * bin);
        }
        // --- stereo
        put(AntiPhase, 0.25 - c.corr, 30.0, c.corr);
        put(WideSub, c.lowSide + 14, 1.4, c.lowSide);
        if (c.corr > 0.9995f) put(MonoMix, 1, 3.0, c.corr);
        // --- transients and groove
        if (env.size() > 40) {
            std::vector<float>& e = env; float mean = 0; for (float v : e) mean += v; mean /= float(e.size());
            int onsets = 0; double sharp = 0, offGrid = 0; int last = -20;
            const double grid = 60.0 / bpm / 4 / 0.005;                  // sixteenth in envelope steps
            double phase[32]; int np = 0;
            for (int i = 3; i < int(e.size()) - 2; ++i) if (e[size_t(i)] > mean * 1.25f && e[size_t(i)] > e[size_t(i - 2)] * 1.6f && i - last > 14) {
                const float top = std::max({e[size_t(i)], e[size_t(i + 1)], e[size_t(i + 2)]});
                sharp += top / std::max(1e-5f, e[size_t(i - 3)]); ++onsets; last = i; if (np < 32) phase[np++] = std::fmod(i, grid) / grid;
            }
            if (onsets >= 2) {
                const double attack = 20 * std::log10(sharp / onsets);
                put(SoftTransients, 8.0 - attack, 2.0, attack);
                if (np >= 4) {                                           // spread of onsets around their own grid position
                    double sx = 0, sy = 0; for (int i = 0; i < np; ++i) { sx += std::cos(2 * kPi * phase[i]); sy += std::sin(2 * kPi * phase[i]); }
                    const double lock = std::sqrt(sx * sx + sy * sy) / np;
                    offGrid = (1 - lock);
                    put(Groove, offGrid - 0.55, 20.0, offGrid * 100);
                }
            } else if (c.crest < 10) put(SoftTransients, 10 - c.crest, 2.0, 0);
        }
        // every mix has something left to improve
        const double polish = std::max(0.0, std::fabs(mud + 1) - 1) * 0.25 + std::max(0.0, std::fabs(harsh + 10) - 4) * 0.15 + std::max(0.0, 12 - double(c.crest)) * 0.25;
        std::array<float, kGroups> g {};
        for (int i = 0; i < kIssues; ++i) g[size_t(groupOf(i))] += c.points[size_t(i)];
        g[Freq] += float(polish);
        float all = 0; for (int i = 0; i < kGroups; ++i) { c.sub[size_t(i)] = scoreFor(g[size_t(i)], profile.strictness); all += g[size_t(i)]; }
        c.score = scoreFor(all, profile.strictness);
        return true;
    }

    double sr = 48000, ll = 0, rr = 0, lr = 0, kw = 0, lowMid = 0, lowSideE = 0, envAcc = 0, elapsed = 0;
    int step = 48000, samples = 0, ringAt = 0, hop = 0, histAt = 0, clips = 0, clipRun = 0, frames = 0, envN = 0, lastResBin = 0, resCount = 0, lastGenre = Pop;
    float peak = 0, truePeak = 0; Profile profile;
    Biquad shelf[2], high[2], lowM, lowM2, lowS, lowS2;
    std::vector<float> window, env; std::vector<std::complex<float>> ring; std::vector<double> power; std::vector<std::complex<float>> fftBuf;
    std::array<std::array<float, 12>, 2> hist {}; std::array<std::array<float, 12>, 4> fir {}; std::array<float, kDots * 2> dots {};
};
}
