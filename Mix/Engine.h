#pragma once
// FireballMix audio engine. Plain C++, no framework, so it can be tested alone.
#include "../Common/Dsp.h"

namespace pm
{
using namespace dsp0;

struct Settings
{
    float crisp = 0.5f, soften = 0.5f, steady = 0.6f, space = 0.15f, blend = 0.6f; // 0..1
    float placementDb = 0.0f;  // - further back, + further forward
};

class Engine
{
public:
    static constexpr int kBands = 4;
    // Read by the display.
    std::atomic<float> shownRideDb { 0 }, shownSqueezeDb { 0 }, shownSoftenDb { 0 };
    std::array<std::atomic<float>, kBands> shownLiftDb {};
    std::atomic<bool> beatHeard { false };

    static int latencyFor (double sampleRate) { return (int) std::lround (0.0015 * sampleRate); }

    void prepare (double sampleRate)
    {
        sr = sampleRate; look = latencyFor (sr);
        room.prepare (sr); pre.assign ((size_t) (0.018 * sr), 0.0f);
        for (auto& v : dly) v.assign ((size_t) look, 0.0f);
        reqG.assign ((size_t) look + 1, 1.0); boxG.assign ((size_t) look, 1.0);
        reset();
    }

    void reset()
    {
        room.prepare (sr); std::fill (pre.begin(), pre.end(), 0.0f); prePos = 0;
        for (auto& v : dly) std::fill (v.begin(), v.end(), 0.0f);
        std::fill (reqG.begin(), reqG.end(), 1.0); std::fill (boxG.begin(), boxG.end(), 1.0); boxSum = look; dp = 0; rp = 0; limG = 1;
        chan = {}; wv = wb = {}; for (auto& f : bandB) f.clear(); for (auto& f : bandV) f.clear();
        for (auto& c : chan)
        {
            c.hp[0].highpass (sr, 75, 0.541); c.hp[1].highpass (sr, 75, 1.307);
            c.exBand[0].highpass (sr, 2500, 0.707); c.exBand[1].lowpass (sr, std::min (7000.0, sr / 6.5), 0.707); c.exOut.highpass (sr, 5000, 0.707);
            for (int b = 0; b < kBands; ++b) bandpass (c.lift[(size_t) b], b);
        }
        // Loudness weighting: ignores kick and bass so a heavy 808 doesn't push the vocal up.
        for (auto* w : { &wv, &wb }) { (*w)[0].highpass (sr, 250, 0.707); (*w)[1].highshelf (sr, 1800, 4); }
        for (int b = 0; b < kBands; ++b) { bandpass (bandV[(size_t) b], b); bandpass (bandB[(size_t) b], b); }
        roomHp.highpass (sr, 280, 0.707); roomHp.clear(); roomLp.lowpass (sr, 7500, 0.707); roomLp.clear();
        trimPow = 0; trimDb = 0; gateEnv = 0; expG = 1; fastEnv = slowPow = 0; sEnv = fEnv = 0; deG = 1; vPow = bPow = 0; rideDb = 0;
        bPowB = {}; vPowB = {}; liftDb = {}; duck = 0; crispNow = -1; ctl = 0; beatAge = 1e9; expander = 1;
    }

