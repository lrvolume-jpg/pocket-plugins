#pragma once
// Plumbing shared by FireballDouble, FireballAdlib and FireballMaster: channels, side chain, saving settings.
#include <juce_audio_utils/juce_audio_utils.h>

struct FireBase : juce::AudioProcessor
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    juce::AudioProcessorValueTreeState params;

    FireBase (const char* title, const char* sideName, Layout l)
        : AudioProcessor (buses (sideName)), params (*this, nullptr, title, std::move (l)), name (title) {}

    // io holds the finished channels; side is null when no side chain is picked.
    virtual void render (float* const* io, int channels, const float* side, int n) = 0;
    // Plugins that add delay must keep it when switched off.
    virtual void renderBypassed (float* const*, int, int) {}
    virtual void prepareEngine (double sr) = 0;

    float value (const char* id) const { return params.getRawParameterValue (id)->load(); }

    static void knob (Layout& l, const char* id, const char* text, float lo, float hi, float step, float d, const char* unit)
    {
        using namespace juce;
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, text, NormalisableRange<float> (lo, hi, step), d,
            AudioParameterFloatAttributes().withLabel (unit).withStringFromValueFunction ([step] (float v, int) { return step < 1 ? String (v, 1) : String (roundToInt (v)); })));
    }
    static void choice (Layout& l, const char* id, const char* text, juce::StringArray c, int d)
    { l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, text, c, d)); }

    void prepareToPlay (double sr, int block) override { prepareEngine (sr); scratch.assign ((size_t) juce::jmax (64, block), 0.0f); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
        if (! ((in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo))) return false;
        if (l.inputBuses.size() < 2) return true;
        const auto s = l.getChannelSet (true, 1);
        return s.isDisabled() || s == mono || s == stereo;
    }
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override         { run (b, true); }
    void processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { run (b, false); }

    void run (juce::AudioBuffer<float>& b, bool active)
    {
        juce::ScopedNoDenormals noDenormals;
        if (scratch.empty()) return;
        const int ins = getMainBusNumInputChannels(), outs = getMainBusNumOutputChannels(), side = getBusCount (true) > 1 ? getChannelCountOfBus (true, 1) : 0;
        for (int at = 0; at < b.getNumSamples();)
        {
            const int n = juce::jmin ((int) scratch.size(), b.getNumSamples() - at);
            // Take the side chain out first: hosts may share its channel with our output.
            std::fill (scratch.begin(), scratch.end(), 0.0f);
            for (int c = 0; c < side; ++c)
                juce::FloatVectorOperations::addWithMultiply (scratch.data(), b.getReadPointer (getChannelIndexInProcessBlockBuffer (true, 1, c), at), 1.0f / (float) side, n);
            if (ins == 1 && outs == 2) b.copyFrom (1, at, b, 0, at, n);
            float* io[2] { b.getWritePointer (0, at), outs > 1 ? b.getWritePointer (1, at) : nullptr };
            if (active) render (io, outs, side > 0 ? scratch.data() : nullptr, n);
            else        renderBypassed (io, outs, n);
            at += n;
        }
    }

    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& m) override { if (auto x = params.copyState().createXml()) copyXmlToBinary (*x, m); }
    void setStateInformation (const void* d, int n) override
    { if (auto x = getXmlFromBinary (d, n)) if (x->hasTagName (params.state.getType())) params.replaceState (juce::ValueTree::fromXml (*x)); }

private:
    static BusesProperties buses (const char* sideName)
    {
        auto p = BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo()).withOutput ("Output", juce::AudioChannelSet::stereo());
        return sideName != nullptr ? p.withInput (sideName, juce::AudioChannelSet::stereo(), false) : p;
    }
    juce::String name; std::vector<float> scratch;
};
