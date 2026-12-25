#include "PluginEditor.h"

namespace colours
{
    const juce::Colour bg (0xff0f1c1f), panel (0xff17292d), line (0xff2b444a), ink (0xffe6f0ee),
                       mute (0xff8aa6a7), cut (0xffff8a5b), curve (0xffd8f36a);
}

const juce::Colour ResponseGraph::bandColour[6] = { juce::Colour (0xff9bb0c8), juce::Colour (0xffffd166), juce::Colour (0xffff9f68),
                                                    juce::Colour (0xffff6b81), juce::Colour (0xffb794f6), juce::Colour (0xffe6f0ee) };

//==============================================================================
ResponseGraph::ResponseGraph (DeburrProcessor& p) : proc (p) { startTimerHz (30); }

juce::RangedAudioParameter* ResponseGraph::param (int i, const char* what) const
{
    return proc.apvts.getParameter (DeburrProcessor::bandId (i, what));
}

void ResponseGraph::setParam (int i, const char* what, float value)
{
    if (auto* p = param (i, what))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

deburr::Band ResponseGraph::band (int i) const
{
    auto get = [this, i] (const char* what) { return (double) proc.apvts.getRawParameterValue (DeburrProcessor::bandId (i, what))->load(); };
    deburr::Band b;
    b.on = get ("on") > 0.5;
    b.freq = get ("freq");
    if (i == 0 || i == 5)
    {
        b.shape = i == 0 ? deburr::Shape::LowCut : deburr::Shape::HighCut;
        b.slope = 6 << (int) get ("slope");
    }
    else
    {
        b.sens = get ("sens");
        b.q = get ("q");
        b.shape = deburr::shapeFromChoice ((int) get ("shape"));
    }
    return b;
}

void ResponseGraph::paint (juce::Graphics& g)
{
    const auto w = (float) getWidth(), h = (float) getHeight();
    g.setColour (colours::panel);
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

    g.setFont (juce::FontOptions (11.0f));
    for (int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        g.setColour (colours::line);
        g.drawVerticalLine ((int) xFor (f), 0.0f, h);
        g.setColour (colours::mute);
        g.drawText (f >= 1000 ? juce::String (f / 1000) + "k" : juce::String (f), (int) xFor (f) + 3, (int) h - 16, 40, 14, juce::Justification::left);
    }

    const int n = DeburrProcessor::meterPoints;
    juce::Path input, red;
    input.startNewSubPath (0, h);
    red.startNewSubPath (0, 0);
    for (int i = 0; i < n; ++i)
    {
        const float x = w * (float) i / (float) (n - 1);
        input.lineTo (x, h - juce::jlimit (0.0f, 1.0f, (proc.meterInput[(size_t) i].load() + 90.0f) / 90.0f) * h * 0.8f);
        red.lineTo (x, juce::jmin (30.0f, proc.meterRed[(size_t) i].load()) / 30.0f * h * 0.7f);
    }
    input.lineTo (w, h); input.closeSubPath();
    red.lineTo (w, 0);   red.closeSubPath();
    g.setColour (colours::mute.withAlpha (0.22f)); g.fillPath (input);
    g.setColour (colours::cut.withAlpha (0.55f));  g.fillPath (red);
    g.setColour (colours::cut);
    for (int d : { 6, 12, 24 })
        g.drawText ("-" + juce::String (d) + " dB", (int) w - 46, (int) ((float) d / 30.0f * h * 0.7f) - 7, 42, 14, juce::Justification::right);

    std::array<deburr::Band, 6> bands;
    for (int i = 0; i < 6; ++i) bands[(size_t) i] = band (i);

    juce::Path curve;
    for (int x = 0; x <= getWidth(); x += 2)
    {
        double s = 0;
        for (const auto& b : bands) s += deburr::bandDb (b, freqFor ((float) x));
        const float y = yFor (s);
        if (x == 0) curve.startNewSubPath (0, y); else curve.lineTo ((float) x, y);
    }
    g.setColour (colours::curve);
    g.strokePath (curve, juce::PathStrokeType (2.0f));

    for (int i = 0; i < 6; ++i)
    {
        const auto& b = bands[(size_t) i];
        const float r = i == selected ? 9.0f : 7.0f;
        const juce::Rectangle<float> dot (xFor (b.freq) - r, yFor (b.sens) - r, r * 2, r * 2);
        g.setColour (bandColour[i]);
        if (b.on) g.fillEllipse (dot); else g.drawEllipse (dot, 2.0f);
    }
}

int ResponseGraph::hit (juce::Point<float> at) const
{
    for (int i = 0; i < 6; ++i)
    {
        const auto b = band (i);
        if (at.getDistanceFrom ({ xFor (b.freq), yFor (b.sens) }) < 14.0f) return i;
    }
    return -1;
}

void ResponseGraph::mouseDown (const juce::MouseEvent& e)
{
    dragging = hit (e.position);
    if (dragging < 0) return;
    selected = dragging;
    if (onSelect) onSelect (selected);
    proc.undo.beginNewTransaction();
    param (dragging, "freq")->beginChangeGesture();
    if (auto* s = param (dragging, "sens")) s->beginChangeGesture();
}

void ResponseGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    setParam (dragging, "freq", (float) juce::jlimit (20.0, 20000.0, freqFor (e.position.x)));
    setParam (dragging, "sens", (float) juce::jlimit (-12.0, 12.0, (getHeight() * 0.42 - e.position.y) * 40.0 / getHeight()));
}

