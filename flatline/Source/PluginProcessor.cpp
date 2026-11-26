#include "PluginProcessor.h"

using APF = juce::AudioParameterFloat;
using APB = juce::AudioParameterBool;
using PID = juce::ParameterID;
using Attr = juce::AudioParameterFloatAttributes;

static const juce::NormalisableRange<float> kCeilingRange (-60.f, 10.f, 0.1f);

juce::AudioProcessorValueTreeState::ParameterLayout FlatLineProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    auto R = [] (float lo, float hi, float step = 0.1f, float skew = 1.f) { return juce::NormalisableRange<float> (lo, hi, step, skew); };

    l.add (std::make_unique<APB> (PID { "analyze", 1 }, "Analyze (5 s)", false));
    l.add (std::make_unique<APF> (PID { "ceiling", 1 }, "Ceiling", kCeilingRange, -25.f, Attr().withLabel ("dB")));
    l.add (std::make_unique<APF> (PID { "range", 1 },   "Range", R (6.f, 60.f), 24.f, Attr().withLabel ("dB")));
    l.add (std::make_unique<APF> (PID { "slope", 1 },   "Slope", R (0.f, 9.f), 4.5f, Attr().withLabel ("dB/oct")));
    l.add (std::make_unique<APF> (PID { "cutoff", 1 },  "Upper Cutoff", R (100.f, 500.f, 1.f, 0.6f), 250.f, Attr().withLabel ("Hz")));
    l.add (std::make_unique<APF> (PID { "upAmt", 1 },   "Up Amount", R (0.f, 100.f, 1.f), 50.f, Attr().withLabel ("%")));
    l.add (std::make_unique<APF> (PID { "downAmt", 1 }, "Down Amount", R (0.f, 100.f, 1.f), 50.f, Attr().withLabel ("%")));
    l.add (std::make_unique<APF> (PID { "ratio", 1 },   "Ratio", R (1.2f, 10.f, 0.1f, 0.6f), 3.f));
    l.add (std::make_unique<APF> (PID { "maxBoost", 1 }, "Max Boost", R (0.f, 18.f), 9.f, Attr().withLabel ("dB")));
    l.add (std::make_unique<APF> (PID { "maxCut", 1 },  "Max Cut", R (0.f, 24.f), 12.f, Attr().withLabel ("dB")));
    l.add (std::make_unique<APF> (PID { "deadband", 1 }, "Deadband", R (0.f, 6.f), 1.5f, Attr().withLabel ("dB")));
    l.add (std::make_unique<APF> (PID { "speed", 1 },   "Speed", R (0.25f, 4.f, 0.01f, 0.5f), 1.f, Attr().withLabel ("x")));
    l.add (std::make_unique<APF> (PID { "gate", 1 },    "Gate", R (-90.f, -40.f), -65.f, Attr().withLabel ("dB")));
    l.add (std::make_unique<APB> (PID { "follow", 1 },  "Follow Fundamental", true));
    l.add (std::make_unique<APF> (PID { "trackMax", 1 }, "Tracker Max Hz", R (40.f, 200.f, 1.f, 0.6f), 70.f, Attr().withLabel ("Hz")));
    l.add (std::make_unique<APF> (PID { "comp", 1 },    "Output Compensation", R (0.f, 100.f, 1.f), 100.f, Attr().withLabel ("%")));
    l.add (std::make_unique<APF> (PID { "trim", 1 },    "Output Trim", R (-12.f, 12.f), 0.f, Attr().withLabel ("dB")));
    return l;
}

FlatLineProcessor::FlatLineProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

bool FlatLineProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return in == out && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void FlatLineProcessor::prepareToPlay (double sr, int)
{
    core.prepare (sr);
    setLatencySamples (0); // IIR only, no look-ahead
    lastAnalyze = false;
}

void FlatLineProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto get = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };

    fl::Params p;
    p.ceilingDb  = get ("ceiling");   p.rangeDb  = get ("range");     p.slope = get ("slope");
    p.cutoffHz   = get ("cutoff");    p.upAmt    = get ("upAmt") / 100.0;
    p.downAmt    = get ("downAmt") / 100.0;
    p.ratio      = get ("ratio");     p.maxBoostDb = get ("maxBoost"); p.maxCutDb = get ("maxCut");
    p.deadbandDb = get ("deadband");  p.speed    = get ("speed");     p.gateDb = get ("gate");
    p.follow     = get ("follow") > 0.5;  p.trackMaxHz = get ("trackMax");
    p.compAmt    = get ("comp") / 100.0;  p.trimDb = get ("trim");
    core.setParams (p);

    const bool wantAnalyze = get ("analyze") > 0.5;
    if (wantAnalyze && ! lastAnalyze) core.startAnalyze();
    if (! wantAnalyze && lastAnalyze && core.analyzeState() != fl::Leveler::Done) core.cancelAnalyze();
    lastAnalyze = wantAnalyze;

    if (core.analyzeState() == fl::Leveler::Done)
    {
        learned.store ((float) core.analyzeResult());
        core.cancelAnalyze();
        triggerAsyncUpdate();
    }

    core.process (buffer.getArrayOfWritePointers(), juce::jmin (buffer.getNumChannels(), 2), buffer.getNumSamples());
}

void FlatLineProcessor::handleAsyncUpdate()
{
    // message thread: write the learned ceiling and release the Analyze button
    if (auto* c = apvts.getParameter ("ceiling"))
        c->setValueNotifyingHost (kCeilingRange.convertTo0to1 (juce::jlimit (-60.f, 10.f, learned.load())));
    if (auto* a = apvts.getParameter ("analyze"))
        a->setValueNotifyingHost (0.f);
}

juce::AudioProcessorEditor* FlatLineProcessor::createEditor()
{
    return new juce::GenericAudioProcessorEditor (*this);
}

void FlatLineProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void FlatLineProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FlatLineProcessor(); }
