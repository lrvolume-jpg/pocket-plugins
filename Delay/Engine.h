#pragma once
// FireballDelay audio engine: tempo echo that steps back while the voice is sounding. The voice itself is passed on untouched.
#include "../Common/Dsp.h"
namespace pl
{
using namespace dsp0;
struct Settings { double seconds = 0.5; float levelDb = -12, repeats = 0.35f, tone = 0.5f, width = 0.7f, duck = 0.5f, colour = 0.2f; };
class Engine
{
public:
    std::atomic<float> shownDuckDb { 0 }, shownWet { 0 };
    void prepare (double s) { sr = s; len = (int) (sr * 4.2); for (auto& b : buf) b.assign ((size_t) len, 0.0f); reset(); }
    void reset() { for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f); for (auto& f : hp) { f.highpass (sr, 220, 0.707); f.clear(); } for (auto& f : lp) f.clear(); pos = 0; timeA = timeB = -1; fade = 0; env = 0; duck = 1; gain = -1; toneNow = -1; lfo = 0; meter = 0; }
    void process (float* const* io, int ch, int n, const Settings& s)
    {
        if (std::abs (s.tone - toneNow) > 1e-4f) { toneNow = s.tone; for (auto& f : lp) f.lowpass (sr, 1200 * std::pow (10.0, (double) s.tone), 0.6); }
        const double want = std::max (0.02, std::min (4.0, s.seconds)) * sr, level = s.levelDb <= -39.9f ? 0 : toGain (s.levelDb);
        if (timeA < 0) timeA = want;
        if (gain < 0) gain = level;
        for (int i = 0; i < n; ++i)
        {
            if (fade == 0 && std::abs (want - timeA) > 1) { timeB = want; fade = fadeLen = (int) (0.06 * sr); } // change time without pitch jumps
            double m = 0; for (int c = 0; c < ch; ++c) m += io[c][i];
            m /= ch; if (! std::isfinite (m)) m = 0;
            lfo += 2 * kPi * 0.7 / sr; if (lfo > 2 * kPi) lfo -= 2 * kPi;
            const double wob = s.colour * 0.0012 * sr * (1 + std::sin (lfo));
            double y[2];
            for (size_t k = 0; k < 2; ++k) { y[k] = at (buf[k], timeA + wob); if (fade > 0) { const double g = (double) fade / fadeLen; y[k] = y[k] * g + at (buf[k], timeB + wob) * (1 - g); } }
            if (fade > 0 && --fade == 0) timeA = timeB;
            const double w = s.width, f = std::min (0.92f, s.repeats);
            const double in[2] { m + f * ((1 - w) * y[0] + w * y[1]), m * (1 - w) + ((1 - w) * f * y[1] + w * std::max (f, 0.5) * y[0]) };
            for (size_t k = 0; k < 2; ++k) { double v = hp[k].run (lp[k].run (in[k])); const double d = 1 + 3 * s.colour; v = std::tanh (v * d) / d; buf[k][(size_t) pos] = std::abs (v) < 1e-15 ? 0.0f : (float) v; }
            pos = (pos + 1) % len;
            env = std::max (std::abs (m), env * (1 - 1 / (0.05 * sr)));
            const double dw = toGain (-15.0 * s.duck * std::min (1.0, std::max (0.0, (toDb (env) + 46) / 20))); duck += (dw - duck) / ((dw < duck ? 0.01 : 0.2) * sr); gain += (level - gain) / (0.03 * sr);
            const double g = duck * gain; if (ch == 1) io[0][i] += (float) (0.7 * (y[0] + y[1]) * g); else { io[0][i] += (float) (y[0] * g); io[1][i] += (float) (y[1] * g); }
            meter = std::max ((std::abs (y[0]) + std::abs (y[1])) * g, meter * (1 - 1 / (0.15 * sr)));
        }
        shownDuckDb = (float) toDb (duck); shownWet = (float) meter;
    }
private:
    double at (const std::vector<float>& b, double d) const
    { double p = pos - std::max (2.0, d); while (p < 0) p += len; const int i = (int) p; const double t = p - i; auto q = [&] (int o) { return (double) b[(size_t) ((i + o + len) % len)]; }; const double a = q (-1), c = q (0), e = q (1), g = q (2); return c + 0.5 * t * (e - a + t * (2 * a - 5 * c + 4 * e - g + t * (3 * (c - e) + g - a))); }
    double sr = 44100, timeA = -1, timeB = -1, env = 0, duck = 1, gain = -1, lfo = 0, meter = 0; int len = 1, pos = 0, fade = 0, fadeLen = 1; float toneNow = -1; std::array<std::vector<float>, 2> buf; std::array<Biquad, 2> hp, lp;
};
} // namespace pl
