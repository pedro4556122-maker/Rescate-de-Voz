#pragma once

#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>

#include "VoiceRescueDSP.h"

class RescateDeVozProcessor : public juce::AudioProcessor
{
public:
    RescateDeVozProcessor();
    ~RescateDeVozProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Que el boton "Bypass" del host (REAPER) y el del plugin sean el mismo
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

private:
    rescate::Engine engine;

    std::atomic<float>* entrada    = nullptr;
    std::atomic<float>* reparar    = nullptr;
    std::atomic<float>* limpiar    = nullptr;
    std::atomic<float>* claridad   = nullptr;
    std::atomic<float>* cuerpo     = nullptr;
    std::atomic<float>* saturacion = nullptr;
    std::atomic<float>* salida     = nullptr;
    std::atomic<float>* mezcla     = nullptr;
    std::atomic<float>* modo       = nullptr;
    std::atomic<float>* antiSiseo  = nullptr;
    std::atomic<float>* bypass     = nullptr;

    juce::AudioParameterBool* bypassParam = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RescateDeVozProcessor)
};
