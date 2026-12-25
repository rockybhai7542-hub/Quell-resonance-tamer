// Creates the real processor and editor: checks saved state, processing, and writes a picture of the window.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    int fails = 0;
    auto expect = [&] (bool ok, const char* what) { std::printf ("%s: %s\n", ok ? "ok" : "FAIL", what); fails += ! ok; };

    DeburrProcessor a, b;
    auto set = [] (DeburrProcessor& p, const char* id, float v)
    { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
    auto get = [] (DeburrProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); };

    set (a, "depth", 7.5f); set (a, "b0slope", 3); set (a, "b2shape", 5); set (a, "mode", 1);
    juce::MemoryBlock state;
    a.getStateInformation (state);
    b.setStateInformation (state.getData(), (int) state.getSize());
    expect (std::abs (get (b, "depth") - 7.5f) < 0.01f && get (b, "b0slope") == 3 && get (b, "b2shape") == 5 && get (b, "mode") == 1,
            "settings survive save and reload");

    for (double sr : { 44100.0, 96000.0 })
        for (int block : { 1, 64, 1024 })
        {
            a.setRateAndBufferSizeDetails (sr, block);
            a.prepareToPlay (sr, block);
            juce::AudioBuffer<float> buffer (a.getTotalNumInputChannels(), block);
            juce::MidiBuffer midi;
            juce::Random random (1);
            bool finite = true;
            for (int done = 0; done < 16384; done += block)
            {
                for (int c = 0; c < buffer.getNumChannels(); ++c)
                    for (int i = 0; i < block; ++i) buffer.setSample (c, i, random.nextFloat() - 0.5f);
                a.processBlock (buffer, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < block; ++i) finite = finite && std::isfinite (buffer.getSample (c, i)) && std::abs (buffer.getSample (c, i)) < 4.0f;
            }
            expect (finite, "audio stays finite and bounded");
        }

    std::unique_ptr<juce::AudioProcessorEditor> editor (b.createEditor());
    expect (editor != nullptr, "window opens");
    if (argc > 1 && editor != nullptr)
    {
        const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
        out.deleteFile();
        juce::FileOutputStream stream (out);
        expect (juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), stream), "picture written");
    }
    return fails;
}