    // beat may be null when no side chain is picked. It is only measured, never sent to the output.
    void process (float* const* io, int channels, const float* const* beat, int beatChannels, int n, const Settings& s)
    {
        channels = std::min (channels, 2);
        updateTone (s.crisp);
        const double aTrim = k (0.8), aFastA = k (0.002), aFastR = k (0.07), aSlow = k (0.06), aDeA = k (0.001), aDeR = k (0.035),
                     aLvl = k (1.0), aBeat = k (0.7), aRide = k (0.5), aBand = k (0.35), aDuck = k (0.15), aGate = k (0.02), aExp = k (0.03), aGR = k (0.2);

        for (int i = 0; i < n; ++i)
        {
            double x[2] {}, pk = 0;
            for (int c = 0; c < channels; ++c)
            { double v = io[c][i]; if (! std::isfinite (v)) v = 0; for (auto& f : chan[(size_t) c].hp) v = f.run (v); x[c] = v; pk = std::max (pk, std::abs (v)); }

            // 1. Steady: slow auto level, then two gentle compressors.
            const double in2 = pk * pk;
            gateEnv += (in2 - gateEnv) * aGate;
            const bool singing = gateEnv > 1.6e-6 && gateEnv > trimPow * 0.01; // about -58 dB, or 20 dB under the usual level
            if (singing) trimPow += (in2 - trimPow) * (trimPow < 1e-8 ? 0.02 : gateEnv > trimPow * 6 ? k (0.05) : aTrim);
            if ((ctl & 31) == 0)
            {
                const double want = trimPow > 1e-8 ? std::max (-12.0, std::min (30.0, -17.0 - 10 * std::log10 (trimPow))) : 0.0;
                trimDb += (want - trimDb) * std::min (1.0, 32 * k (want < trimDb ? 0.04 : 0.25));
                trimG = toGain (trimDb * std::min (1.0, s.steady * 2.0));
                expander = singing ? 1.0 : 1.0 - 0.6 * s.steady; // keeps the boosts from lifting room noise
            }
            expG += (expander - expG) * (expander > expG ? k (0.003) : aExp);
            pk *= trimG;
            fastEnv += (pk - fastEnv) * (pk > fastEnv ? aFastA : aFastR);
            slowPow += (pk * pk - slowPow) * aSlow;
            const double squeeze = (std::max (0.0, toDb (fastEnv) + 14) * 0.72 + std::max (0.0, 10 * std::log10 (slowPow + 1e-12) + 22) * 0.4) * s.steady;
            const double cg = trimG * expG * toGain (4.5 * s.steady - squeeze);

            // 2. Crisp: less mud, more presence and air, a little new top end.
            double full = 0, sib = 0;
            for (int c = 0; c < channels; ++c)
            {
                auto& h = chan[(size_t) c]; double v = x[c] * cg;
                for (auto& f : h.tone) v = f.run (v);
                const double e = h.exBand[1].run (h.exBand[0].run (v)) * 4.0, cl = std::max (-1.0, std::min (1.0, e));
                v += h.exOut.run (cl * cl * cl) * 0.10 * s.crisp;
                h.hi += (v - h.hi) * k (1.0 / (2 * kPi * 4500));
                h.high = v - h.hi;
                full = std::max (full, std::abs (v)); sib = std::max (sib, std::abs (h.high)); x[c] = v;
            }

            // 3. Soften S: turn the top down only while it dominates.
            fEnv += (full - fEnv) * k (0.008); sEnv += (sib - sEnv) * k (0.004);
            double deWant = 1;
            if (sEnv > 0.004) { const double over = toDb (sEnv / (fEnv + 1e-6)) + 7.0; if (over > 0) deWant = toGain (-std::min (14.0, over * 2.6) * s.soften); }
            deG += (deWant - deG) * (deWant < deG ? aDeA : aDeR);
            double mono = 0;
            for (int c = 0; c < channels; ++c) { x[c] -= (1 - deG) * chan[(size_t) c].high; mono += x[c]; }
            mono /= channels;

            // 4. Blend: listen to the beat, ride the level, lift only the bands it covers.
            double bm = 0; for (int c = 0; c < beatChannels; ++c) bm += beat[c][i];
            if (beatChannels > 0) bm /= beatChannels;
            if (! std::isfinite (bm)) bm = 0;
            const double vw = wv[1].run (wv[0].run (mono)), bw = wb[1].run (wb[0].run (bm));
            if (singing) vPow += (vw * vw - vPow) * (vPow < 1e-8 ? 0.01 : aLvl);
            bPow += (bw * bw - bPow) * aBeat;
            const bool beatOn = bPow > 1e-6; // about -60 dB
            beatAge = beatOn ? 0 : beatAge + 1;
            for (size_t b = 0; b < kBands; ++b)
            {
                const double bb = bandB[b].run (bm), vv = bandV[b].run (mono);
                bPowB[b] += (bb * bb - bPowB[b]) * aBand; if (singing) vPowB[b] += (vv * vv - vPowB[b]) * aBand;
            }
            if ((ctl++ & 31) == 0)
            {
                if (beatOn && vPow > 1e-8 && singing)
                {
                    const double want = std::max (-9.0, std::min (9.0, 10 * std::log10 (bPow / vPow) + 2.0));
                    rideDb += (want - rideDb) * 32 * aRide;
                    for (size_t b = 0; b < kBands; ++b)
                    {
                        // How far the beat sits above the levelled vocal in this band.
                        const double cover = 10 * std::log10 ((bPowB[b] + 1e-10) / (vPowB[b] + 1e-10)) - rideDb;
                        liftDb[b] += (std::max (0.0, std::min (4.0, cover * 0.5)) - liftDb[b]) * 32 * aRide;
                    }
                }
                else if (beatAge > 8 * sr) { rideDb *= 1 - 32 * k (2.0); for (auto& l : liftDb) l *= 1 - 32 * k (2.0); }
                for (size_t b = 0; b < kBands; ++b) { liftG[b] = toGain (liftDb[b] * s.blend) - 1; shownLiftDb[b] = (float) (liftDb[b] * s.blend); }
                shownRideDb = (float) (rideDb * s.blend); shownSqueezeDb = (float) squeeze; shownSoftenDb = (float) toDb (deG);
                beatHeard = beatAge < 2 * sr;
                outWant = toGain (rideDb * s.blend + s.placementDb);
            }
            outG += (outWant - outG) * aGR * 8;
            for (int c = 0; c < channels; ++c)
            { double v = x[c], add = 0; for (size_t b = 0; b < kBands; ++b) add += liftG[b] * chan[(size_t) c].lift[b].run (v); x[c] = (v + add) * outG; }

            // 5. Space: a short room that steps back while the words are sounding.
            double m2 = 0; for (int c = 0; c < channels; ++c) m2 += x[c]; m2 /= channels;
            duck += (std::min (1.0, std::abs (m2) * 5) - duck) * aDuck;
            const float p = pre[(size_t) prePos]; pre[(size_t) prePos] = (float) roomLp.run (roomHp.run (m2)); if (++prePos >= (int) pre.size()) prePos = 0;
            double l, r; room.run (p, l, r); const double wet = s.space * 0.9 * (1 - 0.45 * duck);
            if (channels == 1) x[0] += 0.7 * (l + r) * wet; else { x[0] += l * wet; x[1] += r * wet; }

            limit (x, channels);
            for (int c = 0; c < channels; ++c) io[c][i] = (float) x[c];
        }
    }

