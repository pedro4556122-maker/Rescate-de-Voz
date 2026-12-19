#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    // Texto con acentos: se escribe en UTF-8 con secuencias \x para que compile igual en todos los sistemas
    juce::String utf8 (const char* s) { return juce::String::fromUTF8 (s); }

    juce::String percentText (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }

    juce::String dbText (float v, int)
    {
        return juce::String (v, 1) + " dB";
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout RescateDeVozProcessor::createParameterLayout()
{
    using juce::AudioParameterBool;
    using juce::AudioParameterChoice;
    using juce::AudioParameterFloat;
    using juce::AudioParameterFloatAttributes;
    using juce::NormalisableRange;
    using juce::ParameterID;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    const auto percent = [] (const char* id, const juce::String& name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                      NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (percentText));
    };

    const auto decibels = [] (const char* id, const juce::String& name)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                                                      NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction (dbText));
    };

    layout.add (decibels ("entrada", "Entrada"));
    layout.add (percent  ("reparar",    "Reparar",  0.0f));
    layout.add (percent  ("limpiar",    "Limpiar",  0.0f));
    layout.add (percent  ("claridad",   "Claridad", 0.0f));
    layout.add (percent  ("cuerpo",     "Cuerpo",   0.0f));
    layout.add (percent  ("saturacion", utf8 ("Saturaci\xc3\xb3n"), 0.0f));
    layout.add (decibels ("salida", "Salida"));
    layout.add (percent  ("mezcla",     "Mezcla",   1.0f));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "modo", 1 }, "Modo",
                                                        juce::StringArray { "Suave", "Normal", "Fuerte" }, 1));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "antisiseo", 1 }, "Anti-siseo", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 1 }, "Bypass", false));

    return layout;
}

RescateDeVozProcessor::RescateDeVozProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ESTADO", createParameterLayout())
{
    entrada    = apvts.getRawParameterValue ("entrada");
    reparar    = apvts.getRawParameterValue ("reparar");
    limpiar    = apvts.getRawParameterValue ("limpiar");
    claridad   = apvts.getRawParameterValue ("claridad");
    cuerpo     = apvts.getRawParameterValue ("cuerpo");
    saturacion = apvts.getRawParameterValue ("saturacion");
    salida     = apvts.getRawParameterValue ("salida");
    mezcla     = apvts.getRawParameterValue ("mezcla");
    modo       = apvts.getRawParameterValue ("modo");
    antiSiseo  = apvts.getRawParameterValue ("antisiseo");
    bypass     = apvts.getRawParameterValue ("bypass");

    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter ("bypass"));
}

void RescateDeVozProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, juce::jmax (1, getTotalNumInputChannels()));
    setLatencySamples (engine.getLatencySamples());
}

bool RescateDeVozProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return out == layouts.getMainInputChannelSet();
}

void RescateDeVozProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numChannels = juce::jmin (buffer.getNumChannels(), getTotalNumInputChannels(), (int) rescate::Engine::kMaxChannels);
    if (numChannels <= 0)
        return;

    rescate::Params p;
    p.inputDb    = entrada->load();
    p.repair     = reparar->load();
    p.clean      = limpiar->load();
    p.clarity    = claridad->load();
    p.body       = cuerpo->load();
    p.saturation = saturacion->load();
    p.outputDb   = salida->load();
    p.mix        = mezcla->load();
    p.mode       = juce::roundToInt (modo->load());
    p.deEss      = antiSiseo->load() > 0.5f;
    p.bypass     = bypass->load() > 0.5f;

    engine.setParams (p);
    engine.process (buffer.getArrayOfWritePointers(), numChannels, buffer.getNumSamples());
}

juce::AudioProcessorEditor* RescateDeVozProcessor::createEditor()
{
    return new RescateDeVozEditor (*this);
}

void RescateDeVozProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void RescateDeVozProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new RescateDeVozProcessor();
}
