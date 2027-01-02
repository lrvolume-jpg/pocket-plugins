#include "Plugin.h"
#include <juce_dsp/juce_dsp.h>
#include "../Common/Ui.h"
using namespace juce;
using namespace ui;

namespace
{
struct Spectrum : Component, Timer
{
    static constexpr int order = 12, size = 1 << order, points = 160;
    FireballMix& proc; dsp::FFT fft { order }; dsp::WindowingFunction<float> window { (size_t) size, dsp::WindowingFunction<float>::hann };
    std::array<std::vector<float>, 2> hist { std::vector<float> ((size_t) size), std::vector<float> ((size_t) size) }; std::vector<float> work = std::vector<float> ((size_t) size * 2);
    std::array<std::array<float, points>, 2> level {}; int pos = 0;

    explicit Spectrum (FireballMix& p) : proc (p) { for (auto& l : level) l.fill (-90); startTimerHz (30); setOpaque (true); }
    static float freq (float x) { return 80.0f * std::pow (200.0f, x); } // 80 Hz to 16 kHz

    void timerCallback() override
    {
        bool got = false;
        { const auto r = proc.fifo.read (proc.fifo.getNumReady());
          r.forEach ([&] (int k) { hist[0][(size_t) pos] = proc.fifoVocal[(size_t) k]; hist[1][(size_t) pos] = proc.fifoBeat[(size_t) k]; pos = (pos + 1) % size; got = true; }); }
        const float sr = (float) jmax (8000.0, proc.getSampleRate());
        for (size_t w = 0; w < 2; ++w)
        {
            if (got)
            {
                for (int i = 0; i < size; ++i) work[(size_t) i] = hist[w][(size_t) ((pos + i) % size)];
                std::fill (work.begin() + size, work.end(), 0.0f);
                window.multiplyWithWindowingTable (work.data(), (size_t) size); fft.performFrequencyOnlyForwardTransform (work.data(), true);
            }
            for (int i = 0; i < points; ++i)
            {
                float db = -90;
                if (got)
                {
                    const float f0 = freq (((float) i - 1.5f) / (points - 1)), f1 = freq (((float) i + 1.5f) / (points - 1));
                    const int a = jlimit (1, size / 2 - 1, (int) (f0 * size / sr)), b = jlimit (a + 1, size / 2, (int) std::ceil (f1 * size / sr) + 1);
                    float e = 0; for (int k = a; k < b; ++k) e += work[(size_t) k] * work[(size_t) k];
                    db = 10 * std::log10 (e / (float) (b - a) + 1e-12f) - 60.2f + 4.5f * std::log2 (freq ((float) i / (points - 1)) / 1000.0f); // tilt so music reads flat
                }
                float& l = level[w][(size_t) i]; l += (db - l) * (db > l ? 0.45f : 0.10f);
            }
        }
        repaint();
    }
    void paint (Graphics& g) override
    {
        g.fillAll (screen);
        const auto area = getLocalBounds().toFloat().withTrimmedRight (130); const float base = area.getBottom() - 20;
        g.setFont (face (12));
        for (auto [f, t] : std::initializer_list<std::pair<float, const char*>> { { 100.f, "100" }, { 300.f, "300" }, { 1000.f, "1k" }, { 3000.f, "3k" }, { 10000.f, "10k" } })
        { const float x = area.getWidth() * std::log (f / 80) / std::log (200.0f); g.setColour (line); g.fillRect (x, 0.0f, 1.0f, base); g.setColour (quiet); g.drawText (t, Rectangle<float> (x - 20, base + 2, 40, 16), Justification::centred); }
        auto shape = [&] (size_t w, bool close)
        {
            Path p;
            for (int i = 0; i < points; ++i)
            { const float x = area.getWidth() * (float) i / (points - 1), y = jmap (jlimit (-72.0f, -6.0f, level[w][(size_t) i]), -72.0f, -6.0f, base, 14.0f); if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y); }
            if (close) { p.lineTo (area.getRight(), base); p.lineTo (0, base); p.closeSubPath(); }
            return p;
        };
        g.saveState(); g.reduceClipRegion (Rectangle<float> (0, 0, area.getWidth(), base).toNearestInt());
        g.setColour (beatCol.withAlpha (0.55f)); g.fillPath (shape (1, true));
        g.setColour (tuned); g.strokePath (shape (0, false), PathStrokeType (2.5f, PathStrokeType::curved));
        g.restoreState();

