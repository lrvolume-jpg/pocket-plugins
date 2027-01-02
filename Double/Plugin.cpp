#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
using namespace juce;
using namespace ui;

struct FireballDouble : FireBase
{
    pd::Engine engine;
    static Layout layout()
    {
        Layout l;
        knob (l, "level", "Level", -30, 0, 0.5f, -9, "dB"); knob (l, "width", "Width", 0, 100, 1, 100, "%");
        knob (l, "detune", "Detune", 0, 30, 1, 9, "cents"); knob (l, "timing", "Looseness", 0, 100, 1, 35, "%");
        knob (l, "tone", "Brightness", 0, 100, 1, 45, "%"); knob (l, "soften", "Soften S", 0, 100, 1, 60, "%");
        choice (l, "voices", "Voices", { "2 voices", "4 voices" }, 0); choice (l, "listen", "Listen", { "Everything", "Doubles only" }, 0);
        return l;
    }
    FireballDouble() : FireBase ("FireballDouble", nullptr, layout()) {}
    void prepareEngine (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void render (float* const* io, int ch, const float*, int n) override
    { engine.process (io, ch, n, { value ("level"), value ("width") * 0.01f, value ("detune"), value ("timing") * 0.01f, value ("tone") * 0.01f, value ("soften") * 0.01f, value ("voices") > 0.5f ? 4 : 2, value ("listen") > 0.5f }); }
    AudioProcessorEditor* createEditor() override;
};

namespace
{
// The stage from above: left to right is panning, top to bottom is how late each double sings.
struct Stage : Component, Timer
{
    FireballDouble& proc; float glow = 0;
    explicit Stage (FireballDouble& p) : proc (p) { startTimerHz (30); setOpaque (true); }
    void timerCallback() override { const float l = std::sqrt (jlimit (0.0f, 1.0f, proc.engine.shownLevel.load())); glow += (l - glow) * 0.4f; repaint(); }
    void paint (Graphics& g) override
    {
        g.fillAll (screen); const auto b = getLocalBounds().toFloat(); const float cx = b.getCentreX(), top = 40, bottom = b.getHeight() - 26;
        auto yOf = [&] (float ms) { return jmap (jlimit (0.0f, 70.0f, ms), 0.0f, 70.0f, top, bottom); };
        g.setFont (face (12));
        for (int ms : { 0, 20, 40, 60 }) { g.setColour (line); g.fillRect (64.0f, yOf ((float) ms), b.getWidth() - 128, 1.0f); g.setColour (quiet); g.drawText (String (ms) + " ms", Rectangle<float> (8, yOf ((float) ms) - 8, 48, 16), Justification::centredRight); }
        g.drawText ("Left", 64, 6, 60, 16, Justification::centredLeft); g.drawText ("Right", getWidth() - 124, 6, 60, 16, Justification::centredRight);
        const bool only = proc.value ("listen") > 0.5f; const int voices = proc.value ("voices") > 0.5f ? 4 : 2; const float w = proc.value ("width") * 0.01f;
        for (int i = 0; i < voices; ++i)
        {
            const auto& s = proc.engine.singers[(size_t) i]; const float x = cx + (float) pd::Engine::pan (i, voices) * w * 250, y = yOf (s.shownMs), r = 9 + 12 * glow;
            g.setColour (tuned.withAlpha (0.25f)); g.fillEllipse (Rectangle<float> (r * 3, r * 3).withCentre ({ x, y }));
            g.setColour (tuned); g.fillEllipse (Rectangle<float> (18, 18).withCentre ({ x, y }));
            const int c = roundToInt (s.shownCents.load()); g.setColour (quiet);
            if (w > 0.35f) g.drawText ((c > 0 ? "+" : "") + String (c) + " cents", Rectangle<float> (x - 45, y + 14, 90, 16), Justification::centred);
        }
        const Rectangle<float> m = Rectangle<float> (26, 26).withCentre ({ cx, yOf (0) });
        if (only) { g.setColour (quiet); g.drawEllipse (m, 1.5f); } else { g.setColour (Colours::white); g.fillEllipse (m); }
        g.setColour (only ? quiet : Colours::white); g.setFont (face (13)); g.drawText (only ? "Main (muted here)" : "Main, untouched", Rectangle<float> (cx + 20, 4, 160, 18), Justification::centredLeft);
    }
};
struct DoubleEditor : AudioProcessorEditor, Ticker
{
    FireballDouble& proc; Look look; Stage view; TooltipWindow tips { this };
    Knob level { proc.params, "level", "Level", "dB", "How loud the doubles are. The main voice never changes." }, width { proc.params, "width", "Width", "%", "How far left and right the doubles stand." };
    Knob detune { proc.params, "detune", "Detune", "cents", "How far off pitch each double sings. Small is natural." }, timing { proc.params, "timing", "Looseness", "%", "How late and how uneven the doubles are, like real extra takes." };
    Knob tone { proc.params, "tone", "Brightness", "%", "Darker doubles hide behind the main voice." }, soften { proc.params, "soften", "Soften S", "%", "Turns down S sounds in the doubles so words don't smear." };
    Choice voices { proc.params, "voices", "Voices" }, listen { proc.params, "listen", "Listen" };
    TextButton a { "Subtle" }, b { "Wide" }, c { "Thick" };
    Genre genre { proc.params, { { { "level", -14 }, { "width", 90 }, { "detune", 7 }, { "timing", 25 }, { "tone", 40 }, { "soften", 70 }, { "voices", 0 } }, { { "level", -9 }, { "width", 100 }, { "detune", 9 }, { "timing", 35 }, { "tone", 50 }, { "soften", 60 }, { "voices", 1 } }, { { "level", -11 }, { "width", 100 }, { "detune", 12 }, { "timing", 45 }, { "tone", 50 }, { "soften", 60 }, { "voices", 1 } } } };
    explicit DoubleEditor (FireballDouble& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &level, &width, &detune, &timing, &tone, &soften, &voices, &listen, &a, &b, &c }) addAndMakeVisible (k);
        a.onClick = [this] { style (-15, 80, 6, 20, 30, 70, 0); }; b.onClick = [this] { style (-9, 100, 9, 35, 45, 60, 0); }; c.onClick = [this] { style (-6, 100, 14, 55, 55, 65, 1); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~DoubleEditor() override { setLookAndFeel (nullptr); }
    void style (float l, float w, float d, float t, float br, float s, float v)
    { auto& q = proc.params; setParam (q, "level", l); setParam (q, "width", w); setParam (q, "detune", d); setParam (q, "timing", t); setParam (q, "tone", br); setParam (q, "soften", s); setParam (q, "voices", v); }
    void paint (Graphics& g) override { paintFrame (g, "FireballDouble", { "Doubles", "Feel", "Tone" }); }
    void resized() override { place (view, { &a, &b, &c }, { &level, &width, &detune, &timing, &tone, &soften }); voices.setBounds (124, 268, 118, 28); listen.setBounds (350, 14, 126, 28); }
    void tick() override { view.timerCallback(); }
};
} // namespace

AudioProcessorEditor* FireballDouble::createEditor() { return new DoubleEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballDouble(); }
