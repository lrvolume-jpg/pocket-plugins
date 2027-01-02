#pragma once
// Look and controls shared by all the FIREBALL plugins.
#include <juce_audio_utils/juce_audio_utils.h>

namespace ui
{
using namespace juce;
const Colour paper { 0xffb5121f }, deep { 0xff7c0812 }, ink { 0xfffff4e6 }, faint { 0xff6d0710 }, soft { 0xffffcfae }, screen { 0xff1b0a0c },
             line { 0xff47191d }, beatCol { 0xff9c4634 }, quiet { 0xffe3a894 }, tuned { 0xffffc12e }, accent { 0xffff6a1f }, night { 0xff12080a };

// Lets the tests advance the display without a running message loop.
struct Ticker { virtual ~Ticker() = default; virtual void tick() = 0; virtual void demo() {} };

inline Font face (float h, bool bold = false)
{
   #if JUCE_MAC
    return Font (FontOptions ("Avenir Next", bold ? "Demi Bold" : "Medium", h));
   #else
    return Font (FontOptions (h, bold ? Font::bold : Font::plain));
   #endif
}

// A football seen from the front. It rolls as the knob turns.
inline void football (Graphics& g, Point<float> c, float r, float turn)
{
    g.saveState(); Path ball; ball.addEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
    g.setGradientFill (ColourGradient (Colours::white, c.x - r * 0.35f, c.y - r * 0.45f, Colour (0xffb9b2aa), c.x + r * 0.8f, c.y + r, true)); g.fillPath (ball); g.reduceClipRegion (ball);
    const float step = MathConstants<float>::twoPi / 5; Path patch, seams; patch.addPolygon (c, 5, r * 0.36f, turn);
    for (int i = 0; i < 5; ++i)
    {
        const float a = turn + (float) i * step; const auto tip = c.getPointOnCircumference (r * 0.36f, a), mid = c.getPointOnCircumference (r * 0.70f, a);
        seams.addLineSegment ({ tip, mid }, 1.6f);
        const auto l = c.getPointOnCircumference (r * 0.80f, a - 0.30f), q = c.getPointOnCircumference (r * 0.80f, a + 0.30f);
        patch.startNewSubPath (mid); patch.lineTo (q); patch.lineTo (c.getPointOnCircumference (r * 1.08f, a + 0.24f)); patch.lineTo (c.getPointOnCircumference (r * 1.08f, a - 0.24f)); patch.lineTo (l); patch.closeSubPath();
        seams.addLineSegment ({ q, c.getPointOnCircumference (r * 0.80f, a + step - 0.30f) }, 1.6f);
    }
    g.setColour (Colour (0xff191516)); g.fillPath (patch); g.fillPath (seams); g.restoreState();
    g.setColour (night.withAlpha (0.55f)); g.drawEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c), 1.4f);
}

// The kit's badge: a football with a tail of fire.
inline void badge (Graphics& g, Point<float> c, float r)
{
    auto flame = [&] (float len, float fat, Colour k)
    { Path p; p.startNewSubPath (c.x + r * 0.2f, c.y - r * fat); p.quadraticTo (c.x - r * 1.0f, c.y - r * fat * 1.25f, c.x - r * len, c.y - r * 0.75f); p.quadraticTo (c.x - r * len * 0.68f, c.y - r * 0.15f, c.x - r * len * 0.92f, c.y + r * 0.1f); p.quadraticTo (c.x - r * len * 0.6f, c.y + r * 0.3f, c.x - r * len * 0.74f, c.y + r * 0.8f); p.quadraticTo (c.x - r * 0.9f, c.y + r * fat * 1.15f, c.x + r * 0.2f, c.y + r * fat); p.closeSubPath(); g.setColour (k); g.fillPath (p); };
    flame (2.9f, 1.15f, accent); flame (2.2f, 0.95f, tuned); football (g, c, r, 0.3f);
}

