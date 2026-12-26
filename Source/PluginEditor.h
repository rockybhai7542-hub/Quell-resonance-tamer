#pragma once
#include "PluginProcessor.h"
#include "HardwareLook.h"

// Spectrum, reduction and the draggable sensitivity curve.
class ResponseGraph : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit ResponseGraph (DeburrProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    std::function<void (int)> onSelect;
    int selected = 3;

    static const juce::Colour bandColour[6];

private:
    void timerCallback() override { repaint(); }
    deburr::Band band (int) const;
    juce::RangedAudioParameter* param (int, const char*) const;
    void setParam (int, const char*, float);
    float xFor (double f) const { return (float) (std::log (f / 20.0) / std::log (1000.0) * getWidth()); }
    double freqFor (float x) const { return 20.0 * std::pow (1000.0, x / (double) getWidth()); }
    float yFor (double db) const { return (float) (getHeight() * 0.42 - db * getHeight() / 40.0); }
    int hit (juce::Point<float>) const;

    DeburrProcessor& proc;
    int dragging = -1;
};

// A slider that leaves right-clicks to the reset menu instead of turning.
struct MenuSlider : juce::Slider
{
    using juce::Slider::Slider;
    std::function<void()> onMenu;
    void mouseDown (const juce::MouseEvent& e) override
    {
        inMenu = e.mods.isPopupMenu();
        if (inMenu) { if (onMenu) onMenu(); } else juce::Slider::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override { if (! inMenu) juce::Slider::mouseDrag (e); }
    void mouseUp (const juce::MouseEvent& e) override   { if (! inMenu) juce::Slider::mouseUp (e); }
    bool inMenu = false;
};

struct Knob : juce::Component
{
    Knob (const juce::String& title);
    void attach (juce::AudioProcessorValueTreeState&, const juce::String& id);
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;   // right-click on the name or readout
    void showMenu();
    void resetToDefault();
    juce::Label label;
    juce::RangedAudioParameter* parameter = nullptr;
    MenuSlider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

class DeburrEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit DeburrEditor (DeburrProcessor&);
    ~DeburrEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectBand (int);
    void applyPreset (int);
    void setValue (const juce::String& id, float);
    void swapAB();
    static juce::File presetFolder();
    void refreshPresets();
    void savePreset();
    void loadPreset (const juce::File&);

    DeburrProcessor& proc;
    hw::Look look;
    ResponseGraph graph;
    float meterLevel = 0;
    juce::Rectangle<int> screenFrame, meterArea;
    std::vector<std::pair<juce::Rectangle<int>, juce::String>> sections;

    Knob depth { "Depth" }, sharpness { "Sharpness" }, selectivity { "Selectivity" }, attack { "Attack" }, release { "Release" },
         link { "Link" }, balance { "Balance" }, mix { "Mix" }, trim { "Trim" },
         sens { "Sensitivity" }, q { "Q" }, bandBalance { "Band bal." };

    juce::ComboBox mode, stereo, quality, shape, slope, preset;
    juce::ToggleButton delta { "Delta" }, bypass { "Bypass" }, autoGain { "Auto gain" }, sidechain { "Sidechain" }, bandOn { "Band on" }, renderHq { "HQ render" };
    juce::TextButton listen { "Listen" }, undoButton { "Undo" }, redoButton { "Redo" }, abButton { "A" }, copyButton { "Copy to B" }, saveButton { "Save" };
    std::array<juce::TextButton, 6> bandButtons;

    using Combo = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using Toggle = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<Combo>> combos;
    std::vector<std::unique_ptr<Toggle>> toggles;
    std::unique_ptr<Combo> shapeAttachment, slopeAttachment;
    std::unique_ptr<Toggle> bandOnAttachment;

    juce::ValueTree slots[2];
    int slot = 0;
    juce::Array<juce::File> userPresets;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::TooltipWindow tooltips { this, 700 };
};
