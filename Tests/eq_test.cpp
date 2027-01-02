// Measures FireballEQ with test tones. Build: c++ -O3 -std=c++17 eq_test.cpp
#include "../EQ/Engine.h"
#include <cstdio>
#include <random>
static int fails = 0; static void check (bool ok, const char* n, double v) { printf ("%s %-56s %.2f\n", ok ? "PASS" : "FAIL", n, v); fails += ! ok; }
static double tone (double sr, double hz, pe::Settings s) { pe::Engine e; e.prepare (sr); double q = 0; int k = 0; for (int i = 0; i < sr; ++i) { float v = (float) (.1 * sin (2 * dsp0::kPi * hz * i / sr)); float* p[1] { &v }; e.process (p, 1, 1, s); if (i > sr / 2) q += v * v, ++k; } return 10 * log10 (q / k / .005); }
int main()
{
    for (double sr : { 44100., 48000., 96000. })
    {
        pe::Settings flat { 20, 0, 0, 0, 0, 0 }; double w = 0; for (double f : { 100., 1000., 8000., 15000. }) w = std::max (w, std::abs (tone (sr, f, flat))); check (w < .1, "flat: largest change (dB)", w);
        pe::Settings s { 100, 3, -4, 5, 0, 4 }; check (tone (sr, 40, s) < -24, "low cut 100: 40 Hz (dB)", tone (sr, 40, s)); check (std::abs (tone (sr, 3000, s) - 5) < 1, "presence +5: 3 kHz (dB)", tone (sr, 3000, s)); check (std::abs (tone (sr, 16000, s) - 4) < 1, "air +4: 16 kHz (dB)", tone (sr, 16000, s));
        std::array<dsp0::Biquad, pe::kFilters> f; pe::design (f, sr, s); double d = 0; for (double h : { 60., 350., 1000., 5000. }) d = std::max (d, std::abs (pe::response (f, sr, h) - tone (sr, h, s))); check (d < .1, "curve on screen matches the sound within (dB)", d);
        pe::Settings m { 20, 0, 0, 0, 1, 0 }; check (tone (sr, 4800, m) < -6, "smooth 100: harsh 4.8 kHz (dB)", tone (sr, 4800, m)); check (tone (sr, 500, m) > -.3, "smooth 100: normal 500 Hz (dB)", tone (sr, 500, m));
    }
    double sr = 48000; pe::Engine e; e.prepare (sr); double last = 0, prev = 0, j = 0; for (int i = 0; i < sr * 2; ++i) { float v = (float) (.3 * sin (2 * dsp0::kPi * 200 * i / sr)); float* p[1] { &v }; pe::Settings s; s.presence = (i / 6000) % 2 ? 9 : -9; s.body = (i / 6000) % 2 ? -9 : 9; s.smooth = 0; e.process (p, 1, 1, s); if (i > 9600) j = std::max (j, std::abs (v - 2 * last + prev)); prev = last; last = v; } check (j < .004, "knobs thrown around: roughest step (clicks)", j * 1000);
    printf ("%d failed\n", fails); return fails;
}
