#include "../Common/Base.h"
#include "../Common/Ui.h"
#include "Engine.h"
using namespace juce;
using namespace ui;

struct FireballAdlib : FireBase
{
    pa::Engine engine; double bpm = 120;
    static Layout layout()
    {
        Layout l;
        knob (l, "under", "Level vs lead", -18, 3, 0.5f, -6, "dB"); knob (l, "room", "Make room", 0, 100, 1, 60, "%");
        knob (l, "effect", "Effect", 0, 100, 1, 70, "%"); knob (l, "width", "Width", 0, 100, 1, 60, "%");
        knob (l, "echo", "Echo", 0, 100, 1, 30, "%"); knob (l, "space", "Space", 0, 100, 1, 30, "%");
        choice (l, "style", "Style", { "Clean", "Phone", "Dark", "Thin" }, 1);
        return l;
    }
    FireballAdlib() : FireBase ("FireballAdlib", "Lead vocal", layout()) {}
    void prepareEngine (double sr) override { engine.prepare (sr); }
    void reset() override { engine.reset(); }
    void render (float* const* io, int ch, const float* side, int n) override
    {
        if (auto* h = getPlayHead()) if (auto p = h->getPosition()) if (auto t = p->getBpm()) bpm = *t;
        const float* lead[1] { side };
        engine.process (io, ch, lead, side != nullptr ? 1 : 0, n, { value ("under"), value ("room") * 0.01f, value ("width") * 0.01f, value ("effect") * 0.01f, value ("echo") * 0.01f, value ("space") * 0.01f, (int) value ("style"), bpm });
    }
    AudioProcessorEditor* createEditor() override;
};

namespace
{
// Lead above the line, ad-libs below it, so the gaps they fill are easy to see.
struct Lanes : Component, Timer
{
    FireballAdlib& proc; static constexpr int N = 240; std::array<float, N> lead {}, ad {}; int head = 0;
    explicit Lanes (FireballAdlib& p) : proc (p) { startTimerHz (40); setOpaque (true); }
    void timerCallback() override { lead[(size_t) head] = proc.engine.shownLead; ad[(size_t) head] = proc.engine.shownOut; head = (head + 1) % N; repaint(); }
    void paint (Graphics& g) override
    {
        g.fillAll (screen); const auto b = getLocalBounds().toFloat().withTrimmedRight (130); const float mid = b.getCentreY(), h = mid - 12;
        auto size = [&] (float v) { return h * jlimit (0.0f, 1.0f, (float) (dsp0::toDb (v) + 42) / 42); };
        const float w = b.getWidth() / (float) N;
        for (int i = 0; i < N; ++i)
        {
            const size_t k = (size_t) ((head + i) % N); const float x = (float) i * w;
            g.setColour (beatCol); g.fillRect (x, mid - 1 - size (lead[k]), w - 0.8f, size (lead[k])); g.setColour (tuned); g.fillRect (x, mid + 1, w - 0.8f, size (ad[k]));
        }
        g.setColour (line); g.fillRect (0.0f, mid - 0.5f, b.getWidth(), 1.0f); g.setFont (face (12)); g.setColour (quiet);
        g.drawText ("Lead", 12, 8, 80, 16, Justification::centredLeft); g.drawText ("Ad-libs", 12, getHeight() - 24, 80, 16, Justification::centredLeft);
        auto side = getLocalBounds().toFloat().removeFromRight (130).reduced (10, 14);
        auto row = [&] (const char* n, float v, Colour c) { auto r = side.removeFromTop (50); g.setColour (quiet); g.setFont (face (12)); g.drawText (n, r.removeFromTop (17), Justification::centredLeft); g.setColour (c); g.setFont (face (20, true)); g.drawText (dbText (v), r.removeFromTop (24), Justification::centredLeft); };
        if (proc.engine.leadHeard) row ("Making room", proc.engine.shownDuckDb, tuned);
        else
        {
            g.setColour (quiet); g.drawText ("No lead heard", side.removeFromTop (17), Justification::centredLeft); g.setColour (Colours::white); g.setFont (face (13));
            g.drawFittedText ("Pick the lead vocal in Side Chain, top right", side.removeFromTop (56).toNearestInt(), Justification::topLeft, 3);
        }
        row ("Level match", proc.engine.shownFitDb, quiet);
    }
};
struct AdlibEditor : AudioProcessorEditor, Ticker
{
    FireballAdlib& proc; Look look; Lanes view; TooltipWindow tips { this };
    Knob under { proc.params, "under", "Level vs lead", "dB", "How loud the ad-libs are compared with the lead vocal." }, room { proc.params, "room", "Make room", "%", "Turns the ad-libs down and out of the way while the lead is singing." };
    Knob effect { proc.params, "effect", "Effect", "%", "How strong the chosen style is." }, width { proc.params, "width", "Width", "%", "Moves the ad-libs out to the sides, leaving the middle to the lead." };
    Knob echo { proc.params, "echo", "Echo", "%", "Side-to-side echo in time with the song." }, space { proc.params, "space", "Space", "%", "Room sound that pushes the ad-libs behind the lead." };
    Choice kind { proc.params, "style", "Style" }; TextButton a { "Behind" }, b { "Phone" }, c { "Hype" };
    Genre genre { proc.params, { { { "under", -5 }, { "room", 55 }, { "effect", 75 }, { "width", 70 }, { "echo", 20 }, { "space", 15 }, { "style", 1 } }, { { "under", -8 }, { "room", 70 }, { "effect", 40 }, { "width", 85 }, { "echo", 25 }, { "space", 40 }, { "style", 2 } }, { { "under", -7 }, { "room", 60 }, { "effect", 55 }, { "width", 90 }, { "echo", 45 }, { "space", 45 }, { "style", 3 } } } };
    explicit AdlibEditor (FireballAdlib& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* k : std::initializer_list<Component*> { &view, &under, &room, &effect, &width, &echo, &space, &kind, &a, &b, &c }) addAndMakeVisible (k);
        a.onClick = [this] { style (-9, 70, 60, 75, 25, 45, 2); }; b.onClick = [this] { style (-6, 60, 85, 50, 30, 20, 1); }; c.onClick = [this] { style (-3, 40, 50, 90, 45, 25, 3); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~AdlibEditor() override { setLookAndFeel (nullptr); }
    void style (float u, float r, float e, float w, float ec, float s, float k)
    { auto& q = proc.params; setParam (q, "under", u); setParam (q, "room", r); setParam (q, "effect", e); setParam (q, "width", w); setParam (q, "echo", ec); setParam (q, "space", s); setParam (q, "style", k); }
    void paint (Graphics& g) override { paintFrame (g, "FireballAdlib", { "Fit the lead", "Style", "Depth" }); }
    void resized() override { place (view, { &a, &b, &c }, { &under, &room, &effect, &width, &echo, &space }); kind.setBounds (388, 268, 100, 28); }
    void tick() override { view.timerCallback(); }
};
} // namespace

AudioProcessorEditor* FireballAdlib::createEditor() { return new AdlibEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FireballAdlib(); }
