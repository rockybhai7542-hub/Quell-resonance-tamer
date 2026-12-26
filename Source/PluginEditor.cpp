#include "PluginEditor.h"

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
    g.fillAll (hw::screen);
    g.setFont (hw::font (11.0f));
    for (int f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 })
    {
        g.setColour (hw::grid);
        g.drawVerticalLine ((int) xFor (f), 0.0f, h);
        g.setColour (hw::trace);
        g.drawText (f >= 1000 ? juce::String (f / 1000) + " kHz" : juce::String (f) + " Hz", (int) xFor (f) + 4, (int) h - 17, 48, 14, juce::Justification::left);
    }
    for (int d : { 6, 12, 18, 24 })
    {
        const float y = (float) d / 30.0f * h * 0.7f;
        g.setColour (hw::grid);
        g.drawHorizontalLine ((int) y, 0.0f, w);
        g.setColour (hw::amber.withAlpha (0.85f));
        g.drawText ("-" + juce::String (d) + " dB", (int) w - 50, (int) y - 14, 44, 13, juce::Justification::right);
    }

    const int n = DeburrProcessor::meterPoints;
    auto smoothed = [n] (const auto& data, int i)
    {
        float sum = 0, weight = 0;
        for (int k = -3; k <= 3; ++k)
        {
            const float wk = (float) (4 - std::abs (k));
            sum += wk * data[(size_t) juce::jlimit (0, n - 1, i + k)].load(); weight += wk;
        }
        return sum / weight;
    };
    juce::Path input, red;
    input.startNewSubPath (0, h);
    red.startNewSubPath (0, 0);
    for (int i = 0; i < n; ++i)
    {
        const float x = w * (float) i / (float) (n - 1);
        input.lineTo (x, h - juce::jlimit (0.0f, 1.0f, (smoothed (proc.meterInput, i) + 90.0f) / 90.0f) * h * 0.8f);
        red.lineTo (x, juce::jlimit (0.0f, 30.0f, smoothed (proc.meterRed, i)) / 30.0f * h * 0.7f);
    }
    input.lineTo (w, h); input.closeSubPath();
    red.lineTo (w, 0);   red.closeSubPath();
    g.setColour (hw::trace.withAlpha (0.2f));  g.fillPath (input);
    g.setColour (hw::trace.withAlpha (0.6f));  g.strokePath (input, juce::PathStrokeType (1.0f));
    g.setColour (hw::amber.withAlpha (0.4f));  g.fillPath (red);
    g.setColour (hw::amber);                   g.strokePath (red, juce::PathStrokeType (1.2f));

    std::array<deburr::Band, 6> bands;
    for (int i = 0; i < 6; ++i) bands[(size_t) i] = band (i);

    juce::Path curve;
    for (int x = 0; x <= getWidth(); x += 2)
    {
        double total = 0;
        for (const auto& b : bands) total += deburr::bandDb (b, freqFor ((float) x));
        const float y = yFor (total);
        if (x == 0) curve.startNewSubPath (0, y); else curve.lineTo ((float) x, y);
    }
    g.setColour (hw::curve.withAlpha (0.2f)); g.strokePath (curve, juce::PathStrokeType (6.0f));
    g.setColour (hw::curve);                  g.strokePath (curve, juce::PathStrokeType (1.8f));

    for (int i = 0; i < 6; ++i)
    {
        const auto& b = bands[(size_t) i];
        const float r = i == selected ? 9.0f : 7.0f;
        const juce::Rectangle<float> dot (xFor (b.freq) - r, yFor (b.sens) - r, r * 2, r * 2);
        g.setColour (bandColour[i]);
        if (b.on) g.fillEllipse (dot); else g.drawEllipse (dot, 2.0f);
    }

    // glass reflection
    g.setGradientFill ({ juce::Colours::white.withAlpha (0.06f), 0, 0, juce::Colours::transparentWhite, 0, h * 0.45f, false });
    g.fillRect (getLocalBounds().removeFromTop ((int) (h * 0.45f)));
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
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 17);
    label.setFont (hw::font (12.5f, true));
    label.setMinimumHorizontalScale (0.8f);
    addAndMakeVisible (label);
    addAndMakeVisible (slider);

    slider.onMenu = [this] { showMenu(); };
    slider.addMouseListener (this, true);   // the readout is a child of the slider
    label.addMouseListener (this, false);
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && e.eventComponent != &slider)   // the knob itself is handled by MenuSlider
        showMenu();
}