void ResponseGraph::mouseUp (const juce::MouseEvent&)
{
    if (dragging < 0) return;
    param (dragging, "freq")->endChangeGesture();
    if (auto* s = param (dragging, "sens")) s->endChangeGesture();
    dragging = -1;
}

void ResponseGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = hit (e.position);
    if (i >= 0) setParam (i, "on", band (i).on ? 0.0f : 1.0f);
}

void ResponseGraph::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (selected > 0 && selected < 5)
        setParam (selected, "q", (float) juce::jlimit (0.3, 8.0, band (selected).q * (wheel.deltaY > 0 ? 1.1 : 0.9)));
}

//==============================================================================
Knob::Knob (const juce::String& title)
{
    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    addAndMakeVisible (label);
    addAndMakeVisible (slider);
}

void Knob::attach (juce::AudioProcessorValueTreeState& state, const juce::String& id)
{
    attachment.reset();
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
    slider.setNumDecimalPlacesToDisplay (1);
}

void Knob::resized()
{
    auto area = getLocalBounds();
    label.setBounds (area.removeFromTop (18));
    slider.setBounds (area);
}

//==============================================================================
DeburrEditor::DeburrEditor (DeburrProcessor& p) : AudioProcessorEditor (p), proc (p), graph (p)
{
    look.setColour (juce::Slider::rotarySliderFillColourId, colours::curve);
    look.setColour (juce::Slider::rotarySliderOutlineColourId, colours::line);
    look.setColour (juce::Slider::thumbColourId, colours::ink);
    look.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    look.setColour (juce::TextButton::buttonColourId, colours::panel);
    look.setColour (juce::TextButton::buttonOnColourId, colours::curve);
    look.setColour (juce::TextButton::textColourOnId, colours::bg);
    look.setColour (juce::ComboBox::backgroundColourId, colours::panel);
    look.setColour (juce::ComboBox::outlineColourId, colours::line);
    setLookAndFeel (&look);

    addAndMakeVisible (graph);
    graph.onSelect = [this] (int i) { selectBand (i); };

    auto& state = proc.apvts;
    const std::pair<Knob*, const char*> knobs[] = { { &depth, "depth" }, { &sharpness, "sharpness" }, { &selectivity, "selectivity" },
        { &attack, "attack" }, { &release, "release" }, { &link, "link" }, { &balance, "balance" }, { &mix, "mix" }, { &trim, "trim" } };
    for (auto& [knob, id] : knobs) { knob->attach (state, id); addAndMakeVisible (knob); }
    for (auto* k : { &sens, &q, &bandBalance }) addAndMakeVisible (k);

    auto combo = [&] (juce::ComboBox& box, const juce::StringArray& items, const char* id)
    {
        box.addItemList (items, 1);
        combos.push_back (std::make_unique<Combo> (state, id, box));
        addAndMakeVisible (box);
    };
    combo (mode, { "Soft", "Hard" }, "mode");
    combo (stereo, { "Mid/side", "Left/right" }, "stereo");
    combo (quality, { "Eco", "Normal", "High" }, "quality");

    auto toggle = [&] (juce::ToggleButton& button, const char* id)
    {
        toggles.push_back (std::make_unique<Toggle> (state, id, button));
        addAndMakeVisible (button);
    };
    toggle (delta, "delta");
    toggle (bypass, "bypass");
    toggle (autoGain, "autogain");
    toggle (sidechain, "sidechain");

    shape.addItemList ({ "Bell", "Low shelf", "High shelf", "Tilt", "Band shelf", "Band reject" }, 1);
    addAndMakeVisible (shape);
    slope.addItemList ({ "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1);
    addChildComponent (slope);
    toggle (renderHq, "renderhq");

    saveButton.onClick = [this] { savePreset(); };
    addAndMakeVisible (saveButton);
    addAndMakeVisible (bandOn);

    refreshPresets();
    preset.onChange = [this]
    {
        const int id = preset.getSelectedId();
        if (id >= 100)     loadPreset (userPresets[id - 100]);
        else if (id > 0)   applyPreset (id - 1);
    };
    addAndMakeVisible (preset);

    listen.onClick = [this] { proc.listenBand = proc.listenBand.load() == graph.selected ? -1 : graph.selected; };
    undoButton.onClick = [this] { proc.undo.undo(); };
    redoButton.onClick = [this] { proc.undo.redo(); };
    abButton.onClick = [this] { swapAB(); };
    copyButton.onClick = [this] { slots[slot ^ 1] = proc.apvts.copyState(); };
    for (auto* b : { &listen, &undoButton, &redoButton, &abButton, &copyButton }) addAndMakeVisible (b);

    const char* names[] = { "Low cut", "Band 1", "Band 2", "Band 3", "Band 4", "High cut" };
    for (int i = 0; i < 6; ++i)
    {
        auto& b = bandButtons[(size_t) i];
        b.setButtonText (names[i]);
        b.setColour (juce::TextButton::buttonOnColourId, ResponseGraph::bandColour[i]);
        b.onClick = [this, i] { selectBand (i); };
        addAndMakeVisible (b);
    }

    const std::pair<juce::SettableTooltipClient*, const char*> tips[] = {
        { &mode, "Soft is gentle and forgiving. Hard cuts deeper and follows level." },
        { &depth.slider, "How much reduction" }, { &sharpness.slider, "Higher makes narrower cuts" },
        { &selectivity.slider, "Higher cuts only the strongest resonances" },
        { &attack.slider, "How fast cuts appear" }, { &release.slider, "How fast cuts let go" },
        { &delta, "Hear only what is being removed" }, { &listen, "Hear what this band removes" },
        { &sidechain, "Detect resonances from the sidechain input" }, { &renderHq, "Denser processing when exporting" },
        { &graph, "Drag a dot to focus. Scroll to change width. Double-click to switch off." } };
    for (auto& [client, text] : tips) client->setTooltip (text);

    selectBand (3);
    setSize (900, 640);
    startTimerHz (10);
}

DeburrEditor::~DeburrEditor()
{
    proc.listenBand = -1;   // never leave a band soloed with no window to switch it off
    setLookAndFeel (nullptr);
}

void DeburrEditor::selectBand (int i)
{
    graph.selected = i;
    if (proc.listenBand.load() >= 0) proc.listenBand = i;
    for (int k = 0; k < 6; ++k) bandButtons[(size_t) k].setToggleState (k == i, juce::dontSendNotification);

    auto& state = proc.apvts;
    bandOnAttachment.reset();
    slopeAttachment.reset();
    bandOnAttachment = std::make_unique<Toggle> (state, DeburrProcessor::bandId (i, "on"), bandOn);

    const bool general = i > 0 && i < 5;
    shapeAttachment.reset();
    sens.attachment.reset(); q.attachment.reset(); bandBalance.attachment.reset();
    for (auto* c : std::initializer_list<juce::Component*> { &sens, &q, &bandBalance }) c->setEnabled (general);
    if (general)
    {
        sens.attach (state, DeburrProcessor::bandId (i, "sens"));
        q.attach (state, DeburrProcessor::bandId (i, "q"));
        bandBalance.attach (state, DeburrProcessor::bandId (i, "bal"));
        shapeAttachment = std::make_unique<Combo> (state, DeburrProcessor::bandId (i, "shape"), shape);
    }
    else
        slopeAttachment = std::make_unique<Combo> (state, DeburrProcessor::bandId (i, "slope"), slope);
    shape.setVisible (general);
    slope.setVisible (! general);
}

void DeburrEditor::setValue (const juce::String& id, float value)
{
    if (auto* p = proc.apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void DeburrEditor::applyPreset (int index)
{
    proc.undo.beginNewTransaction();

    // start from defaults; quality and monitoring switches stay as they are
    for (auto* base : proc.getParameters())
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (base))
            if (! juce::StringArray { "quality", "delta", "bypass", "sidechain", "renderhq" }.contains (p->getParameterID()))
                setValue (p->getParameterID(), p->convertFrom0to1 (p->getDefaultValue()));

    using Values = std::vector<std::pair<const char*, float>>;
    const Values presets[] = {
        {},
        { { "sharpness", 4 }, { "selectivity", 3 }, { "attack", 1 }, { "release", 2 }, { "b3sens", 0 }, { "b4sens", 9 }, { "b4freq", 6500 }, { "b0freq", 2500 } },
        { { "depth", 5.5f }, { "sharpness", 6 }, { "selectivity", 5 }, { "b3sens", 8 }, { "b3freq", 2800 }, { "b3q", 1.4f } },
        { { "depth", 6 }, { "sharpness", 2 }, { "selectivity", 2 }, { "attack", 5 }, { "release", 6 }, { "b1sens", 8 }, { "b1freq", 300 }, { "b3sens", 0 }, { "b5freq", 2000 } },
        { { "mode", 1 }, { "depth", 4 }, { "sharpness", 9 }, { "selectivity", 7 }, { "attack", 4 }, { "b4sens", 8 }, { "b4freq", 6000 }, { "b0freq", 1500 } }
    };
    for (const auto& [id, value] : presets[index]) setValue (id, value);
}

juce::File DeburrEditor::presetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Deburr Presets");
}

void DeburrEditor::refreshPresets()
{
    preset.clear (juce::dontSendNotification);
    preset.addItemList ({ "Default", "Gentle de-ess", "Tame vocal edge", "Low-mid mud", "Cymbal whistle" }, 1);
    userPresets = presetFolder().findChildFiles (juce::File::findFiles, false, "*.deburr");
    userPresets.sort();
    if (! userPresets.isEmpty())
        preset.addSectionHeading ("Yours");
    for (int i = 0; i < userPresets.size(); ++i)
        preset.addItem (userPresets[i].getFileNameWithoutExtension(), 100 + i);
    preset.setTextWhenNothingSelected ("Presets");
}

void DeburrEditor::savePreset()
{
    presetFolder().createDirectory();
    chooser = std::make_unique<juce::FileChooser> ("Save preset", presetFolder().getChildFile ("My preset.deburr"), "*.deburr");
    const auto flags = juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                     | juce::FileBrowserComponent::warnAboutOverwriting;
    chooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        const auto file = fc.getResult();
        if (file == juce::File()) return;
        if (auto xml = proc.apvts.copyState().createXml())
            if (! xml->writeTo (file.withFileExtension ("deburr")))
                juce::AlertWindow::showAsync (juce::MessageBoxOptions::makeOptionsOk (juce::MessageBoxIconType::WarningIcon,
                                              "Preset not saved", "That folder could not be written to."), nullptr);
        refreshPresets();
    });
}

