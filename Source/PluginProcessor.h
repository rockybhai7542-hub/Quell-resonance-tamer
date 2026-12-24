#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "Engine.h"

class DeburrProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    static constexpr int meterPoints = 256;

    DeburrProcessor();
    ~DeburrProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("bypass"); }

    const juce::String getName() const override { return "Deburr"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::String bandId (int band, const char* what) { return "b" + juce::String (band) + what; }

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    std::atomic<int> listenBand { -1 };
    std::array<std::atomic<float>, meterPoints> meterInput {}, meterRed {};   // log spaced, 20 Hz - 20 kHz

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    deburr::Params readParams() const;
    void run (juce::AudioBuffer<float>&, bool forceBypass);
    void handleAsyncUpdate() override { setLatencySamples (pendingLatency.load()); }

    deburr::Engine engine;
    std::atomic<int> pendingLatency { 2048 };
    double rate = 48000;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeburrProcessor)
};
