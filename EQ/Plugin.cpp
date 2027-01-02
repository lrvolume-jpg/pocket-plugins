#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
#include <juce_dsp/juce_dsp.h>
using namespace juce;
using namespace ui;

struct FireballEQ : FireBase
{
    pe::Engine engine; AbstractFifo fifo { 16384 }; std::vector<float> sound = std::vector<float> (16384);
    static Layout layout()
    {
        Layout l;
        knob (l, "lowcut", "Low cut", 20, 300, 1, 80, "Hz"); knob (l, "body", "Body", -9, 9, 0.1f, 0, "dB");
        knob (l, "mud", "Mud", -9, 6, 0.1f, -2, "dB"); knob (l, "presence", "Presence", -9, 9, 0.1f, 2, "dB");
        knob (l, "smooth", "Smooth", 0, 100, 1, 30, "%"); knob (l, "air", "Air", -9, 9, 0.1f, 2, "dB");
        return l;
    }
    FireballEQ() : FireBase ("FireballEQ", nullptr, layout()) {}
    pe::Settings settings() const { return { value ("lowcut"), value ("body"), value ("mud"), value ("presence"), value ("smooth") * 0.01f, value ("air") }; }
    void prepareEngine (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void render (float* const* io, int ch, const float*, int n) override
    {
        engine.process (io, ch, n, settings());
        int j = 0; fifo.write (n).forEach ([&] (int k) { sound[(size_t) k] = ch > 1 ? 0.5f * (io[0][j] + io[1][j]) : io[0][j]; ++j; });
    }
    AudioProcessorEditor* createEditor() override;
};

namespace
{
// The sound in green, with the EQ curve drawn over it.
struct Curve : Component, Timer
{
    static constexpr int order = 12, size = 1 << order, points = 180; FireballEQ& proc; dsp::FFT fft { order }; dsp::WindowingFunction<float> window { (size_t) size, dsp::WindowingFunction<float>::hann };
    std::vector<float> hist = std::vector<float> ((size_t) size), work = std::vector<float> ((size_t) size * 2); std::array<float, points> level {}; int pos = 0;
    explicit Curve (FireballEQ& p) : proc (p) { level.fill (-90); startTimerHz (30); setOpaque (true); }
    static float freq (float x) { return 30.0f * std::pow (600.0f, x); } // 30 Hz to 18 kHz
    static float where (float f) { return std::log (f / 30) / std::log (600.0f); }
    void timerCallback() override
    {
        bool got = false; proc.fifo.read (proc.fifo.getNumReady()).forEach ([&] (int k) { hist[(size_t) pos] = proc.sound[(size_t) k]; pos = (pos + 1) % size; got = true; });
        const float sr = (float) jmax (8000.0, proc.getSampleRate());
        if (got) { for (int i = 0; i < size; ++i) work[(size_t) i] = hist[(size_t) ((pos + i) % size)]; std::fill (work.begin() + size, work.end(), 0.0f); window.multiplyWithWindowingTable (work.data(), (size_t) size); fft.performFrequencyOnlyForwardTransform (work.data(), true); }
        for (int i = 0; i < points; ++i)
        {
            float db = -90;
            if (got) { const int a = jlimit (1, size / 2 - 1, (int) (freq (((float) i - 1.5f) / (points - 1)) * size / sr)), b = jlimit (a + 1, size / 2, (int) (freq (((float) i + 1.5f) / (points - 1)) * size / sr) + 2); float e = 0; for (int k = a; k < b; ++k) e += work[(size_t) k] * work[(size_t) k]; db = 10 * std::log10 (e / (float) (b - a) + 1e-12f) - 60.2f + 4.5f * std::log2 (freq ((float) i / (points - 1)) / 1000); }
            float& l = level[(size_t) i]; l += (db - l) * (db > l ? 0.45f : 0.1f);
        }
        repaint();
    }
    void paint (Graphics& g) override
    {
        g.fillAll (screen); const float W = (float) getWidth(), base = (float) getHeight() - 20, mid = base / 2; g.setFont (face (12));
        for (auto [f, t] : std::initializer_list<std::pair<float, const char*>> { { 60.f, "60" }, { 180.f, "180" }, { 350.f, "350" }, { 1000.f, "1k" }, { 3000.f, "3k" }, { 9000.f, "9k" } })
        { const float x = W * where (f); g.setColour (line); g.fillRect (x, 0.0f, 1.0f, base); g.setColour (quiet); g.drawText (t, Rectangle<float> (x - 20, base + 2, 40, 16), Justification::centred); }
        g.setColour (line); g.fillRect (0.0f, mid, W, 1.0f);
        Path s; s.startNewSubPath (0, base); for (int i = 0; i < points; ++i) s.lineTo (W * (float) i / (points - 1), jmap (jlimit (-72.0f, -6.0f, level[(size_t) i]), -72.0f, -6.0f, base, 14.0f)); s.lineTo (W, base); s.closeSubPath(); g.setColour (beatCol.withAlpha (0.6f)); g.fillPath (s);
        std::array<dsp0::Biquad, pe::kFilters> f; const double sr = jmax (8000.0, proc.getSampleRate()); pe::design (f, sr, proc.settings()); const float perDb = (mid - 10) / 12;
        Path c; for (int i = 0; i < points; ++i) { const float fr = (float) i / (points - 1), y = jlimit (4.0f, base, mid - perDb * (float) pe::response (f, sr, freq (fr))); if (i == 0) c.startNewSubPath (0, y); else c.lineTo (W * fr, y); }
        g.setColour (tuned); g.strokePath (c, PathStrokeType (3, PathStrokeType::curved));
        const float sm = proc.engine.shownSmoothDb; g.setColour (quiet); g.drawText ("Smoothing " + dbText (sm), getWidth() - 160, 8, 148, 16, Justification::centredRight);
    }
};
struct EqEditor : AudioProcessorEditor, Ticker
{
    FireballEQ& proc; Look look; Curve view; TooltipWindow tips { this };
    Knob low { proc.params, "lowcut", "Low cut", "Hz", "Removes rumble below this point." }, body { proc.params, "body", "Body", "dB", "Warmth and weight, around 180 Hz." };
    Knob mud { proc.params, "mud", "Mud", "dB", "Turn down to clear a boxy, cloudy sound, around 350 Hz." }, pres { proc.params, "presence", "Presence", "dB", "Makes words clear, around 3 kHz." };
    Knob smooth { proc.params, "smooth", "Smooth", "%", "Turns harsh moments down, only while they happen." }, air { proc.params, "air", "Air", "dB", "Shine and breath, above 9 kHz." };
    TextButton a { "Verse" }, b { "Chorus" }, c { "Beat" };
    Genre genre { proc.params, { { { "lowcut", 100 }, { "body", 0 }, { "mud", -3 }, { "presence", 3 }, { "smooth", 40 }, { "air", 2 } }, { { "lowcut", 90 }, { "body", 0.5f }, { "mud", -2.5f }, { "presence", 2 }, { "smooth", 45 }, { "air", 4 } }, { { "lowcut", 130 }, { "body", -1 }, { "mud", -3 }, { "presence", 3.5f }, { "smooth", 50 }, { "air", 3 } } } };
    explicit EqEditor (FireballEQ& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &low, &body, &mud, &pres, &smooth, &air, &a, &b, &c }) addAndMakeVisible (k);
        a.setTooltip ("Rap verse: tight, clear and close."); b.setTooltip ("Calm chorus: warm, soft and airy."); c.setTooltip ("Put this on the beat: makes a little room for the voice.");
        a.onClick = [this] { style (100, 0, -3, 3, 40, 2); }; b.onClick = [this] { style (80, 1, -2, 0.5f, 50, 3.5f); }; c.onClick = [this] { style (25, 0, -2, -1.5f, 0, 0.5f); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~EqEditor() override { setLookAndFeel (nullptr); }
    void style (float l, float bo, float m, float p, float s, float ai) { auto& q = proc.params; setParam (q, "lowcut", l); setParam (q, "body", bo); setParam (q, "mud", m); setParam (q, "presence", p); setParam (q, "smooth", s); setParam (q, "air", ai); }
    void paint (Graphics& g) override { paintFrame (g, "FireballEQ", { "Low", "Middle", "Top" }); }
    void resized() override { place (view, { &a, &b, &c }, { &low, &body, &mud, &pres, &smooth, &air }); }
    void tick() override { view.timerCallback(); }
    void demo() override { a.onClick(); }
};
} // namespace

AudioProcessorEditor* FireballEQ::createEditor() { return new EqEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballEQ(); }