struct Look : LookAndFeel_V4
{
    Look()
    {
        setColour (ComboBox::backgroundColourId, deep); setColour (ComboBox::textColourId, ink);
        setColour (ComboBox::outlineColourId, faint); setColour (ComboBox::arrowColourId, tuned); setColour (ComboBox::buttonColourId, deep);
        setColour (PopupMenu::backgroundColourId, night); setColour (PopupMenu::textColourId, ink);
        setColour (PopupMenu::highlightedBackgroundColourId, tuned); setColour (PopupMenu::highlightedTextColourId, night);
        setColour (Slider::textBoxTextColourId, ink); setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Label::textColourId, ink); setColour (TextButton::textColourOffId, ink);
        setColour (TextEditor::textColourId, ink); setColour (TextEditor::backgroundColourId, night); setColour (TextEditor::highlightColourId, accent); setColour (TextEditor::highlightedTextColourId, ink);
        setColour (CaretComponent::caretColourId, tuned); setColour (TooltipWindow::backgroundColourId, night); setColour (TooltipWindow::textColourId, ink); setColour (TooltipWindow::outlineColourId, line);
    }
    Font getComboBoxFont (ComboBox&) override { return face (14); }
    void drawComboBoxTextWhenNothingSelected (Graphics& g, ComboBox& b, Label& l) override { g.setColour (ink); g.setFont (getLabelFont (l)); g.drawFittedText (b.getTextWhenNothingSelected(), l.getLocalBounds().reduced (5, 1), Justification::centredLeft, 1); }
    Font getPopupMenuFont() override { return face (15); }
    Font getLabelFont (Label&) override { return face (14); }
    Font getTextButtonFont (TextButton&, int) override { return face (14, true); }
    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s) override
    {
        const auto r = Rectangle<int> (x, y, w, h).toFloat().withSizeKeepingCentre ((float) jmin (w, h) - 11, (float) jmin (w, h) - 11);
        const auto c = r.getCentre(); const float rad = r.getWidth() / 2, a = a0 + pos * (a1 - a0);
        const bool both = s.getMinimum() < 0 && s.getMaximum() > -0.3 * s.getMinimum(); // fills from the middle only where turning down and up both make sense
        const float zero = both ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
        Path track, val; track.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true); val.addCentredArc (c.x, c.y, rad, rad, 0, jmin (zero, a), jmax (zero, a), true);
        g.setColour (faint); g.strokePath (track, PathStrokeType (5, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (tuned); g.strokePath (val, PathStrokeType (5, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (night.withAlpha (0.35f)); g.fillEllipse (Rectangle<float> (rad * 1.56f, rad * 1.5f).withCentre ({ c.x, c.y + 4 }));
        football (g, c, rad - 9, a);
        g.setColour (Colours::white); g.fillEllipse (Rectangle<float> (9, 9).withCentre (c.getPointOnCircumference (rad, a)));
    }
    void drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1);
        g.setColour (down ? night : over ? accent.darker (0.25f) : deep); g.fillRoundedRectangle (r, 5);
        g.setColour (faint); g.drawRoundedRectangle (r, 5, 1);
    }
};

struct Knob : Component
{
    Slider s { Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow }; Label l; AudioProcessorValueTreeState::SliderAttachment a;
    Knob (AudioProcessorValueTreeState& v, const char* id, const char* text, const char* unit, const char* tip) : a (v, id, s)
    {
        s.setColour (Slider::textBoxTextColourId, ink); s.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack); s.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        s.setTextValueSuffix (String (" ") + unit); s.setTextBoxStyle (Slider::TextBoxBelow, false, 70, 18); s.setTooltip (tip);
        s.setDoubleClickReturnValue (true, v.getParameterRange (id).convertFrom0to1 (v.getParameter (id)->getDefaultValue()));
        s.updateText();
        l.setText (text, dontSendNotification); l.setJustificationType (Justification::centred); addAndMakeVisible (s); addAndMakeVisible (l);
    }
    void resized() override { auto r = getLocalBounds(); l.setBounds (r.removeFromTop (20)); s.setBounds (r); }
};

struct Choice : ComboBox
{
    std::unique_ptr<AudioProcessorValueTreeState::ComboBoxAttachment> a;
    Choice (AudioProcessorValueTreeState& v, const char* id, const char* title)
    { addItemList (dynamic_cast<AudioParameterChoice*> (v.getParameter (id))->choices, 1); setTitle (title); a = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (v, id, *this); }
};

inline void setParam (AudioProcessorValueTreeState& v, const char* id, float x)
{ auto* q = v.getParameter (id); q->beginChangeGesture(); q->setValueNotifyingHost (q->convertTo0to1 (x)); q->endChangeGesture(); }

inline String dbText (float v) { return (v > 0.05f ? "+" : "") + String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; }

// One click sets every knob for a kind of music. Key, timing and side chain are left alone.
struct Genre : ComboBox
{
    using Values = std::vector<std::pair<const char*, float>>; std::vector<Values> sets;
    Genre (AudioProcessorValueTreeState& v, std::vector<Values> s) : sets (std::move (s))
    {
        addItemList ({ "Rap", "Pop", "Drum & bass" }, 1); setTextWhenNothingSelected (v.state.getProperty ("genre", "Genre").toString()); setTooltip ("Sets all knobs for this kind of music.");
        onChange = [this, &v] { const int i = getSelectedItemIndex(); if (i < 0) return; for (auto& p : sets[(size_t) i]) setParam (v, p.first, p.second);
            const auto t = getItemText (i); v.state.setProperty ("genre", t, nullptr); setTextWhenNothingSelected (t); setSelectedId (0, dontSendNotification); }; // stays clickable, to start over
    }
};