void DeburrEditor::loadPreset (const juce::File& file)
{
    if (auto xml = juce::parseXML (file))
        if (xml->hasTagName (proc.apvts.state.getType()))
        {
            proc.undo.beginNewTransaction();
            proc.apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }
}

void DeburrEditor::swapAB()
{
    slots[slot] = proc.apvts.copyState();
    slot ^= 1;
    if (slots[slot].isValid())
    {
        proc.undo.beginNewTransaction();
        proc.apvts.replaceState (slots[slot].createCopy());
    }
    abButton.setButtonText (slot == 0 ? "A" : "B");
    copyButton.setButtonText (slot == 0 ? "Copy to B" : "Copy to A");
}

void DeburrEditor::timerCallback()
{
    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        proc.undo.beginNewTransaction();
    listen.setToggleState (proc.listenBand.load() == graph.selected, juce::dontSendNotification);
    undoButton.setEnabled (proc.undo.canUndo());
    redoButton.setEnabled (proc.undo.canRedo());
}

void DeburrEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::bg);
    g.setColour (colours::ink);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("Deburr", 14, 10, 120, 28, juce::Justification::centredLeft);
}

void DeburrEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    auto row = [&] (int height) { auto r = area.removeFromTop (height); area.removeFromTop (8); return r; };
    auto place = [] (juce::Rectangle<int>& r, juce::Component& c, int width) { c.setBounds (r.removeFromLeft (width)); r.removeFromLeft (8); };

    auto top = row (28);
    top.removeFromLeft (110);
    place (top, preset, 170);
    place (top, undoButton, 60); place (top, redoButton, 60); place (top, abButton, 40); place (top, copyButton, 90);
    place (top, saveButton, 60); place (top, renderHq, 130);

    auto switches = row (26);
    place (switches, mode, 90); place (switches, bypass, 90); place (switches, delta, 80); place (switches, autoGain, 100);
    place (switches, sidechain, 100); place (switches, stereo, 120); place (switches, quality, 100);

    graph.setBounds (row (290));

    auto bands = row (26);
    for (auto& b : bandButtons) place (bands, b, 80);
    place (bands, bandOn, 90); place (bands, listen, 70);
    const auto menu = bands.removeFromLeft (110);
    shape.setBounds (menu);
    slope.setBounds (menu);

    auto knobRow = row (100);
    for (auto* k : { &depth, &sharpness, &selectivity, &attack, &release, &sens, &q, &bandBalance }) place (knobRow, *k, 102);
    auto outRow = row (100);
    for (auto* k : { &link, &balance, &mix, &trim }) place (outRow, *k, 102);
}
