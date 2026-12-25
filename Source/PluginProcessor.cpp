#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout DeburrProcessor::createLayout()
{
    APVTS::ParameterLayout layout;
    auto num = [&] (const juce::String& id, const juce::String& name, float lo, float hi, float step, float def, float skewMid = 0)
    {
        juce::NormalisableRange<float> range (lo, hi, step);
        if (skewMid > 0) range.setSkewForCentre (skewMid);
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, def));
    };
    auto flag = [&] (const juce::String& id, const juce::String& name, bool def)
    { layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def)); };
    auto pick = [&] (const juce::String& id, const juce::String& name, const juce::StringArray& items, int def)
    { layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def)); };

    pick ("mode", "Mode", { "Soft", "Hard" }, 0);
    num ("depth", "Depth", 0, 10, 0.1f, 5);
    num ("sharpness", "Sharpness", 0, 10, 0.1f, 5);
    num ("selectivity", "Selectivity", 0, 10, 0.1f, 4);
    num ("attack", "Attack", 0, 10, 0.1f, 3);
    num ("release", "Release", 0, 10, 0.1f, 4);
    pick ("stereo", "Stereo mode", { "Mid/side", "Left/right" }, 0);
    num ("link", "Stereo link", 0, 100, 1, 100);
    num ("balance", "Stereo balance", -100, 100, 1, 0);
    num ("mix", "Mix", 0, 100, 1, 100);
    num ("trim", "Trim", -12, 12, 0.1f, 0);
    flag ("delta", "Delta", false);
    flag ("bypass", "Bypass", false);
    flag ("autogain", "Auto gain", false);
    flag ("sidechain", "Sidechain", false);
    pick ("quality", "Quality", { "Eco", "Normal", "High" }, 1);

    flag ("renderhq", "High quality render", true);

    const deburr::Params defaults;
    for (int i = 0; i < 6; ++i)
    {
        const auto& b = defaults.bands[(size_t) i];
        const auto name = i == 0 ? juce::String ("Low cut") : i == 5 ? juce::String ("High cut") : "Band " + juce::String (i);
        flag (bandId (i, "on"), name + " on", true);
        num (bandId (i, "freq"), name + " frequency", 20, 20000, 1, (float) b.freq, 632);
        if (i == 0 || i == 5)
            pick (bandId (i, "slope"), name + " slope", { "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 2);
        if (i > 0 && i < 5)
        {
            num (bandId (i, "sens"), name + " sensitivity", -12, 12, 0.5f, (float) b.sens);
            num (bandId (i, "q"), name + " Q", 0.3f, 8, 0.1f, 1, 1.5f);
            num (bandId (i, "bal"), name + " balance", -100, 100, 1, 0);
            pick (bandId (i, "shape"), name + " shape", { "Bell", "Low shelf", "High shelf", "Tilt", "Band shelf", "Band reject" }, 0);
        }
    }
    return layout;
}

DeburrProcessor::DeburrProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, &undo, "Deburr", createLayout())
{
    for (auto& v : meterInput) v = -200.0f;
}

deburr::Params DeburrProcessor::readParams() const
{
    auto get = [this] (const juce::String& id) { return (double) apvts.getRawParameterValue (id)->load(); };
    deburr::Params p;
    p.hard = get ("mode") > 0.5;              p.midSide = get ("stereo") < 0.5;
    p.depth = get ("depth");                  p.sharpness = get ("sharpness");
    p.selectivity = get ("selectivity");      p.attack = get ("attack");
    p.release = get ("release");              p.link = get ("link");
    p.balance = get ("balance");              p.mix = get ("mix");
    p.trimDb = get ("trim");                  p.delta = get ("delta") > 0.5;
    p.bypass = get ("bypass") > 0.5;          p.autoGain = get ("autogain") > 0.5;
    p.sidechain = get ("sidechain") > 0.5;    p.listen = listenBand.load();
    p.quality = static_cast<deburr::Quality> ((int) get ("quality"));
    p.offline = isNonRealtime();         p.renderHq = get ("renderhq") > 0.5;
    for (int i = 0; i < 6; ++i)
    {
        auto& b = p.bands[(size_t) i];
        b.on = get (bandId (i, "on")) > 0.5;
        b.freq = get (bandId (i, "freq"));
        if (i == 0 || i == 5)
            b.slope = 6 << (int) get (bandId (i, "slope"));
        if (i > 0 && i < 5)
        {
            b.sens = get (bandId (i, "sens"));
            b.q = get (bandId (i, "q"));
            b.balance = get (bandId (i, "bal"));
            b.shape = deburr::shapeFromChoice ((int) get (bandId (i, "shape")));
        }
    }
    return p;
}

void DeburrProcessor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate;
    engine.configure (readParams());
    engine.prepare (sampleRate);
    pendingLatency = engine.latency();
    setLatencySamples (engine.latency());
}

bool DeburrProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto main = layouts.getMainInputChannelSet();
    if (main != layouts.getMainOutputChannelSet()) return false;
    if (main != juce::AudioChannelSet::mono() && main != juce::AudioChannelSet::stereo()) return false;
    const auto side = layouts.getChannelSet (true, 1);
    return side.isDisabled() || side == juce::AudioChannelSet::mono() || side == juce::AudioChannelSet::stereo();
}

void DeburrProcessor::run (juce::AudioBuffer<float>& buffer, bool forceBypass)
{
    juce::ScopedNoDenormals noDenormals;
    auto params = readParams();
    params.bypass = params.bypass || forceBypass;

    auto main = getBusBuffer (buffer, true, 0);
    auto side = getBusBuffer (buffer, true, 1);
    const bool hasSide = side.getNumChannels() > 0;
    params.sidechain = params.sidechain && hasSide;

    engine.configure (params);
    if (engine.latency() != pendingLatency.load())
    {
        pendingLatency = engine.latency();
        triggerAsyncUpdate();
    }

    const bool stereo = main.getNumChannels() > 1;
    engine.process (main.getWritePointer (0),
                    stereo ? main.getWritePointer (1) : nullptr,
                    hasSide ? side.getReadPointer (0) : nullptr,
                    hasSide && side.getNumChannels() > 1 ? side.getReadPointer (1) : nullptr,
                    buffer.getNumSamples());

    // copy the latest frame for the editor, peak-held into log spaced points
    const auto& in = engine.inputSpectrumDb();
    const auto& red = engine.reductionDb();
    const int n = engine.fftSize(), bins = n / 2 + 1;
    auto binAt = [&] (int i) { return juce::jlimit (0, bins - 1, (int) (20.0 * std::pow (1000.0, i / (double) meterPoints) * n / rate)); };
    for (int i = 0; i < meterPoints; ++i)
    {
        const int lo = binAt (i), hi = juce::jmax (lo, binAt (i + 1));
        double a = -200, b = 0;
        for (int k = lo; k <= hi; ++k) { a = juce::jmax (a, in[(size_t) k]); b = juce::jmax (b, red[(size_t) k]); }
        meterInput[(size_t) i] = (float) a;
        meterRed[(size_t) i] = (float) b;
    }
}

void DeburrProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)         { run (b, false); }
void DeburrProcessor::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&) { run (b, true); }

juce::AudioProcessorEditor* DeburrProcessor::createEditor() { return new DeburrEditor (*this); }

void DeburrProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void DeburrProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new DeburrProcessor(); }