// Scrolling level with what is taken away hanging from the top.
struct Scroll : Component
{
    static constexpr int N = 260; std::array<float, N> up {}, extra {}, down {}; int head = 0; float mark = 1; String big, bigName, small, smallName; float perDb = 6;
    Scroll() { setOpaque (true); }
    void push (float level, float second, float cutDb) { up[(size_t) head] = level; extra[(size_t) head] = second; down[(size_t) head] = cutDb; head = (head + 1) % N; repaint(); }
    void paint (Graphics& g) override
    {
        g.fillAll (screen); const auto b = getLocalBounds().toFloat().withTrimmedRight (130); const float w = b.getWidth() / N, H = b.getHeight();
        auto h = [&] (float v) { return (H - 14) * jlimit (0.0f, 1.0f, (20 * std::log10 (v + 1e-6f) + 54) / 54); };
        for (int i = 0; i < N; ++i)
        {
            const size_t k = (size_t) ((head + i) % N); const float x = (float) i * w, a = h (up[k]), e = h (extra[k]); g.setColour (beatCol); g.fillRect (x, H - a, w - 0.6f, a);
            if (e > 0) { g.setColour (quiet); g.fillRect (x, H - jmin (a, e), w - 0.6f, jmin (a, e)); }
            g.setColour (tuned); g.fillRect (x, 0.0f, w - 0.6f, jlimit (0.0f, H * 0.6f, -down[k] * perDb));
        }
        if (mark < 0) { const float y = H - (H - 14) * jlimit (0.0f, 1.0f, (mark + 54) / 54); g.setColour (ink); g.fillRect (0.0f, y - 0.75f, b.getWidth(), 1.5f); g.setFont (face (12)); g.drawText ("Threshold", 12, (int) y - 18, 100, 16, Justification::centredLeft); }
        auto side = getLocalBounds().toFloat().removeFromRight (130).reduced (10, 14);
        for (auto [n, v, c] : { std::tuple { bigName, big, tuned }, std::tuple { smallName, small, quiet } })
        { if (n.isEmpty()) continue; auto r = side.removeFromTop (50); g.setColour (quiet); g.setFont (face (12)); g.drawText (n, r.removeFromTop (17), Justification::centredLeft); g.setColour (c); g.setFont (face (20, true)); g.drawText (v, r.removeFromTop (24), Justification::centredLeft); }
    }
};

// Red pitch, badge, name, preset buttons, display on top and three groups of two knobs.
inline void paintFrame (Graphics& g, const char* title, std::initializer_list<const char*> groups)
{
    g.setGradientFill (ColourGradient (Colour (0xffcf1a26), 0, 0, Colour (0xff98101b), 0, 470, false)); g.fillAll();
    badge (g, { 42, 28 }, 11);
    const auto big = face (19, true).italicised(); const String kit = "FIREBALL", name = String (title).replace ("Fireball", ""); const float w = GlyphArrangement::getStringWidth (big, kit);
    g.setColour (ink); g.setFont (big); g.drawText (kit, Rectangle<float> (60, 12, w + 6, 32), Justification::centredLeft); g.setColour (tuned); g.setFont (face (19)); g.drawText (name, Rectangle<float> (60 + w + 7, 12, 90, 32), Justification::centredLeft);
    int x = 20;
    for (auto* t : groups)
    {
        g.setColour (ink); g.setFont (face (16, true)); g.drawText (t, x, 268, 200, 28, Justification::centredLeft);
        if (x > 20) { g.setColour (deep); g.fillRect (x - 14, 268, 1, 182); }
        x += 246;
    }
}
inline void placeGenre (Component& editor, Genre& m) { editor.addAndMakeVisible (m); m.setBounds (232, 14, 112, 28); }
inline void place (Component& view, std::array<Component*, 3> presets, std::array<Component*, 6> knobs)
{
    view.setBounds (0, 56, 760, 196);
    for (int i = 0; i < 3; ++i) presets[(size_t) i]->setBounds (482 + i * 88, 14, 82, 28);
    for (int i = 0; i < 6; ++i) knobs[(size_t) i]->setBounds (20 + (i / 2) * 246 + (i % 2) * 114, 312, 108, 138);
}
} // namespace ui
