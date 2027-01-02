#pragma once
// FireballMaster audio engine: learns level and balance from the loudest part, then finishes the whole song with fixed settings.
#include "../Common/Dsp.h"

namespace pf
{
using namespace dsp0;
constexpr int kBands = 5;
struct Settings
{
    float gainDb = 0; std::array<float, kBands> eqDb {}; // both set by Listen
    float glue = 0.5f, balance = 0.6f, bright = 0, warmth = 0.25f, width = 1.0f, targetLufs = -11;
};

// Loudness as streaming services measure it (ITU-R BS.1770).
struct Loudness
{
    std::array<std::array<Biquad, 2>, 2> f; std::array<double, 30> block {}; std::array<uint32_t, 800> histo {}; double acc = 0; int n = 0, len = 4800, at = 0; double shortTerm = -90, integrated = -90;
    void prepare (double sr)
    {
        len = (int) std::lround (sr * 0.1);
        for (auto& c : f)
        {
            { const double K = std::tan (kPi * 1681.974450955533 / sr), Q = 0.7071752369554196, Vh = std::pow (10, 3.999843853973347 / 20), Vb = std::pow (Vh, 0.4996667741545416); c[0].set (Vh + Vb * K / Q + K * K, 2 * (K * K - Vh), Vh - Vb * K / Q + K * K, 1 + K / Q + K * K, 2 * (K * K - 1), 1 - K / Q + K * K); }
            { const double K = std::tan (kPi * 38.13547087602444 / sr), Q = 0.5003270373238773, a0 = 1 + K / Q + K * K; c[1].set (1, -2, 1, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0); }
            c[0].clear(); c[1].clear();
        }
        restart();
    }
    void restart() { block.fill (0); histo.fill (0); acc = 0; n = at = 0; shortTerm = integrated = -90; }
    static double lufs (double p) { return -0.691 + 10 * std::log10 (p + 1e-12); }
    bool push (const double* x, int ch) // true each time 0.1 s has passed
    {
        for (int c = 0; c < ch; ++c) { const double y = f[(size_t) c][1].run (f[(size_t) c][0].run (x[c])); acc += y * y; }
        if (++n < len) return false;
        block[(size_t) at] = acc / len; at = (at + 1) % 30; acc = 0; n = 0;
        double s = 0, m = 0; for (double b : block) s += b; for (int i = 1; i <= 4; ++i) m += block[(size_t) ((at - i + 30) % 30)];
        shortTerm = lufs (s / 30); const double mom = lufs (m / 4);
        if (mom > -70) ++histo[(size_t) std::min (799, (int) ((mom + 70) * 10))];
        double gate = -70; for (int pass = 0; pass < 2; ++pass)
        { double e = 0; uint64_t k = 0; for (size_t i = 0; i < 800; ++i) { const double l = -70 + ((double) i + 0.5) / 10; if (l >= gate && histo[i]) { e += histo[i] * std::pow (10, (l + 0.691) / 10); k += histo[i]; } } if (k == 0) break; integrated = lufs (e / (double) k); gate = integrated - 10; }
        return true;
    }
};

class Engine
{
public:
    static constexpr double kCeilingDb = -1.0, kLearnSeconds = 18;
    std::atomic<float> shownNow { -90 }, shownSong { -90 }, shownLimitDb { 0 }, shownGlueDb { 0 }, shownPeakDb { -90 }, progress { 0 };
    // Listen: set by the button, cleared by the engine when it has heard enough.
    std::atomic<bool> listening { false }, learned { false };
    std::atomic<float> learnedGain { 0 }; std::array<std::atomic<float>, kBands> learnedEq {};

    static int latencyFor (double sr) { return (int) std::lround (0.004 * sr) + kHalf; }

    void prepare (double s)
    {
        sr = s; look = (int) std::lround (0.004 * sr); // window over which the limiter fades in
        for (int p = 0; p < 8; ++p) { double sum = 0; for (int i = 0; i < kHalf * 2; ++i) { const double x = i - (kHalf - 1) - p / 8.0, u = x / kHalf, v = std::abs (x) < 1e-9 ? 1 : std::sin (kPi * x) / (kPi * x) * (std::abs (u) < 1 ? 0.5 + 0.5 * std::cos (kPi * u) : 0); fir[(size_t) p][(size_t) i] = v; sum += v; } for (auto& v : fir[(size_t) p]) v /= sum; }
        for (auto& d : dly) d.assign ((size_t) (look + kHalf), 0.0);
        req.assign ((size_t) look + 1, 1.0); box.assign ((size_t) look, 1.0);
        reset();
    }
    void reset()
    {
        for (auto& d : dly) std::fill (d.begin(), d.end(), 0.0);
        std::fill (req.begin(), req.end(), 1.0); std::fill (box.begin(), box.end(), 1.0);
        dp = rp = bp = hp = 0; for (auto& h : hist) h.fill (0); limG = slowG = 1; boxSum = look; ch = {}; out.prepare (sr); in.prepare (sr);
        for (size_t c = 0; c < 2; ++c) { ch[c].sub.highpass (sr, 24, 0.707); ch[c].lpA.lowpass (sr, 5500, 0.6); for (size_t b = 0; b < kBands; ++b) { const double o = Biquad::w (sr, hz (b)), al = std::sin (o) / 1.2; ch[c].meas[b].set (al, 0, -al, 1 + al, -2 * std::cos (o), 1 - al); } }
        sideHp.highpass (sr, 110, 0.707); sideHp.clear(); glueHp.highpass (sr, 110, 0.707); glueHp.clear();
        glueEnv = 0; glueDb = 0; eqNow.fill (99); peak = 0; gain = -1; learnT = 0; wasListening = false;
    }
    void songRestarted() { out.restart(); peak = 0; }
    static double hz (size_t b) { constexpr double f[] { 60, 250, 1000, 4000, 10000 }; return f[b]; }

