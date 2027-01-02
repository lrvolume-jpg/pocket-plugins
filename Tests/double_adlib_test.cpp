// Measures FireballDouble and FireballAdlib. Build: c++ -O3 -std=c++17 double_adlib_test.cpp
#include "../Adlib/Engine.h"
#include "../Double/Engine.h"
#include <chrono>
#include <cstdio>
#include <random>
using V = std::vector<float>; static int fails = 0;
static void check (bool ok, const char* n, double v) { printf ("%s %-58s %.4f\n", ok ? "PASS" : "FAIL", n, v); fails += ! ok; }
static V voice (double sr, double sec, double level, double f0, double from = 0, double to = 1e9, bool words = true)
{ V x ((size_t) (sr * sec)); double ph = 0; for (size_t i = 0; i < x.size(); ++i) { double t = i / sr, w = fmod (t, .45), f = f0 * (1 + .01 * sin (t * 30)), y = 0; ph += f / sr; double a = ! words ? 1 : w < .35 ? std::min (1., w / .01) * std::min (1., (.35 - w) / .02) : 0; if (t < from || t > to) a = 0; for (int h = 1; h * f < 8000; ++h) y += (1 / (1 + pow ((h * f - 650) / 220, 2)) + .3 / (1 + pow ((h * f - 1500) / 300, 2)) + .1 / (1 + pow ((h * f - 3000) / 400, 2)) + .01) * sin (2 * dsp0::kPi * h * ph); x[i] = (float) (level * a * y); } return x; }
static double rms (const V& v, double sr, double a, double b) { double q = 0; size_t n = 0; for (size_t i = (size_t) (a * sr); i < (size_t) (b * sr); ++i, ++n) q += v[i] * v[i]; return 10 * log10 (q / n + 1e-14); }
int main()
{
    for (double sr : { 44100., 96000. })
    {
        printf ("-- %.0f Hz\n", sr); V in = voice (sr, 8, .15, 210), out[2][2];
        for (int only = 0; only < 2; ++only) { V L = in, R = in; pd::Engine e; e.prepare (sr); pd::Settings s; s.doublesOnly = only; s.voices = 4; for (size_t i = 0; i < in.size(); i += 256) { float* p[2] { &L[i], &R[i] }; e.process (p, 2, (int) std::min<size_t> (256, in.size() - i), s); } out[only][0] = L; out[only][1] = R; }
        double worst = 0; for (size_t i = 0; i < in.size(); ++i) for (int c = 0; c < 2; ++c) worst = std::max (worst, (double) std::abs (out[0][c][i] - (in[i] + out[1][c][i]))); check (worst == 0, "double: main voice changed by", worst);
        double lv = rms (out[1][0], sr, 1, 8) - rms (in, sr, 1, 8); check (lv < -4 && lv > -15, "double: doubles vs main at -9 dB setting (dB)", lv);
        double xy = 0, xx = 0, yy = 0; for (size_t i = (size_t) sr; i < in.size(); ++i) { double a = out[1][0][i], b = out[1][1][i]; xy += a * b; xx += a * a; yy += b * b; } check (std::abs (xy / sqrt (xx * yy)) < .5, "double: left/right likeness (0 = wide, 1 = mono)", xy / sqrt (xx * yy));
        // Smoothness on a steady tone: a click shows up as an outsized second difference.
        V tone ((size_t) (sr * 12)); for (size_t i = 0; i < tone.size(); ++i) tone[i] = (float) (.3 * sin (2 * dsp0::kPi * 220 * i / sr)); V a = tone, b = tone; pd::Engine e; e.prepare (sr); pd::Settings s; s.doublesOnly = true; s.levelDb = 0; for (size_t i = 0; i < a.size(); i += 512) { float* p[2] { &a[i], &b[i] }; e.process (p, 2, (int) std::min<size_t> (512, a.size() - i), s); }
        double c = 0, r = .3 * pow (2 * dsp0::kPi * 220 / sr, 2); for (size_t i = (size_t) sr; i < a.size(); ++i) c = std::max (c, (double) std::abs (a[i] - 2 * a[i - 1] + a[i - 2])); check (c / r < 3, "double: roughest moment vs clean tone (clicks)", c / r);
        double zc = 0; for (size_t i = (size_t) sr; i < a.size(); ++i) zc += a[i - 1] < 0 && a[i] >= 0; double cents = 1200 * log2 (zc / 11 / 220); check (std::abs (cents) < 60, "double: left voice average detune (cents)", cents);

        V lead = voice (sr, 12, .2, 180, 0, 6);
        auto ad = [&] (V x, bool side, pa::Settings s, pa::Engine* k = nullptr) { V R = x; pa::Engine o; auto& e2 = k ? *k : o; e2.prepare (sr); for (size_t i = 0; i < x.size(); i += 256) { float* p[2] { &x[i], &R[i] }; const float* l[1] { &lead[i] }; e2.process (p, 2, l, side, (int) std::min<size_t> (256, x.size() - i), s); } for (size_t i = 0; i < x.size(); ++i) x[i] = .5f * (x[i] + R[i]); return x; };
        pa::Settings q; q.effect = q.echo = q.space = q.width = 0; V low = voice (sr, 12, .04, 260), high = voice (sr, 12, .4, 260);
        V y = ad (low, true, q), z = ad (high, true, q); double d = std::abs (rms (y, sr, 8, 12) - rms (z, sr, 8, 12)); check (d < 2.5, "adlib: 20 dB recording difference becomes (dB)", d);
        double un = rms (y, sr, 9, 12) - rms (lead, sr, 2, 6); check (un < -3 && un > -11, "adlib: sits under the lead by (dB)", un);
        double dk = rms (y, sr, 3, 5.8) - rms (y, sr, 9, 11.8); check (dk < -3, "adlib: drops while the lead sings (dB)", dk);
        V hush (low.size(), 0.f); double lk = 0; for (float v : ad (hush, true, pa::Settings())) lk = std::max (lk, (double) std::abs (v)); check (lk < 1e-9, "adlib: lead leaking into the ad-lib track", lk);
        for (int st = 0; st < 4; ++st) { pa::Settings f { 0, 1, 1, 1, 1, 1, st, 140 }; double m = 0; for (float v : ad (voice (sr, 12, 1.5, 260), true, f)) m = std::max (m, std::isfinite (v) ? (double) std::abs (v) : 99.); check (m < .901 && m > .05, "adlib: all maxed, hot input: peak", m); }
    }
    double sr = 48000; V x = voice (sr, 20, .2, 200), r = x; auto t0 = std::chrono::steady_clock::now(); pd::Engine e; e.prepare (sr); pd::Settings s; s.voices = 4; double slow = 0; for (size_t i = 0; i + 128 <= x.size(); i += 128) { float* p[2] { &x[i], &r[i] }; auto a = std::chrono::steady_clock::now(); e.process (p, 2, 128, s); slow = std::max (slow, std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count()); } double c = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() * 5; check (c < 20, "double: CPU, percent of one core", c); printf ("     slowest 128-sample block %.2f ms of 2.67\n", slow * 1000);
    printf ("%d failed\n", fails); return fails;
}
