#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"

// Perilla redonda con arco de color
class KnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KnobLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider&) override;
};

class RescateDeVozEditor : public juce::AudioProcessorEditor
{
public:
    explicit RescateDeVozEditor (RescateDeVozProcessor&);
    ~RescateDeVozEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment   = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment   = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboBoxAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment; // se declara al final: se destruye primero
    };

    void setupKnob (Knob& knob, const juce::String& paramId, const juce::String& text, juce::Colour colour);
    void placeKnob (Knob& knob, juce::Rectangle<int> cell);

    RescateDeVozProcessor& processor;
    KnobLookAndFeel lookAndFeel;

    Knob reparar, limpiar, claridad, cuerpo, saturacion;
    Knob entrada, mezcla, salida;

    juce::Label modoLabel;
    juce::ComboBox modoBox;
    juce::ToggleButton antiSiseoButton { "Anti-siseo" };
    juce::ToggleButton bypassButton { "Bypass" };

    std::unique_ptr<ComboBoxAttachment> modoAttachment;
    std::unique_ptr<ButtonAttachment> antiSiseoAttachment, bypassAttachment;

    juce::Rectangle<int> repairArea, colorArea, levelsArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RescateDeVozEditor)
};