    void process (float* const* io, int channels, int n, Settings s)
    {
        const bool lis = listening;
        if (lis && ! wasListening) { learnT = 0; quiet = 0; in.restart(); bandPow.fill (0); wGain = 0; wEq.fill (0); step = 0; learned = false; }
        wasListening = lis;
        if (lis) { s.gainDb = (float) wGain; for (size_t b = 0; b < kBands; ++b) s.eqDb[b] = (float) wEq[b]; }
        setEq (s);
        const double want = toGain (s.gainDb), kG = 1 / (0.03 * sr); if (gain < 0) gain = want;
        const double ceiling = toGain (kCeilingDb - 0.55), thr = s.targetLufs - 1.0;

        for (int i = 0; i < n; ++i)
        {
            double x[2] {}; for (int c = 0; c < channels; ++c) { double v = io[c][i]; if (! std::isfinite (v)) v = 0; x[c] = ch[(size_t) c].sub.run (v); }
            if (lis) learn (x, channels, s.targetLufs);
            gain += (want - gain) * kG;
            for (int c = 0; c < channels; ++c) { double v = x[c] * gain; for (auto& f : ch[(size_t) c].eq) v = f.run (v); x[c] = v; }
            if (channels == 2) { const double m = 0.5 * (x[0] + x[1]), d = sideHp.run (0.5 * (x[0] - x[1])) * s.width; x[0] = m + d; x[1] = m - d; } // bass stays in the middle

            // Glue: slow, gentle, and deaf to the kick so the beat keeps its punch.
            const double g = glueHp.run (channels == 2 ? 0.5 * (x[0] + x[1]) : x[0]); glueEnv += (g * g - glueEnv) / (0.05 * sr);
            const double over = 10 * std::log10 (2 * glueEnv + 1e-12) - thr + 3, red = over <= 0 ? 0 : std::min (5.0, over * 0.5) * s.glue;
            glueDb += (red - glueDb) / ((red > glueDb ? 0.03 : 0.18) * sr); if ((i & 7) == 0) glueG = toGain (-glueDb);
            for (int c = 0; c < channels; ++c)
            { double v = x[c] * glueG; const double w = std::max (-1.0, std::min (1.0, ch[(size_t) c].lpA.run (v))); x[c] = v + s.warmth * 0.18 * (w - w * w * w - w * 0.8); }

            // Round off drum spikes first, so the limiter doesn't pull the vocal down with every kick.
            for (int c = 0; c < channels; ++c) { const double a = std::abs (x[c]); if (a > ceiling) x[c] = std::copysign (ceiling * (1 + 0.6 * std::tanh ((a / ceiling - 1) / 0.6)), x[c]); }
            limit (x, channels, ceiling);
            if (out.push (x, channels)) { shownNow = (float) out.shortTerm; shownSong = (float) out.integrated; }
            for (int c = 0; c < channels; ++c) { io[c][i] = (float) x[c]; peak = std::max (peak, std::abs (x[c])); }
        }
        shownGlueDb = (float) -glueDb; shownPeakDb = (float) toDb (peak);
        const float l = (float) toDb (minG); shownLimitDb = std::min (l, shownLimitDb.load() * 0.93f); minG = 1;
    }
    void bypass (float* const* io, int channels, int n)
    {
        for (int i = 0; i < n; ++i) { for (int c = 0; c < channels; ++c) { double& d = dly[(size_t) c][(size_t) dp]; const float o = (float) d; d = io[c][i]; io[c][i] = o; } dp = (dp + 1) % (int) dly[0].size(); }
    }

private:
    static constexpr int kHalf = 16;
    struct Chan { Biquad sub, lpA; std::array<Biquad, 6> eq; std::array<Biquad, kBands> meas; };
    double sr = 44100; std::array<Chan, 2> ch; Biquad sideHp, glueHp; Loudness in, out;
    std::array<std::array<double, kHalf * 2>, 8> fir {}; std::array<std::array<double, 64>, 2> hist {}; int hp = 0;
    std::array<std::vector<double>, 2> dly; std::vector<double> req, box; int look = 1, dp = 0, rp = 0, bp = 0; double boxSum = 1, limG = 1, slowG = 1, minG = 1;
    double glueEnv = 0, glueDb = 0, glueG = 1, gain = -1, peak = 0; std::array<double, 6> eqNow {};
    bool wasListening = false; double learnT = 0, quiet = 0, wGain = 0; int step = 0; std::array<double, kBands> wEq {}, bandPow {};