void Knob::showMenu()
{
    if (parameter == nullptr || ! isEnabled()) return;
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addItem ("Reset " + label.getText(), [safe = juce::Component::SafePointer<Knob> (this)]
    {
        if (safe != nullptr) safe->resetToDefault();
    });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slider).withMousePosition());
}

void Knob::resetToDefault()
{
    if (parameter == nullptr) return;
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost (parameter->getDefaultValue());
    parameter->endChangeGesture();
}

void Knob::attach (juce::AudioProcessorValueTreeState& state, const juce::String& id)
{
    attachment.reset();
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, slider);
    slider.setNumDecimalPlacesToDisplay (1);
    if (auto* param = state.getParameter (id))
        slider.setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
    parameter = state.getParameter (id);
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
        { &depth.slider, "How much reduction. Right-click to reset." }, { &sharpness.slider, "Higher makes narrower cuts. Right-click to reset." },
        { &selectivity.slider, "Higher cuts only the strongest resonances. Right-click to reset." },
        { &attack.slider, "How fast cuts appear. Right-click to reset." }, { &release.slider, "How fast cuts let go. Right-click to reset." },
        { &delta, "Hear only what is being removed" }, { &listen, "Hear what this band removes" },
        { &sidechain, "Detect resonances from the sidechain input" }, { &renderHq, "Denser processing when exporting" },
        { &graph, "Drag a dot to focus. Scroll to change width. Double-click to switch off." } };
    for (auto& [client, text] : tips) client->setTooltip (text);
    for (auto* k : { &link, &balance, &mix, &trim, &sens, &q, &bandBalance })
        k->slider.setTooltip ("Right-click to reset");

    selectBand (3);
    setSize (1000, 690);
    timerCallback();
    sendLookAndFeelChange();   // rebuilds the readouts with the hardware colours
    startTimerHz (20);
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
    for (auto* k : { &sens, &q, &bandBalance }) { k->parameter = nullptr; }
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
    // reduction meter: fast rise, slow fall
    float peak = 0;
    for (const auto& v : proc.meterRed) peak = juce::jmax (peak, v.load());
    meterLevel = peak > meterLevel ? peak : meterLevel * 0.82f;
    repaint (meterArea);

    if (! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        proc.undo.beginNewTransaction();
    listen.setToggleState (proc.listenBand.load() == graph.selected, juce::dontSendNotification);
    undoButton.setEnabled (proc.undo.canUndo());
    redoButton.setEnabled (proc.undo.canRedo());
}