    // Off switch that keeps the track lined up with the song.
    void bypass (float* const* io, int channels, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < std::min (channels, 2); ++c) std::swap (io[c][i], dly[(size_t) c][(size_t) dp]);
            dp = (dp + 1) % look;
        }
    }

private:
    struct Chan { std::array<Biquad, 2> hp, exBand; std::array<Biquad, 3> tone; Biquad exOut; std::array<Biquad, kBands> lift; double hi = 0, high = 0; };
    double sr = 44100; std::array<Chan, 2> chan; std::array<Biquad, 2> wv, wb; std::array<Biquad, kBands> bandB, bandV; Biquad roomHp, roomLp; Room room;
    std::vector<float> pre; int prePos = 0; unsigned ctl = 0; float crispNow = -1;
    double trimPow = 0, trimDb = 0, trimG = 1, gateEnv = 0, expander = 1, expG = 1, fastEnv = 0, slowPow = 0, sEnv = 0, fEnv = 0, deG = 1,
           vPow = 0, bPow = 0, rideDb = 0, outG = 1, outWant = 1, duck = 0, beatAge = 1e9;
    std::array<double, kBands> bPowB {}, vPowB {}, liftDb {}, liftG {};
    int look = 1, dp = 0, rp = 0; std::array<std::vector<float>, 2> dly; std::vector<double> reqG, boxG; double boxSum = 0, limG = 1;

    double k (double seconds) const { return 1.0 / (1.0 + seconds * sr); }

    void bandpass (Biquad& f, int b) const
    {
        static constexpr double hz[kBands] { 450, 1200, 2800, 5500 };
        const double o = Biquad::w (sr, hz[b]), al = std::sin (o) / (2 * 0.9);
        f.set (al, 0, -al, 1 + al, -2 * std::cos (o), 1 - al);
    }

    void updateTone (float c)
    {
        if (std::abs (c - crispNow) < 1e-4f) return;
        crispNow = c;
        for (auto& h : chan) { h.tone[0].peak (sr, 300, 0.9, -5.0 * c); h.tone[1].peak (sr, 4200, 0.7, 4.0 * c); h.tone[2].highshelf (sr, 10500, 6.0 * c); }
    }

    // Look-ahead limiter: the smallest gain over the window, averaged, can never pass the ceiling.
    void limit (double* x, int channels)
    {
        constexpr double ceiling = 0.8912; // -1 dB
        double pk = 0; for (int c = 0; c < channels; ++c) pk = std::max (pk, std::abs (x[c]));
        const double need = pk > ceiling ? ceiling / pk : 1.0;
        limG = std::min (need, limG + (1 - limG) * k (0.06));
        reqG[(size_t) rp] = limG; rp = (rp + 1) % (int) reqG.size();
        const double low = *std::min_element (reqG.begin(), reqG.end());
        boxSum += low - boxG[(size_t) dp]; boxG[(size_t) dp] = low;
        const double g = boxSum / look;
        for (int c = 0; c < channels; ++c) { const double d = dly[(size_t) c][(size_t) dp]; dly[(size_t) c][(size_t) dp] = (float) x[c]; x[c] = std::max (-ceiling, std::min (ceiling, d * g)); }
        dp = (dp + 1) % look;
        if (dp == 0) { boxSum = 0; for (double v : boxG) boxSum += v; }
    }
};
} // namespace pm
