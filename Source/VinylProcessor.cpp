#include "VinylProcessor.h"
#include "VinylEditor.h"

namespace
{
    using Float  = juce::AudioParameterFloat;
    using Bool   = juce::AudioParameterBool;
    using Choice = juce::AudioParameterChoice;
    using Range  = juce::NormalisableRange<float>;
    using FloatAttr = juce::AudioParameterFloatAttributes;

    juce::ParameterID pid (const char* id) { return juce::ParameterID { id, 1 }; }

    FloatAttr attrFor (const bwp::Def& d)
    {
        const juce::String unit (d.unit);
        const int decimals = d.decimals;
        if (unit == "%")
            return FloatAttr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; });
        return FloatAttr().withStringFromValueFunction ([unit, decimals] (float v, int)
        {
            return unit.isEmpty() ? juce::String (v, decimals) : juce::String (v, decimals) + " " + unit;
        });
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout BoomBapVinylProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    size_t n = 0;
    const bwp::Def* defs = bwp::defs (n);
    for (size_t i = 0; i < n; ++i)
    {
        const auto& d = defs[i];
        switch (d.kind)
        {
            case bwp::kFloat:
                layout.add (std::make_unique<Float> (pid (d.id), d.name, Range (d.lo, d.hi, d.step, d.skew), d.def, attrFor (d)));
                break;
            case bwp::kBool:
                layout.add (std::make_unique<Bool> (pid (d.id), d.name, d.def > 0.5f));
                break;
            case bwp::kChoice:
                layout.add (std::make_unique<Choice> (pid (d.id), d.name, juce::StringArray::fromTokens (d.choices, "|", ""), (int) d.def));
                break;
        }
    }
    return layout;
}

BoomBapVinylProcessor::BoomBapVinylProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    size_t n = 0;
    const bwp::Def* defs = bwp::defs (n);
    raw.reserve (n);
    for (size_t i = 0; i < n; ++i)
        raw.push_back (apvts.getRawParameterValue (defs[i].id));

    // every new copy gets its own record, so no two projects crackle the same way (a saved project restores its own)
    if (auto* ch = apvts.getParameter ("record"))
        ch->setValueNotifyingHost (ch->convertTo0to1 ((float) (juce::Random::getSystemRandom().nextInt (99) + 1)));
}

bbw::Params BoomBapVinylProcessor::readParams() const
{
    bbw::Params p;
    size_t n = 0;
    const bwp::Def* defs = bwp::defs (n);
    for (size_t i = 0; i < n; ++i)
        bwp::applyValue (p, defs[i], raw[i]->load());
    return p;
}

void BoomBapVinylProcessor::prepareToPlay (double sampleRate, int)
{
    sampleRateNow = sampleRate;
    chain.prepare (sampleRate);
    chain.setParams (readParams());
    setLatencySamples (chain.latencySamples());
}

bool BoomBapVinylProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet()  == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void BoomBapVinylProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2)
        return;

    chain.setParams (readParams());
    chain.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());

    using L = VinylLive;
    auto set = [this] (L::Index i, double x) { live.v[(size_t) i].store ((float) x, std::memory_order_relaxed); };
    set (L::RevPhase, chain.revolutionPhase()); set (L::GrooveStress, chain.grooveStress());
    set (L::CrackleDb, chain.crackleLevelDb()); set (L::LimiterGr, chain.limiterGainDb()); set (L::CutGr, chain.cutReductionDb());
}

juce::AudioProcessorEditor* BoomBapVinylProcessor::createEditor()
{
    return new BoomBapVinylEditor (*this);
}

void BoomBapVinylProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void BoomBapVinylProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BoomBapVinylProcessor();
}
