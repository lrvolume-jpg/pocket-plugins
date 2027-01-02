#pragma once
// FireballTune audio engine. Plain C++, no framework, so it can be tested alone.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace pt
{
constexpr double kPi = 3.14159265358979323846;

struct Settings
{
    int   key = 0;            // 0 = C
    int   scale = 0;          // see scaleMask()
    float retuneMs = 20.0f;   // 0 = robotic, 200 = gentle
    float amount = 1.0f;      // 0..1 how far towards the note
    float tighten = 0.0f;     // 0..1 how far towards the beat
    double gridBeats = 0.5;   // 1 = quarter, .5 = eighth, .25 = sixteenth
    float feelMs = 0.0f;      // moves the grid early (-) or late (+)
    float polish = 0.0f;      // 0..1 EQ and compression
    float echo = 0.0f;        // 0..1 tempo echo
};

struct Transport { bool playing = false; double bpm = 120.0; double ppq = 0.0; };

inline uint32_t scaleMask (int s)
{
    auto m = [] (std::initializer_list<int> n) { uint32_t r = 0; for (int i : n) r |= 1u << i; return r; };
    switch (s)
    {
        case 1:  return m ({ 0, 2, 4, 5, 7, 9, 11 });
        case 2:  return m ({ 0, 2, 3, 5, 7, 8, 10 });
        case 3:  return m ({ 0, 2, 3, 5, 7, 8, 11 });
        case 4:  return m ({ 0, 2, 4, 7, 9 });
        case 5:  return m ({ 0, 3, 5, 7, 10 });
        default: return 0xfff;
    }
}

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run (double x) { double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void clear() { z1 = z2 = 0; }
    void set (double B0, double B1, double B2, double A0, double A1, double A2)
    { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    static double w (double sr, double f) { return 2 * kPi * std::min (f, sr * 0.45) / sr; }
    void lowpass (double sr, double f, double q)
    { double o = w (sr, f), c = cos (o), al = sin (o) / (2 * q); set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    void highpass (double sr, double f, double q)
    { double o = w (sr, f), c = cos (o), al = sin (o) / (2 * q); set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    void peak (double sr, double f, double q, double db)
    { double A = pow (10, db / 40), o = w (sr, f), c = cos (o), al = sin (o) / (2 * q);
      set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A); }
    void highshelf (double sr, double f, double db)
    { double A = pow (10, db / 40), o = w (sr, f), c = cos (o), s = 2 * sqrt (A) * sin (o) * 0.70710678;
      set (A * ((A + 1) + (A - 1) * c + s), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - s),
           (A + 1) - (A - 1) * c + s, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - s); }
};

class Engine
{
public:
    static constexpr double kBaseMs = 35.0, kTightMs = 100.0, kMaxShiftMs = 90.0;

    // Written by the audio thread, read by the display.
    std::atomic<float> shownSung { 0 }, shownTarget { 0 }, shownShiftMs { 0 };

    static int latencyFor (double sampleRate, bool tightenOn)
    { return (int) std::lround ((kBaseMs + (tightenOn ? kTightMs : 0.0)) * 0.001 * sampleRate); }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        size = 1; while (size < (int64_t) (sr * 0.7)) size <<= 1;
        mask = size - 1;
        for (auto& r : ring) r.assign ((size_t) size, 0.0f);
        mono.assign ((size_t) size, 0.0f);

        dec = std::max (1, (int) std::lround (sr / 24000.0));
        dsr = sr / dec;
        tauMax = (int) (dsr / 70.0); tauMin = std::max (2, (int) (dsr / 1000.0));
        win = (int) (dsr * 0.025);
        det.assign ((size_t) (win + tauMax + 4), 0.0f); lin = det;
        nd.assign ((size_t) tauMax + 2, 0.0f);
        hop = std::max (1, (int) std::lround (dsr * 0.005)) * dec;
        track.assign (512, 0.0f);

        if (sinc.empty())
        {
            sinc.resize ((kPhases + 1) * kTaps);
            for (int ph = 0; ph <= kPhases; ++ph)
            {
                double sum = 0, fr = (double) ph / kPhases;
                for (int i = 0; i < kTaps; ++i)
                {
                    double x = i - (kTaps / 2 - 1) - fr, u = x / (kTaps / 2);
                    double v = std::abs (x) < 1e-9 ? 1.0 : sin (kPi * x) / (kPi * x);
                    double wn = std::abs (u) >= 1 ? 0.0 : 0.42 + 0.5 * cos (kPi * u) + 0.08 * cos (2 * kPi * u);
                    sinc[(size_t) (ph * kTaps + i)] = (float) (v * wn); sum += v * wn;
                }
                for (int i = 0; i < kTaps; ++i) sinc[(size_t) (ph * kTaps + i)] /= (float) sum;
            }
        }
        for (auto& e : echoBuf) e.assign ((size_t) (sr * 2.2), 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0f);
        std::fill (mono.begin(), mono.end(), 0.0f);
        std::fill (track.begin(), track.end(), 0.0f);
        std::fill (det.begin(), det.end(), 0.0f);
        for (auto& e : echoBuf) std::fill (e.begin(), e.end(), 0.0f);
        for (auto& f : detLp) { f.lowpass (sr, 2500, 0.707); f.clear(); }
        for (auto& c : eq) for (auto& b : c) b.clear();
        for (auto& b : echoLp) b.clear();
        for (auto& b : echoHp) b.clear();
        // Start well past zero so reads never touch negative positions.
        now = size; detPos = 0; rawF[0] = rawF[1] = 0;
        latency = 0; polishNow = -1; echoPos = 0; compEnv = 0;
        envFast = envPeak = envGap = 0; wasSounding = false; quietSince = gapStart = gapEnd = 0; std::fill (envHist.begin(), envHist.end(), 0.0f); envIdx = 0; lastOnset = 0; lastGrid = -1e18;
        ratio = 1; corr = 0; wasVoiced = false; note = -1000; ctl = 0; fade = 0; period = 0;
    }

    void process (float* const* io, int channels, int n, const Settings& s, const Transport& tr)
    {
        const int want = latencyFor (sr, s.tighten > 0.001f);
        if (want != latency)
        {
            latency = want; base = want; read = (double) (now - want); fade = 0;
            rampCount = 0; delayNow = base; lastShift = 0;
        }
        channels = std::min (channels, 2);
        updatePolish (s.polish);
        const double beatsPerSample = tr.bpm / (60.0 * sr);
        const float echoSamples = (float) std::min (0.75 * 60.0 / std::max (30.0, tr.bpm) * sr, sr * 2.0);

        for (int i = 0; i < n; ++i)
        {
            float m = 0;
            for (int c = 0; c < channels; ++c) { float x = io[c][i]; if (! std::isfinite (x)) x = 0; ring[(size_t) c][(size_t) (now & mask)] = x; m += x; }
            m /= (float) channels;
            mono[(size_t) (now & mask)] = m;
            detect (m);
            findOnset (m, s, tr, tr.ppq + i * beatsPerSample, beatsPerSample);

            const double target = targetDelay();
            if (--ctl <= 0) { ctl = 32; control (s); }
            splice (target);

            float g = 1;
            if (fade > 0) g = 0.5f - 0.5f * (float) cos (kPi * (fadeLen - fade + 0.5) / fadeLen);
            float out[2] {};
            for (int c = 0; c < channels; ++c)
            {
                out[c] = tap (ring[(size_t) c], read);
                if (fade > 0) out[c] = out[c] * g + tap (ring[(size_t) c], oldRead) * (1 - g);
            }
            read += ratio;
            if (fade > 0) { oldRead += ratio; --fade; }

            finish (out, channels, s, echoSamples);
            for (int c = 0; c < channels; ++c) io[c][i] = out[c];
            ++now;
        }
    }

private:
    static constexpr int kTaps = 16, kPhases = 512;
    double sr = 44100, dsr = 22050;
    int64_t size = 0, mask = 0, now = 0;
    std::array<std::vector<float>, 2> ring, echoBuf;
    std::vector<float> mono, det, lin, nd, track, sinc;

    float tap (const std::vector<float>& r, double pos) const
    {
        const int64_t ip = (int64_t) std::floor (pos);
        const float fp = (float) (pos - (double) ip) * kPhases;
        const int ph = std::min (kPhases - 1, (int) fp); const float a = fp - (float) ph;
        const float* t = &sinc[(size_t) (ph * kTaps)];
        float y = 0;
        for (int i = 0; i < kTaps; ++i)
            y += r[(size_t) ((ip - (kTaps / 2 - 1) + i) & mask)] * (t[i] + a * (t[i + kTaps] - t[i]));
        return y;
    }

    // ---- Pitch detection (YIN on a filtered, decimated copy) ----
    std::array<Biquad, 2> detLp; int dec = 2, tauMax = 0, tauMin = 0, win = 0, hop = 0; int64_t detPos = 0; float rawF[2] {};

    void detect (float m)
    {
        const float lp = (float) detLp[1].run (detLp[0].run (m));
        if (now % dec == 0) { det[(size_t) (detPos % (int64_t) det.size())] = lp; ++detPos; }
        if (now % hop != 0) return;

        const int len = (int) det.size();
        for (int i = 0; i < len; ++i) lin[(size_t) i] = det[(size_t) ((detPos + i) % len)];
        const float f = yin (lin.data() + len);
        // Median of three removes single-frame octave slips.
        const float a = rawF[0], b = rawF[1];
        const float med = std::max (std::min (a, b), std::min (std::max (a, b), f));
        track[(size_t) ((now / hop - 1) & 511)] = med; // belongs to the previous frame
        track[(size_t) ((now / hop) & 511)] = f;
        rawF[0] = b; rawF[1] = f;
    }

    float yin (const float* end)
    {
        double e = 0; for (int j = 1; j <= win; ++j) e += end[-j] * end[-j];
        if (e / win < 1.0e-8) return 0; // below about -80 dB, so quiet takes still work
        double run = 0; nd[0] = 1; int best = -1;
        for (int t = 1; t <= tauMax; ++t)
        {
            float d = 0; const float* a = end - win; const float* b = a - t;
            for (int j = 0; j < win; ++j) { const float x = a[j] - b[j]; d += x * x; }
            run += d; nd[(size_t) t] = run > 0 ? (float) (d * t / run) : 1.0f;
        }
        for (int t = tauMin; t < tauMax; ++t)
            if (nd[(size_t) t] < 0.15f) { while (t + 1 < tauMax && nd[(size_t) t + 1] < nd[(size_t) t]) ++t; best = t; break; }
        if (best < 0) return 0;
        const float y0 = nd[(size_t) best - 1], y1 = nd[(size_t) best], y2 = nd[(size_t) best + 1], q = y0 - 2 * y1 + y2;
        const float shift = std::abs (q) > 1e-9f ? 0.5f * (y0 - y2) / q : 0.0f;
        return (float) (dsr / (best + std::max (-1.0f, std::min (1.0f, shift))));
    }

    // ---- Note choice and retune ----
    double ratio = 1, corr = 0, read = 0, oldRead = 0, period = 0; int note = -1000, ctl = 0; bool wasVoiced = false;

    static int nearest (double midi, uint32_t scale, int key)
    {
        int best = (int) std::lround (midi); double bd = 1e9;
        for (int k = (int) midi - 7; k <= (int) midi + 8; ++k)
            if (scale >> ((((k - key) % 12) + 12) % 12) & 1u) { double d = std::abs (midi - k); if (d < bd) { bd = d; best = k; } }
        return best;
    }

    void control (const Settings& s)
    {
        // Frame time that describes the audio now being read out.
        const double f0 = period > 0 ? sr / period : 200.0;
        const double centreLag = 0.5 * (win + dsr / f0) * dec;
        int64_t frame = (int64_t) std::lround ((read + centreLag) / hop);
        frame = std::max<int64_t> (std::min (frame, now / hop), now / hop - 500);
        const float f = track[(size_t) (frame & 511)];
        const double dt = 32.0 / sr;
        if (f > 0)
        {
            period = sr / f;
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            const uint32_t sc = scaleMask (s.scale);
            const int k = nearest (midi, sc, s.key);
            const bool held = wasVoiced && (sc >> ((((note - s.key) % 12) + 12) % 12) & 1u);
            if (! held || std::abs (midi - k) + 0.2 < std::abs (midi - note)) note = k; // hysteresis stops flutter
            const double want = (note - midi) * s.amount;
            if (! wasVoiced) corr = want;
            else corr += (want - corr) * (s.retuneMs < 0.5f ? 1.0 : 1.0 - std::exp (-dt * 1000.0 / s.retuneMs));
            wasVoiced = true;
            shownSung = (float) midi; shownTarget = (float) (midi + corr);
        }
        else { period = 0; wasVoiced = false; corr *= std::exp (-dt / 0.004); shownSung = 0; shownTarget = 0; }
        ratio = std::pow (2.0, corr / 12.0);
        if (std::abs (ratio - 1) < 1e-6) ratio = 1;
    }

    // ---- Read head: whole-period jumps keep pitch and timing independent ----
    int fade = 0, fadeLen = 1;

    double match (double a, double b, double span, int len) const
    {
        const int64_t ia = (int64_t) a; double bestScore = -1e18, best = b;
        const int st = std::max (1, (int) (sr / 48000));
        for (int64_t o = (int64_t) -span; o <= (int64_t) span; ++o)
        {
            const int64_t ib = (int64_t) b + o;
            if (ib + len + 12 >= now) break;
            double xy = 0, yy = 1e-9;
            for (int j = 0; j < len; j += st)
            { const float x = mono[(size_t) ((ia + j) & mask)], y = mono[(size_t) ((ib + j) & mask)]; xy += x * y; yy += y * y; }
            const double sc = xy / std::sqrt (yy);
            if (sc > bestScore) { bestScore = sc; best = b + (double) o; }
        }
        return best;
    }

    void splice (double target)
    {
        if (fade > 0) return;
        const double err = (double) now - read - target;
        double dest = read; int len;
        if (period > 0)
        {
            if (std::abs (err) < 0.55 * period) return;
            const double k = std::round (err / period);
            if (k == 0) return;
            len = (int) std::min (period, sr * 0.010);
            dest = read + k * period;
            if (std::abs (k) > 1) dest = match (read, dest, std::min (period * 0.15, sr * 0.001), len);
        }
        else
        {
            if (std::abs (err) < sr * 0.003) return;
            len = (int) (sr * 0.005);
            dest = match (read, read + err, sr * 0.0025, len);
        }
        if (dest + len * 1.1 + 12 >= (double) now) return;
        oldRead = read; read = dest; fadeLen = fade = std::max (8, len);
    }

    // ---- Timing: find syllable starts, glide the delay so they land on the grid ----
    struct Ramp { double t0, t1, d0, d1; };
    std::array<Ramp, 8> ramps {}; int rampCount = 0; double base = 0, delayNow = 0, lastShift = 0, lastGrid = -1e18;
    int latency = 0; float envFast = 0, envPeak = 0, envGap = 0; bool wasSounding = false; int64_t quietSince = 0, gapStart = 0, gapEnd = 0; std::array<float, 32> envHist {}; int envIdx = 0; int64_t lastOnset = 0;

    double targetDelay()
    {
        while (rampCount > 0)
        {
            const Ramp& r = ramps[0]; const double t = (double) now;
            if (t >= r.t1) { delayNow = r.d1; for (int i = 1; i < rampCount; ++i) ramps[(size_t) i - 1] = ramps[(size_t) i]; --rampCount; continue; }
            if (t > r.t0) delayNow = r.d0 + (r.d1 - r.d0) * (t - r.t0) / (r.t1 - r.t0);
            break;
        }
        return delayNow;
    }

    void findOnset (float m, const Settings& s, const Transport& tr, double ppqNow, double bps)
    {
        const float a = std::abs (m);
        envFast = a > envFast ? envFast + (a - envFast) * (float) (1 - std::exp (-1.0 / (0.0015 * sr)))
                              : envFast * (float) std::exp (-1.0 / (0.012 * sr));
        envPeak = std::max (envFast, envPeak * (float) (1 - 1 / (8 * sr))); // adapts to how loud the take was recorded
        // Remember the silence before each word: that is the only place where time may be added or removed.
        envGap = std::max (a, envGap * (float) (1 - 1 / (0.004 * sr)));
        const bool sounding = envGap > std::max (0.0003f, 0.02f * envPeak);
        if (sounding && ! wasSounding) { gapStart = quietSince; gapEnd = now - (int64_t) (0.001 * sr); }
        if (! sounding && wasSounding && now - gapEnd > (int64_t) (0.012 * sr)) quietSince = now; // a tick inside a pause doesn't end it
        wasSounding = sounding;
        const int step = std::max (1, (int) (sr * 0.002));
        if (now % step != 0) return;
        float low = 1e9f; for (int k = 4; k < 32; ++k) low = std::min (low, envHist[(size_t) ((envIdx - k + 64) % 32)]);
        envHist[(size_t) envIdx] = envFast; envIdx = (envIdx + 1) % 32;
        if (s.tighten <= 0.001f || ! tr.playing || tr.bpm < 20) { if (s.tighten > 0.001f && ! tr.playing) lastGrid = -1e18; return; }
        if (envFast < std::max (0.0006f, 0.05f * envPeak) || envFast < 2.8f * low || now - lastOnset < (int64_t) (0.09 * sr)) return;

        const int64_t onset = now - (int64_t) (0.002 * sr);
        lastOnset = now;
        const double feel = s.feelMs * 0.001 * sr * bps;
        const double at = ppqNow - (double) (now - onset) * bps;
        const double line = std::round ((at - feel) / s.gridBeats) * s.gridBeats + feel;
        const double maxShift = kMaxShiftMs * 0.001 * sr;
        double shift = (line - at) / bps;
        if (line < lastGrid - 2 * s.gridBeats) lastGrid = -1e18;            // the song looped
        if (std::abs (line - lastGrid) < 1e-6) shift = lastShift;          // second syllable on one line rides along
        else if (std::abs (shift) > maxShift) shift = 0;                   // too far off to be a mistake
        else { shift *= s.tighten; lastGrid = line; }

        const double d0 = rampCount > 0 ? ramps[(size_t) rampCount - 1].d1 : delayNow;
        // No pause before this syllable means it belongs to the word before it, so they move together.
        if (onset - gapEnd > (int64_t) (0.04 * sr) || gapEnd - gapStart < (int64_t) (0.015 * sr)) { lastShift = d0 - base; return; }
        double d1 = base + shift;
        d1 = std::max (d1, d0 - std::max (0.0, (double) (gapEnd - gapStart) - 0.012 * sr)); // never skip more than the pause
        const double ready = std::max ((double) now, (double) gapStart + d0);                // wait until the last word has been heard
        d1 = std::max (d1, ready + 0.012 * sr - (double) gapEnd + 0.006 * sr);
        if (d1 > base + maxShift) { lastShift = d0 - base; return; }
        shift = d1 - base;
        const double t0 = ready, t1 = (double) gapEnd + d1 - 0.006 * sr;
        if (rampCount >= 8 || t1 < t0 + 0.010 * sr) return;
        ramps[(size_t) rampCount++] = { t0, t1, d0, d1 };
        lastShift = shift;
        shownShiftMs = (float) (shift * 1000.0 / sr);
    }

    // ---- Polish and echo ----
    std::array<std::array<Biquad, 4>, 2> eq; std::array<Biquad, 2> echoLp, echoHp;
    float polishNow = -1; double compEnv = 0; int echoPos = 0;

    void updatePolish (float p)
    {
        if (std::abs (p - polishNow) < 1e-4f) return;
        polishNow = p;
        for (int c = 0; c < 2; ++c)
        {
            auto& e = eq[(size_t) c];
            e[0].highpass (sr, 20 + 75 * p, 0.707); e[1].peak (sr, 280, 1.0, -4.0 * p);
            e[2].peak (sr, 3500, 0.8, 2.5 * p);     e[3].highshelf (sr, 9500, 3.5 * p);
            echoLp[(size_t) c].lowpass (sr, 4000, 0.707); echoHp[(size_t) c].highpass (sr, 300, 0.707);
        }
    }

    void finish (float* o, int channels, const Settings& s, float echoSamples)
    {
        if (s.polish > 0.001f)
        {
            double pk = 0;
            for (int c = 0; c < channels; ++c)
            { double x = o[c]; for (auto& b : eq[(size_t) c]) x = b.run (x); o[c] = (float) x; pk = std::max (pk, std::abs (x)); }
            compEnv += (pk - compEnv) * (pk > compEnv ? 1 - std::exp (-1 / (0.005 * sr)) : 1 - std::exp (-1 / (0.12 * sr)));
            const double db = 20 * std::log10 (compEnv + 1e-6), over = std::max (0.0, db + 24.0);
            const double g = std::pow (10, (-over * 0.6 * s.polish + 5.0 * s.polish) / 20);
            for (int c = 0; c < channels; ++c) o[c] = (float) (o[c] * g);
        }
        const int len = (int) echoBuf[0].size();
        for (int c = 0; c < channels; ++c)
        {
            auto& b = echoBuf[(size_t) c];
            const float wet = b[(size_t) ((echoPos - (int) echoSamples + 2 * len) % len)];
            const float in = (float) echoHp[(size_t) c].run (echoLp[(size_t) c].run (o[c] + wet * 0.38f));
            b[(size_t) echoPos] = std::abs (in) < 1e-15f ? 0.0f : in;
            o[c] += wet * s.echo * 0.6f;
        }
        echoPos = (echoPos + 1) % len;
    }
};
} // namespace pt