void DeburrEditor::paint (juce::Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    g.setGradientFill ({ hw::metalHi, 0, 0, hw::metalLo, 0, all.getBottom(), false });
    g.fillAll();

    juce::Random grain (7);   // fixed seed so the brushing never shimmers
    for (int y = 0; y < getHeight(); y += 2)
    {
        g.setColour ((grain.nextBool() ? juce::Colours::white : juce::Colours::black).withAlpha (grain.nextFloat() * 0.06f));
        g.drawHorizontalLine (y, 0.0f, all.getWidth());
    }
    for (float x : { 13.0f, all.getWidth() - 13.0f })
        for (float y : { 13.0f, all.getHeight() - 13.0f })
            hw::screw (g, x, y);

    g.setColour (hw::ink);
    g.setFont (hw::font (25.0f, true).withExtraKerningFactor (0.18f));
    g.drawText ("DEBURR", 34, 10, 150, 30, juce::Justification::centredLeft);
    g.setColour (hw::soft);
    g.setFont (hw::font (9.5f).withExtraKerningFactor (0.12f));
    g.drawText ("RESONANCE TAMER", 35, 36, 150, 12, juce::Justification::centredLeft);

    for (const auto& [area, title] : sections)
    {
        const auto r = area.toFloat();
        g.setColour (juce::Colours::white.withAlpha (0.55f)); g.drawRoundedRectangle (r.translated (0, 1), 7, 1.2f);
        g.setColour (hw::ink.withAlpha (0.35f));              g.drawRoundedRectangle (r, 7, 1.2f);
        g.setColour (hw::soft);
        g.setFont (hw::font (10.5f, true).withExtraKerningFactor (0.2f));
        g.drawText (title, area.withHeight (20), juce::Justification::centred);
    }

    // screen bezel
    const auto bezel = screenFrame.toFloat();
    g.setGradientFill ({ juce::Colour (0xff15171a), 0, bezel.getY(), juce::Colour (0xff3c4044), 0, bezel.getBottom(), false });
    g.fillRoundedRectangle (bezel, 9);
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    g.drawLine (bezel.getX() + 9, bezel.getBottom() + 1, bezel.getRight() - 9, bezel.getBottom() + 1, 1.0f);

    // reduction meter: one lamp per 2 dB, filling downwards like the graph
    const auto m = meterArea.toFloat();
    g.setColour (hw::cap);
    g.fillRoundedRectangle (m, 5);
    const int lamps = 12;
    const float step = (m.getHeight() - 26) / (float) lamps;
    for (int i = 0; i < lamps; ++i)
    {
        const bool lit = meterLevel >= 2.0f * (float) i + 1.0f;
        g.setColour (lit ? (i < 8 ? hw::amber : hw::red) : juce::Colour (0xff3d342b));
        g.fillRoundedRectangle (m.getX() + 9, m.getY() + 6 + step * (float) i, m.getWidth() - 18, step - 4, 2);
    }
    g.setColour (juce::Colour (0xffeceeea));
    g.setFont (hw::font (10.0f, true));
    g.drawText ("CUT", meterArea.withTop (meterArea.getBottom() - 20), juce::Justification::centred);
}

void DeburrEditor::resized()
{
    auto put = [] (juce::Component& c, int x, int y, int w, int h) { c.setBounds (x, y, w, h); };

    put (preset, 196, 14, 190, 28);    put (saveButton, 392, 14, 60, 28);
    put (undoButton, 466, 14, 58, 28); put (redoButton, 528, 14, 58, 28);
    put (abButton, 600, 14, 36, 28);   put (copyButton, 640, 14, 90, 28);
    put (quality, 744, 14, 100, 28);   put (renderHq, 848, 14, 120, 28);

    screenFrame = { 18, 56, 912, 320 };
    graph.setBounds (screenFrame.reduced (10));
    meterArea = { 938, 56, 44, 320 };

    int x = 18;
    for (auto& b : bandButtons) { put (b, x, 386, 86, 28); x += 90; }
    put (bandOn, x + 14, 386, 100, 28);
    put (listen, x + 118, 386, 70, 28);
    put (shape, x + 192, 386, 128, 28);
    put (slope, x + 192, 386, 128, 28);

    sections = { { { 18, 424, 372, 248 }, "REDUCTION" }, { { 398, 424, 176, 248 }, "BAND" }, { { 582, 424, 96, 248 }, "SPEED" },
                 { { 686, 424, 148, 248 }, "STEREO" }, { { 842, 424, 140, 248 }, "OUTPUT" } };

    put (depth, 26, 444, 164, 184);
    put (sharpness, 192, 466, 96, 126);
    put (selectivity, 288, 466, 96, 126);
    put (mode, 56, 634, 104, 28);
    put (delta, 200, 634, 84, 28);
    put (bypass, 290, 634, 92, 28);

    put (sens, 402, 446, 84, 108);
    put (q, 486, 446, 84, 108);
    put (bandBalance, 444, 556, 84, 108);

    put (attack, 588, 446, 84, 108);
    put (release, 588, 556, 84, 108);

    put (link, 690, 446, 70, 108);
    put (balance, 760, 446, 70, 108);
    put (stereo, 704, 580, 112, 28);
    put (sidechain, 704, 622, 112, 28);

    put (mix, 845, 446, 67, 108);
    put (trim, 912, 446, 67, 108);
    put (autoGain, 860, 622, 104, 28);
}
