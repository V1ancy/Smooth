#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

// French number format with a real minus sign: "−1,5"
juce::String num (float v, int decimals, bool plus = false)
{
    if (std::abs (v) < 0.5f * std::pow (10.0f, (float) -decimals)) v = 0.0f;
    auto s = juce::String (std::abs (v), decimals).replaceCharacter ('.', ',');
    if (v < 0) return u8 ("\xe2\x88\x92") + s;
    return (plus && v > 0 ? "+" : "") + s;
}

float parseNum (const juce::String& t)
{
    auto s = t.replace (u8 ("\xe2\x88\x92"), "-").replaceCharacter (',', '.').retainCharacters ("+-.0123456789");
    return s.getFloatValue();
}
}

SmoothProcessor::SmoothProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout SmoothProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = AudioParameterFloatAttributes().withLabel ("%")
                   .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " %"; })
                   .withValueFromStringFunction ([] (const String& t) { return parseNum (t); });
    auto db = [] (bool plus)
    {
        return AudioParameterFloatAttributes().withLabel ("dB")
                   .withStringFromValueFunction ([plus] (float v, int) { return num (v, 1, plus) + " dB"; })
                   .withValueFromStringFunction ([] (const String& t) { return parseNum (t); });
    };
    auto ceil = AudioParameterFloatAttributes().withLabel ("dB")
                    .withStringFromValueFunction ([] (float v, int) { return v >= -0.05f ? String ("Off") : num (v, 1) + " dB"; })
                    .withValueFromStringFunction ([] (const String& t) { return t.trim().equalsIgnoreCase ("off") ? 0.0f : jmin (0.0f, parseNum (t)); });

    // Smooth = fixed threshold, in dB below 0 dBFS (0 = off); turning right lowers it
    auto thrAttr = AudioParameterFloatAttributes().withLabel ("dB")
                       .withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? String ("Off") : num (-v, 1) + " dB"; })
                       .withValueFromStringFunction ([] (const String& t) { return t.trim().equalsIgnoreCase ("off") ? 0.0f : std::abs (parseNum (t)); });
    NormalisableRange<float> thrRange (0.0f, 18.0f, 0.1f); thrRange.setSkewForCentre (5.0f);
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "smooth", 2 }, "Smooth (threshold)", thrRange, 3.0f, thrAttr));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "ceiling", 1 }, "Ceiling", NormalisableRange<float> (-12, 0, 0.1f), -1.0f, ceil));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-12, 12, 0.1f), 0.0f, db (true)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Clair", u8 ("\xc3\x89quilibr\xc3\xa9"), "Rond" }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "low", 1 }, "Low", NormalisableRange<float> (-6, 6, 0.1f), 1.5f, db (true)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mid", 1 }, "Mid", NormalisableRange<float> (-6, 6, 0.1f), 0.0f, db (true)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "high", 1 }, "High", NormalisableRange<float> (-6, 6, 0.1f), -1.0f, db (true)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "tight", 1 }, "Tight", NormalisableRange<float> (0, 100, 1), 45.0f, pct));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "phase", 1 }, "Phase Rotation", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "hpf", 1 }, "Detection Low Cut", StringArray { "Off", "30 Hz", "60 Hz" }, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "gainmatch", 1 }, "Gain Match", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "delta", 1 }, "Delta", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "tips", 1 }, "Tips", true));
    return layout;
}

void SmoothProcessor::updateEngineParams()
{
    auto v = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    sm::Engine::Params p;
    p.smooth = v ("smooth");
    p.mode = juce::jlimit (0, 2, (int) v ("mode"));
    p.lowDb = v ("low"); p.midDb = v ("mid"); p.highDb = v ("high");
    p.tight = v ("tight") / 100.0;
    p.phaseRotation = v ("phase") > 0.5;
    p.detectHpf = juce::jlimit (0, 2, (int) v ("hpf"));
    p.ceilingDb = v ("ceiling") >= -0.05 ? 0.0 : v ("ceiling");
    p.outDb = v ("output");
    p.gainMatch = v ("gainmatch") > 0.5;
    p.delta = v ("delta") > 0.5;
    p.bypass = v ("bypass") > 0.5;
    engine.setParams (p);
}

void SmoothProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    updateEngineParams();
    setLatencySamples (engine.latency());
}

bool SmoothProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
        && layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SmoothProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    if (buffer.getNumChannels() < 2) return;
    updateEngineParams();
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples());
}

void SmoothProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("editorScale", uiScale, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void SmoothProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiScale = juce::jlimit (0.6f, 1.6f, (float) (double) state.getProperty ("editorScale", 1.0));
            apvts.replaceState (state);
        }
}

juce::StringArray SmoothProcessor::presetNames()
{
    return { u8 ("D\xc3\xa9" "faut"), "Master transparent", "Master dense", "Rond et chaud",
             "Bus batterie", "Bus basse / 808", "Bus voix" };
}

void SmoothProcessor::applyPreset (int index)
{
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* prm = apvts.getParameter (id))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
            prm->endChangeGesture();
        }
    };

    // start from defaults (keeps Tips and Bypass as they are)
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (ranged->getParameterID() != "tips" && ranged->getParameterID() != "bypass")
            {
                ranged->beginChangeGesture();
                ranged->setValueNotifyingHost (ranged->getDefaultValue());
                ranged->endChangeGesture();
            }

    switch (index)
    {
        case 1: set ("smooth", 1.5f); set ("mode", 0); set ("tight", 30); break;
        case 2: set ("smooth", 5.0f); set ("tight", 55); set ("low", 0.5f); break;
        case 3: set ("smooth", 3.5f); set ("mode", 2); set ("high", -0.5f); break;
        case 4: set ("smooth", 8.0f); set ("mode", 0); set ("tight", 60); set ("ceiling", 0); break;
        case 5: set ("smooth", 8.0f); set ("low", 0.0f); set ("tight", 75); set ("ceiling", 0); set ("hpf", 0); break;
        case 6: set ("smooth", 9.0f); set ("mode", 2); set ("low", 3.0f); set ("tight", 20); set ("ceiling", 0); set ("hpf", 2); break;
        default: break;
    }
}

void SmoothProcessor::selectAB (int slot)
{
    if (slot == currentAB) return;
    abState[currentAB] = apvts.copyState();
    if (abState[slot].isValid())
    {
        const bool tips = apvts.getRawParameterValue ("tips")->load() > 0.5f;
        apvts.replaceState (abState[slot].createCopy());
        if (auto* t = apvts.getParameter ("tips")) t->setValueNotifyingHost (tips ? 1.0f : 0.0f);
    }
    currentAB = slot;
}

void SmoothProcessor::copyToOtherSlot()
{
    abState[1 - currentAB] = apvts.copyState();
}

juce::AudioProcessorEditor* SmoothProcessor::createEditor() { return new SmoothEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SmoothProcessor(); }
