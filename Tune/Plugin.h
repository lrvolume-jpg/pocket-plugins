#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

class FireballTune : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    FireballTune();
    ~FireballTune() override { cancelPendingUpdate(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "FireballTune"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 3.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState params;
    pt::Engine engine;

private:
    void run (juce::AudioBuffer<float>&, bool bypassed);
    void handleAsyncUpdate() override { setLatencySamples (wantedLatency.load()); }
    pt::Settings settings() const;
    std::atomic<int> wantedLatency { 0 };
    std::atomic<float> *pKey, *pScale, *pRetune, *pAmount, *pTighten, *pGrid, *pFeel, *pPolish, *pEcho;
};