        const bool on = proc.engine.beatHeard; auto side = getLocalBounds().toFloat().removeFromRight (130).reduced (10, 14);
        auto row = [&] (const char* name, String v, Colour c)
        { auto r = side.removeFromTop (46); g.setColour (quiet); g.setFont (face (12)); g.drawText (name, r.removeFromTop (17), Justification::centredLeft); g.setColour (c); g.setFont (face (20, true)); g.drawText (v, r.removeFromTop (24), Justification::centredLeft); };
        auto db = [] (float v) { return (v > 0.05f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; };
        if (on) row ("Level ride", db (proc.engine.shownRideDb), tuned);
        else
        {
            g.setColour (quiet); g.setFont (face (12)); g.drawText ("No beat heard", side.removeFromTop (17), Justification::centredLeft);
            g.setColour (Colours::white); g.setFont (face (13)); g.drawFittedText ("Pick the beat in Side Chain, top right", side.removeFromTop (52).toNearestInt(), Justification::topLeft, 3);
        }
        row ("Evening out", db (-proc.engine.shownSqueezeDb), quiet); row ("S sounds", db (proc.engine.shownSoftenDb), quiet);
    }
};

} // namespace

struct FireEditor : AudioProcessorEditor, Ticker
{
    FireballMix& proc; Look look; Spectrum view; TooltipWindow tips { this };
    Knob crisp  { proc.params, "crisp", "Crisp", "%", "Clears mud, adds presence and air." };
    Knob soften { proc.params, "soften", "Soften S", "%", "Tames sharp S and T sounds that Crisp brings out." };
    Knob steady { proc.params, "steady", "Steady", "%", "Evens out loud and quiet words, for a radio level." };
    Knob space  { proc.params, "space", "Space", "%", "A short room that puts the voice in the same place as the beat." };
    Knob blend  { proc.params, "blend", "Blend", "%", "Follows the beat: rides the vocal level and lifts only what the beat covers. Needs Side Chain." };
    Knob place  { proc.params, "place", "Placement", "dB", "Left sits back in the beat, right stands in front." };
    TextButton soft { "Natural" }, radio { "Radio" }, front { "Up front" };

    Genre genre { proc.params, { { { "crisp", 60 }, { "soften", 60 }, { "steady", 80 }, { "space", 8 }, { "blend", 75 }, { "place", 1.5f } }, { { "crisp", 55 }, { "soften", 50 }, { "steady", 65 }, { "space", 22 }, { "blend", 65 }, { "place", 0.5f } }, { { "crisp", 65 }, { "soften", 60 }, { "steady", 75 }, { "space", 28 }, { "blend", 80 }, { "place", 1 } } } };
    explicit FireEditor (FireballMix& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* c : std::initializer_list<Component*> { &view, &crisp, &soften, &steady, &space, &blend, &place, &soft, &radio, &front }) addAndMakeVisible (c);
        soft.onClick  = [this] { style (30, 35, 35, 12, 50, 0); };
        radio.onClick = [this] { style (60, 55, 70, 15, 70, 0.5f); };
        front.onClick = [this] { style (80, 70, 85, 8, 80, 2); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~FireEditor() override { setLookAndFeel (nullptr); }

    void style (float c, float s, float st, float sp, float b, float pl)
    {
        auto set = [this] (const char* id, float v) { auto* q = proc.params.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
        set ("crisp", c); set ("soften", s); set ("steady", st); set ("space", sp); set ("blend", b); set ("place", pl);
    }
    void paint (Graphics& g) override { paintFrame (g, "FireballMix", { "Tone", "Body", "Fit with the beat" }); }
    void resized() override { ui::place (view, { &soft, &radio, &front }, { &crisp, &soften, &steady, &space, &blend, &place }); }
    void tick() override { view.timerCallback(); }
};

AudioProcessorEditor* FireballMix::createEditor() { return new FireEditor (*this); }
