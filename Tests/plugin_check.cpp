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

    // right-click every knob, then use the reset behind the menu item
    int knobs = 0; bool menus = true, resets = true;
    for (auto* child : editor->getChildren())
        if (auto* knob = dynamic_cast<Knob*> (child))
        {
            auto* param = knob->parameter;
            if (param == nullptr) { resets = false; continue; }
            param->setValueNotifyingHost (param->getDefaultValue() > 0.5f ? 0.2f : 0.8f);
            const float moved = param->getValue();
            const auto now = juce::Time::getCurrentTime();
            const juce::MouseEvent click (juce::Desktop::getInstance().getMainMouseSource(), { 20.0f, 20.0f },
                                          juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier), 0.5f, 0, 0, 0, 0,
                                          &knob->slider, &knob->slider, now, { 20.0f, 20.0f }, now, 1, false);
            knob->slider.mouseDown (click);
            knob->slider.mouseUp (click);
            menus = juce::PopupMenu::dismissAllActiveMenus() && menus && std::abs (param->getValue() - moved) < 1.0e-6f;
            knob->resetToDefault();
            resets = resets && std::abs (param->getValue() - param->getDefaultValue()) < 1.0e-4f;
            ++knobs;
        }
    expect (knobs == 12 && menus, "right-click opens a menu on every knob without turning it");
    expect (knobs == 12 && resets, "every knob resets to default");
    if (argc > 1 && editor != nullptr)
    {
        const juce::File out = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
        out.deleteFile();
        juce::FileOutputStream stream (out);
        expect (juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), stream), "picture written");
    }
    return fails;
}
