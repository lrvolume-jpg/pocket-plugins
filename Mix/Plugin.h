#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

class FireballMix : public juce::AudioProcessor
{
public:
    FireballMix();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "FireballMix"; }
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
    pm::Engine engine;

    // Sound handed to the display: finished vocal and beat, side by side.
    juce::AbstractFifo fifo { 16384 };
    std::vector<float> fifoVocal = std::vector<float> (16384), fifoBeat = std::vector<float> (16384);

private:
    void run (juce::AudioBuffer<float>&, bool bypassed);
    pm::Settings settings() const;
    std::vector<float> beat;
    std::atomic<float> *pCrisp, *pSoften, *pSteady, *pSpace, *pBlend, *pPlace;
};
