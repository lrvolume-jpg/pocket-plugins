#pragma once
// FireballVerb audio engine: smooth stereo reverb that steps back while the voice is sounding. The voice itself is passed on untouched.
#include "../Common/Dsp.h"
namespace pv
{
using namespace dsp0;
struct Settings { float levelDb = -14, decay = 1.6f, preMs = 25, tone = 0.5f, lowCut = 250, duck = 0.4f; int type = 1; };
class Engine
{
public:
    std::atomic<float> shownDuckDb { 0 }, shownWet { 0 };
    void prepare (double s) { sr = s; for (auto& l : line) l.assign ((size_t) (sr * 0.16), 0.0f); for (auto& a : ap) a.assign ((size_t) (sr * 0.03), 0.0f); pre.assign ((size_t) (sr * 0.25), 0.0f); reset(); }
    void reset() { for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f); for (auto& a : ap) std::fill (a.begin(), a.end(), 0.0f); std::fill (pre.begin(), pre.end(), 0.0f); damp = {}; hp.clear(); pos = 0; typeNow = -1; cutNow = -1; env = 0; duck = 1; gain = -1; meter = 0; lfo = 0; swap = 1; }
    void process (float* const* io, int ch, int n, const Settings& s)
    {
        constexpr double ms[] { 31.3, 36.7, 41.9, 47.3, 53.9, 59.3, 67.1, 73.7 }, am[] { 4.1, 6.7, 9.7, 13.3 }, size[] { 0.45, 0.85, 1.7 };
        if (s.lowCut != cutNow) { cutNow = s.lowCut; hp.highpass (sr, s.lowCut, 0.707); }
        if (typeNow < 0) typeNow = s.type;
        const double level = s.levelDb <= -39.9f ? 0 : toGain (s.levelDb), dk = std::exp (-2 * kPi * (1500 * std::pow (8.0, (double) s.tone)) / sr); if (gain < 0) gain = level;
        const int L = (int) line[0].size(), P = (int) pre.size(), A = (int) ap[0].size(), pd = std::min (P - 1, std::max (1, (int) (s.preMs * 0.001 * sr)));
        for (int i = 0; i < n; ++i)
        {
            if (typeNow != s.type) { swap -= 1 / (0.03 * sr); if (swap <= 0) { swap = 0; typeNow = s.type; for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f); } } else swap = std::min (1.0, swap + 1 / (0.03 * sr));
            const double z = size[typeNow];
            double m = 0; for (int c = 0; c < ch; ++c) m += io[c][i];
            m /= ch; if (! std::isfinite (m)) m = 0;
            pre[(size_t) (pos % P)] = (float) hp.run (m); double x = pre[(size_t) ((pos - pd + P) % P)];
            for (size_t k = 0; k < 4; ++k) { const int d = (int) (am[k] * 0.001 * sr); const double b = ap[k][(size_t) ((pos - d + A * 1000000LL) % A)], v = x + 0.65 * b; ap[k][(size_t) (pos % A)] = (float) v; x = b - 0.65 * v; }
            lfo += 2 * kPi * 0.6 / sr; if (lfo > 2 * kPi) lfo -= 2 * kPi;
            double o[8], sum = 0;
            for (size_t k = 0; k < 8; ++k)
            {
                const double d = ms[k] * z * 0.001 * sr + 0.00025 * sr * (1 + std::sin (lfo + (double) k * 0.9)), fp = (double) pos - d; const int64_t ip = (int64_t) std::floor (fp); const double t = fp - (double) ip;
                const double v = line[k][(size_t) ((ip + L) % L)] * (1 - t) + line[k][(size_t) ((ip + 1 + L) % L)] * t;
                damp[k] = v + (damp[k] - v) * dk; o[k] = damp[k] * std::pow (10.0, -3 * ms[k] * z * 0.001 / s.decay); sum += o[k];
            }
            for (size_t k = 0; k < 8; ++k) { const double v = x + o[k] - sum * 0.25; line[k][(size_t) (pos % L)] = std::abs (v) < 1e-15 ? 0.0f : (float) v; }
            pos = (pos + 1) % (L * (int64_t) P * A);
            env = std::max (std::abs (m), env * (1 - 1 / (0.05 * sr))); const double dw = toGain (-12.0 * s.duck * std::min (1.0, std::max (0.0, (toDb (env) + 46) / 20))); duck += (dw - duck) / ((dw < duck ? 0.01 : 0.25) * sr); gain += (level - gain) / (0.03 * sr);
            const double g = duck * gain * swap * 0.5, l = (o[0] - o[2] + o[4] - o[6]) * g, r = (o[1] - o[3] + o[5] - o[7]) * g;
            if (ch == 1) io[0][i] += (float) (0.7 * (l + r)); else { io[0][i] += (float) l; io[1][i] += (float) r; }
            meter = std::max (std::abs (l) + std::abs (r), meter * (1 - 1 / (0.15 * sr)));
        }
        shownDuckDb = (float) toDb (duck); shownWet = (float) meter;
    }
private: double sr = 44100, env = 0, duck = 1, gain = -1, meter = 0, lfo = 0, swap = 1; float cutNow = -1; int typeNow = -1; int64_t pos = 1; std::array<std::vector<float>, 8> line; std::array<std::vector<float>, 4> ap; std::vector<float> pre; std::array<double, 8> damp {}; Biquad hp;
};
} // namespace pv