    void setEq (const Settings& s)
    {
        std::array<double, 6> want; for (size_t b = 0; b < kBands; ++b) want[b] = s.eqDb[b] * s.balance; want[5] = s.bright;
        for (size_t b = 0; b < 6; ++b)
        {
            if (std::abs (want[b] - eqNow[b]) < 0.005) continue;
            eqNow[b] = want[b];
            for (auto& c : ch)
            {
                auto& f = c.eq[b];
                if (b == 0) { f.highshelf (sr, 95, -want[b]); const double g = toGain (want[b]); f.b0 *= g; f.b1 *= g; f.b2 *= g; } // low shelf
                else if (b < 4) f.peak (sr, hz (b), 0.6, want[b]); else f.highshelf (sr, b == 4 ? 7500 : 5000, want[b]);
            }
        }
    }

    // Runs on the loudest part. First the balance, then level, corrected twice from the finished output.
    void learn (const double* x, int channels, double target)
    {
        const double m = channels == 2 ? 0.5 * (x[0] + x[1]) : x[0];
        for (size_t b = 0; b < kBands; ++b) { const double y = ch[0].meas[b].run (m); bandPow[b] += y * y; }
        if (! in.push (x, channels)) return;
        if (in.block[(size_t) ((in.at + 29) % 30)] < 1e-6) return; // silence doesn't count
        learnT += 0.1; progress = (float) (learnT / kLearnSeconds);
        const int at = (int) std::lround (learnT * 10);
        if (at == 60)
        {
            constexpr double shape[] { 6, 2.5, 0, -4.5, -9 }; double d[kBands], mean = 0;
            for (size_t b = 0; b < kBands; ++b) { d[b] = 10 * std::log10 (bandPow[b] + 1e-12) - shape[b]; mean += d[b] / kBands; }
            for (size_t b = 0; b < kBands; ++b) { const double e = mean - d[b], r = std::abs (e) < 2 ? 0 : (std::abs (e) - 2) * 0.5; wEq[b] = std::copysign (std::min (3.0, r), e); } // small moves only
            wGain = lim (target - in.shortTerm);
        }
        else if (at == 100 || at == 140) wGain = lim (wGain + 1.6 * (target - out.shortTerm));
        else if (at >= (int) (kLearnSeconds * 10))
        {
            wGain = lim (wGain + 1.6 * (target - out.shortTerm)); learnedGain = (float) wGain; for (size_t b = 0; b < kBands; ++b) learnedEq[b] = (float) wEq[b];
            learned = true; listening = false; progress = 0; learnT = -1e9;
        }
    }
    static double lim (double g) { return std::max (-15.0, std::min (24.0, g)); }

    // Look-ahead limiter that also checks between the samples, where phones and MP3s can clip.
    void limit (double* x, int channels, double ceiling)
    {
        hp = (hp + 1) & 63; double pk = 0;
        for (int c = 0; c < channels; ++c)
        {
            auto& h = hist[(size_t) c]; h[(size_t) hp] = x[c]; pk = std::max (pk, std::abs (h[(size_t) ((hp - kHalf) & 63)]));
            for (size_t p = 1; p < 8; ++p) { double y = 0; for (int i = 0; i < kHalf * 2; ++i) y += fir[p][(size_t) i] * h[(size_t) ((hp - (kHalf * 2 - 1) + i) & 63)]; pk = std::max (pk, std::abs (y)); }
        }
        const double need = pk > ceiling ? ceiling / pk : 1.0;
        slowG += (std::min (1.0, need * 1.12) < slowG ? (std::min (1.0, need * 1.12) - slowG) / (0.01 * sr) : (1 - slowG) / (0.35 * sr)); // steady part, avoids pumping
        limG = std::min (need, limG + (slowG - limG) * (limG < slowG ? 1 / (0.045 * sr) : 1 / (0.2 * sr)));
        req[(size_t) rp] = limG; rp = (rp + 1) % (int) req.size();
        const double low = *std::min_element (req.begin(), req.end());
        boxSum += low - box[(size_t) bp]; box[(size_t) bp] = low; bp = (bp + 1) % look;
        if (bp == 0) { boxSum = 0; for (double v : box) boxSum += v; }
        const double g = boxSum / look; minG = std::min (minG, g);
        for (int c = 0; c < channels; ++c) { double& d = dly[(size_t) c][(size_t) dp]; const double o = d; d = x[c]; x[c] = o * g; }
        dp = (dp + 1) % (int) dly[0].size();
    }
};
} // namespace pf
