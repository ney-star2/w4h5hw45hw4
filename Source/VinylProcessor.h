#pragma once

#include <atomic>
#include <array>
#include <juce_audio_processors/juce_audio_processors.h>
#include "VinylParamTable.h"

// Values the audio thread publishes for the editor (atomics, read at ~20 Hz).
struct VinylLive
{
    enum Index { RevPhase, GrooveStress, CrackleDb, LimiterGr, CutGr, Count };
    std::array<std::atomic<float>, Count> v;
    VinylLive() { for (auto& x : v) x.store (0.0f); v[CrackleDb] = -120.0f; }
    float get (Index i) const { return v[(size_t) i].load(); }
};

class BoomBapVinylProcessor : public juce::AudioProcessor
{
public:
    BoomBapVinylProcessor();
    ~BoomBapVinylProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Boom Bap Vinyl"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }     // only noise, it stops with the music

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    double currentSampleRate() const { return sampleRateNow; }

    juce::AudioProcessorValueTreeState apvts;
    VinylLive live;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    bbw::Params readParams() const;

    bbw::VinylChain chain;
    std::vector<std::atomic<float>*> raw;
    double sampleRateNow = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BoomBapVinylProcessor)
};
