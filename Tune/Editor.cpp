#include "Plugin.h"
#include "../Common/Ui.h"
using namespace juce;
using namespace ui;

namespace
{
struct PitchView : Component, Timer
{
    explicit PitchView (FireballTune& p) : proc (p) { startTimerHz (40); setOpaque (true); }
    struct Pt { float sung = 0, tuned = 0; };
    std::array<Pt, 200> hist {}; int head = 0; float centre = 60; FireballTune& proc;
    static String name (int n) { return MidiMessage::getMidiNoteName (n, true, true, 3); } // Logic numbering

    void push (float s, float t)
    {
        hist[(size_t) head] = { s, t }; head = (head + 1) % (int) hist.size();
        if (s > 0 && std::abs (t - centre) > 3.5f) centre += (t - centre) * 0.12f;
    }
    void timerCallback() override { push (proc.engine.shownSung, proc.engine.shownTarget); repaint(); }
    void paint (Graphics& g) override
    {
        g.fillAll (screen);
        const auto b = getLocalBounds().toFloat(); const float row = b.getHeight() / 11.0f, x0 = 48;
        auto y = [&] (float m) { return b.getCentreY() - (m - centre) * row; };
        const auto mask = pt::scaleMask ((int) *proc.params.getRawParameterValue ("scale")); const int key = (int) *proc.params.getRawParameterValue ("key");
        g.setFont (face (12));
        for (int n = (int) centre - 7; n <= (int) centre + 7; ++n)
        {
            if (! ((mask >> (((n - key) % 12 + 12) % 12)) & 1u)) continue;
            g.setColour (line); g.fillRect (x0, y ((float) n) - 0.5f, b.getWidth() - x0 - 90, 1.0f);
            g.setColour (quiet); g.drawText (name (n), Rectangle<float> (0, y ((float) n) - 8, x0 - 10, 16), Justification::centredRight);
        }
        const int N = (int) hist.size(); const float step = (b.getWidth() - x0 - 90) / (float) (N - 1);
        auto trace = [&] (bool out, Colour c, float w)
        {
            Path p; bool open = false; float last = 0;
            for (int i = 0; i < N; ++i)
            {
                const auto& h = hist[(size_t) ((head + i) % N)]; const float v = out ? h.tuned : h.sung;
                if (h.sung <= 0) { open = false; continue; }
                const float x = x0 + (float) i * step;
                if (open && std::abs (v - last) < 6) p.lineTo (x, y (v)); else p.startNewSubPath (x, y (v));
                open = true; last = v;
            }
            g.setColour (c); g.strokePath (p, PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded));
        };
        trace (false, quiet, 1.5f); trace (true, tuned, 3.0f);

        const auto now = hist[(size_t) ((head + N - 1) % N)];
        auto side = b.withLeft (b.getRight() - 84).reduced (0, 12);
        g.setColour (now.sung > 0 ? tuned : line.brighter (0.2f)); g.setFont (face (32, true));
        g.drawText (now.sung > 0 ? name (roundToInt (now.tuned)) : String ("--"), side.removeFromTop (38), Justification::centred);
        g.setColour (quiet); g.setFont (face (12));
        if (now.sung > 0)
        { const int c = roundToInt ((now.sung - now.tuned) * 100); g.drawText ((c > 0 ? "+" : "") + String (c) + " cents", side.removeFromTop (18), Justification::centred); }
        if (*proc.params.getRawParameterValue ("tighten") > 0.5f)
        { const int ms = roundToInt (proc.engine.shownShiftMs.load()); g.drawText ("Timing", side.removeFromBottom (34).removeFromTop (17), Justification::centred);
          g.setColour (tuned); g.drawText ((ms > 0 ? "+" : "") + String (ms) + " ms", b.withLeft (b.getRight() - 84).reduced (0, 12).removeFromBottom (17), Justification::centred); }
    }
};

} // namespace

struct FireEditor : AudioProcessorEditor, Ticker
{
    FireballTune& proc; Look look; PitchView view; TooltipWindow tips { this };
    Choice key { proc.params, "key", "Key" }, scale { proc.params, "scale", "Scale" }, grid { proc.params, "grid", "Grid" };
    Knob retune  { proc.params, "retune", "Retune time", "ms", "How fast the voice is pulled to the note. 0 is robotic, 100 or more is natural." };
    Knob amount  { proc.params, "amount", "Amount", "%", "How close to the exact note the voice ends up." };
    Knob tighten { proc.params, "tighten", "Tighten", "%", "Moves the start of each syllable towards the beat. 0 switches timing off." };
    Knob feel    { proc.params, "feel", "Feel", "ms", "Left sits ahead of the beat, right sits behind it." };
    Knob polish  { proc.params, "polish", "Polish", "%", "Cuts rumble and mud, adds clarity, evens out the level." };
    Knob echo    { proc.params, "echo", "Echo", "%", "Echo in time with the song tempo." };
    TextButton natural { "Natural" }, modern { "Modern" }, robot { "Robot" };

    Genre genre { proc.params, { { { "retune", 12 }, { "amount", 90 }, { "polish", 0 } }, { { "retune", 30 }, { "amount", 100 }, { "polish", 0 } }, { { "retune", 50 }, { "amount", 90 }, { "polish", 0 } } } };
    explicit FireEditor (FireballTune& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        setLookAndFeel (&look);
        for (Component* c : std::initializer_list<Component*> { &view, &key, &scale, &grid, &retune, &amount, &tighten, &feel, &polish, &echo, &natural, &modern, &robot }) addAndMakeVisible (c);
        natural.onClick = [this] { style (120, 80); };
        modern.onClick  = [this] { style (20, 100); };
        robot.onClick   = [this] { style (0, 100); };
        placeGenre (*this, genre);
        setSize (760, 470);
    }
    ~FireEditor() override { setLookAndFeel (nullptr); }

    void style (float r, float a) // only the pitch: everything else stays as it is
    {
        auto set = [this] (const char* id, float v) { auto* q = proc.params.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (v)); q->endChangeGesture(); };
        set ("retune", r); set ("amount", a);
    }
    void paint (Graphics& g) override { paintFrame (g, "FireballTune", { "Pitch", "Timing", "Sound" }); }
    void resized() override
    {
        place (view, { &natural, &modern, &robot }, { &retune, &amount, &tighten, &feel, &polish, &echo });
        key.setBounds (70, 268, 62, 28); scale.setBounds (138, 268, 108, 28); grid.setBounds (372, 268, 116, 28);
    }
    void tick() override { view.timerCallback(); }
};

AudioProcessorEditor* FireballTune::createEditor() { return new FireEditor (*this); }
