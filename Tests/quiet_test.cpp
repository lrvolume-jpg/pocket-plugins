// How much changes when the same vocal is recorded far too quietly?
#include "../Tune/Engine.h"
#include "../Mix/Engine.h"
#include "../Adlib/Engine.h"
#include <cstdio>
#include <random>
using V = std::vector<float>; const double sr = 48000; static int fails = 0;
static void check (bool ok, const char* n, double v) { printf ("%s %-60s %.2f\n", ok ? "PASS" : "FAIL", n, v); fails += ! ok; }
static double rms (const V& v, double a, double b) { double q = 0; size_t n = 0; for (size_t i = (size_t) (a * sr); i < (size_t) (b * sr); ++i, ++n) q += v[i] * v[i]; return 10 * log10 (q / n + 1e-14); }
int main()
{
    // Words off the 120 bpm eighth grid by 40 ms, 40 cents sharp, peak near -10 dB, with a mic noise floor near -75 dB.
    V x ((size_t) (sr * 12)); double ph = 0, pk = 0; for (size_t i = 0; i < x.size(); ++i) { double t = i / sr, w = fmod (t - .04 + 10, .5), f = 220 * pow (2, 40 / 1200.), y = 0; ph += f / sr; double a = w < .3 ? std::min (1., w / .008) * std::min (1., (.3 - w) / .03) : 0; for (int h = 1; h < 30; ++h) y += a / h / (1 + pow ((h * f - 700) / 700, 2)) * sin (2 * dsp0::kPi * h * ph); x[i] = (float) y; pk = std::max (pk, std::abs (y)); } for (auto& v : x) v *= (float) (.316 / pk);
    double tune[3], time[3], mix[3], ad[3]; const double drop[] { 0, -20, -35 };
    for (int k = 0; k < 3; ++k)
    {
        std::mt19937 g (2); std::normal_distribution<double> nd; V in = x; for (auto& v : in) v = (float) (v * pow (10, drop[k] / 20) + 1.0e-5 * nd (g));
        auto go = [&] (auto& e, auto f) { V a = in, b = in; e.prepare (sr); for (size_t i = 0; i < a.size(); i += 256) { float* p[2] { &a[i], &b[i] }; f (p, (int) std::min<size_t> (256, a.size() - i), i); } return a; };
        pt::Engine t; pt::Settings ts; ts.tighten = 1; ts.retuneMs = 0; double err = 0; int n = 0; V o = go (t, [&] (float** p, int m, size_t i) { t.process (p, 2, m, ts, { true, 120, i / sr * 2 }); if (t.shownSung > 0) { err += std::abs (t.shownTarget - 57); ++n; } }); tune[k] = n > 100 ? 100 * err / n : 999; time[k] = t.shownShiftMs;
        pm::Engine m; pm::Settings ms; ms.steady = .7f; ms.space = 0; mix[k] = rms (go (m, [&] (float** p, int c, size_t) { m.process (p, 2, nullptr, 0, c, ms); }), 5, 12);
        pa::Engine a; pa::Settings as; as.echo = as.space = 0; ad[k] = rms (go (a, [&] (float** p, int c, size_t) { a.process (p, 2, nullptr, 0, c, as); }), 5, 12);
        printf ("peak %.0f dB: pitch error %.1f cents, timing move %.0f ms, mix level %.1f dB, ad-lib level %.1f dB\n", -10 + drop[k], tune[k], time[k], mix[k], ad[k]);
    }
    check (tune[2] < 5, "tune: pitch error at -45 dB peak (cents)", tune[2]); check (std::abs (time[2] + 40) < 6, "tune: timing move at -45 dB peak, should be -40 (ms)", time[2]);
    check (mix[0] - mix[1] < 1.5, "mix: level lost when recorded 20 dB too quiet (dB)", mix[0] - mix[1]); check (mix[0] - mix[2] < 12, "mix: level lost when recorded 35 dB too quiet (dB)", mix[0] - mix[2]); check (ad[0] - ad[1] < 1.5, "adlib: level lost when recorded 20 dB too quiet (dB)", ad[0] - ad[1]);
    // Room noise alone must not be pumped up as if it were singing.
    std::mt19937 g (5); std::normal_distribution<double> nd; V a ((size_t) sr * 6); for (auto& v : a) v = (float) (5e-4 * nd (g)); V b = a, c = a; pm::Engine m; m.prepare (sr); pm::Settings s; s.space = 0; for (size_t i = 0; i < a.size(); i += 256) { float* p[2] { &a[i], &b[i] }; m.process (p, 2, nullptr, 0, 256 < a.size() - i ? 256 : (int) (a.size() - i), s); } check (rms (a, 3, 6) - rms (c, 3, 6) < 6, "mix: -66 dB room noise raised by (dB)", rms (a, 3, 6) - rms (c, 3, 6));
    // A loud line after a quiet one must not blast.
    V q = x; for (size_t i = 0; i < q.size(); ++i) q[i] *= i < q.size() / 2 ? .03f : 1.f; V r = q; pm::Engine l; l.prepare (sr); for (size_t i = 0; i < q.size(); i += 256) { float* p[2] { &q[i], &r[i] }; l.process (p, 2, nullptr, 0, (int) std::min<size_t> (256, q.size() - i), s); } check (rms (q, 6, 6.5) - rms (q, 10, 12) < 7, "mix: first loud line after a quiet part, overshoot (dB)", rms (q, 6, 6.5) - rms (q, 10, 12));
    printf ("%d failed\n", fails); return fails;
}
