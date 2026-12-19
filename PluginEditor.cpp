#include "PluginEditor.h"

namespace
{
    const juce::Colour kBackgroundTop    { 0xff1a1e27 };
    const juce::Colour kBackgroundBottom { 0xff0f1218 };
    const juce::Colour kPanel            { 0xff202531 };
    const juce::Colour kTeal             { 0xff35d0ba };
    const juce::Colour kAmber            { 0xfff5a524 };
    const juce::Colour kGrey             { 0xff9aa5b8 };
    const juce::Colour kText             { 0xffe9edf4 };
    const juce::Colour kMutedText        { 0xff8a94a6 };

    constexpr int kWidth = 720;
    constexpr int kHeight = 500;
}

// ---------------------------------------------------------------------------
KnobLookAndFeel::KnobLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, kText);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, kText);

    setColour (juce::ToggleButton::textColourId, kText);
    setColour (juce::ToggleButton::tickColourId, kTeal);
    setColour (juce::ToggleButton::tickDisabledColourId, kMutedText);

    setColour (juce::ComboBox::backgroundColourId, kPanel);
    setColour (juce::ComboBox::textColourId, kText);
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff3a4152));
    setColour (juce::ComboBox::arrowColourId, kGrey);
    setColour (juce::PopupMenu::backgroundColourId, kPanel);
    setColour (juce::PopupMenu::textColourId, kText);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2c3445));
}

void KnobLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                        float sliderPos, float startAngle, float endAngle, juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (6.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
    const auto centre = bounds.getCentre();
    const float angle = startAngle + sliderPos * (endAngle - startAngle);
    const auto accent = slider.findColour (juce::Slider::rotarySliderFillColourId);

    // Cuerpo de la perilla
    const float bodyRadius = radius - 9.0f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b3140), centre.x, centre.y - bodyRadius,
                                             juce::Colour (0xff171b23), centre.x, centre.y + bodyRadius, false));
    g.fillEllipse (centre.x - bodyRadius, centre.y - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);

    // Pista y arco de valor
    const float arcRadius = radius - 3.0f;
    const juce::PathStrokeType stroke (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
    g.setColour (juce::Colour (0xff2c3342));
    g.strokePath (track, stroke);

    if (slider.isEnabled() && sliderPos > 0.0f)
    {
        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
        g.setColour (accent);
        g.strokePath (value, stroke);
    }

    // Indicador
    juce::Path pointer;
    const float pointerLength = bodyRadius * 0.62f;
    pointer.addRoundedRectangle (-1.8f, -bodyRadius + 4.0f, 3.6f, pointerLength, 1.8f);
    g.setColour (kText);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
}

// ---------------------------------------------------------------------------
RescateDeVozEditor::RescateDeVozEditor (RescateDeVozProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setLookAndFeel (&lookAndFeel);

    setupKnob (reparar,    "reparar",    "Reparar", kTeal);
    setupKnob (limpiar,    "limpiar",    "Limpiar", kTeal);
    setupKnob (claridad,   "claridad",   "Claridad", kTeal);
    setupKnob (cuerpo,     "cuerpo",     "Cuerpo", kAmber);
    setupKnob (saturacion, "saturacion", juce::String::fromUTF8 ("Saturaci\xc3\xb3n"), kAmber);
    setupKnob (entrada,    "entrada",    "Entrada", kGrey);
    setupKnob (mezcla,     "mezcla",     "Mezcla", kGrey);
    setupKnob (salida,     "salida",     "Salida", kGrey);

    modoLabel.setText (juce::String::fromUTF8 ("Modo de reparaci\xc3\xb3n"), juce::dontSendNotification);
    modoLabel.setJustificationType (juce::Justification::centredLeft);
    modoLabel.setColour (juce::Label::textColourId, kMutedText);
    addAndMakeVisible (modoLabel);

    modoBox.addItemList (juce::StringArray { "Suave", "Normal", "Fuerte" }, 1);
    addAndMakeVisible (modoBox);
    modoAttachment = std::make_unique<ComboBoxAttachment> (processor.apvts, "modo", modoBox);

    addAndMakeVisible (antiSiseoButton);
    addAndMakeVisible (bypassButton);
    antiSiseoAttachment = std::make_unique<ButtonAttachment> (processor.apvts, "antisiseo", antiSiseoButton);
    bypassAttachment    = std::make_unique<ButtonAttachment> (processor.apvts, "bypass", bypassButton);

    setSize (kWidth, kHeight);
}

RescateDeVozEditor::~RescateDeVozEditor()
{
    for (auto* k : { &reparar, &limpiar, &claridad, &cuerpo, &saturacion, &entrada, &mezcla, &salida })
        k->slider.setLookAndFeel (nullptr);

    setLookAndFeel (nullptr);
}

void RescateDeVozEditor::setupKnob (Knob& knob, const juce::String& paramId, const juce::String& text, juce::Colour colour)
{
    knob.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 22);
    knob.slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
    knob.slider.setColour (juce::Slider::rotarySliderFillColourId, colour);
    knob.slider.setLookAndFeel (&lookAndFeel);
    addAndMakeVisible (knob.slider);

    knob.label.setText (text, juce::dontSendNotification);
    knob.label.setJustificationType (juce::Justification::centred);
    knob.label.setFont (juce::Font (juce::FontOptions (15.0f, juce::Font::bold)));
    knob.label.setColour (juce::Label::textColourId, kText);
    addAndMakeVisible (knob.label);

    knob.attachment = std::make_unique<SliderAttachment> (processor.apvts, paramId, knob.slider);
}

void RescateDeVozEditor::placeKnob (Knob& knob, juce::Rectangle<int> cell)
{
    knob.label.setBounds (cell.removeFromTop (22));
    knob.slider.setBounds (cell);
}

void RescateDeVozEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (kBackgroundTop, 0.0f, 0.0f, kBackgroundBottom, 0.0f, (float) getHeight(), false));
    g.fillAll();

    // Encabezado
    g.setColour (kText);
    g.setFont (juce::Font (juce::FontOptions (28.0f, juce::Font::bold)));
    g.drawText ("Rescate de Voz", 24, 14, 400, 34, juce::Justification::centredLeft);

    g.setColour (kMutedText);
    g.setFont (juce::Font (juce::FontOptions (14.0f)));
    g.drawText ("Repara y aclara voces saturadas o distorsionadas", 24, 46, 480, 20, juce::Justification::centredLeft);

    // Paneles
    const auto drawPanel = [&g] (juce::Rectangle<int> area, const juce::String& title, juce::Colour colour)
    {
        g.setColour (kPanel);
        g.fillRoundedRectangle (area.toFloat(), 10.0f);
        g.setColour (colour);
        g.setFont (juce::Font (juce::FontOptions (12.0f, juce::Font::bold)));
        g.drawText (title, area.getX() + 14, area.getY() + 8, 200, 16, juce::Justification::centredLeft);
    };

    drawPanel (repairArea, "REPARAR", kTeal);
    drawPanel (colorArea,  "COLOR",   kAmber);
    drawPanel (levelsArea, "NIVELES", kGrey);

    // Consejo al pie
    g.setColour (kMutedText);
    g.setFont (juce::Font (juce::FontOptions (12.5f)));
    g.drawText (juce::String::fromUTF8 ("Consejo: sube Reparar poco a poco hasta que la voz deje de sonar apretada; despu\xc3\xa9s ajusta Limpiar y Claridad."),
                24, getHeight() - 30, getWidth() - 48, 18, juce::Justification::centredLeft);
}

void RescateDeVozEditor::resized()
{
    auto area = getLocalBounds().reduced (16);
    area.removeFromTop (58); // encabezado
    area.removeFromBottom (30); // consejo

    // Fila 1: Reparar | Color
    auto row1 = area.removeFromTop (205);
    repairArea = row1.removeFromLeft ((int) (row1.getWidth() * 0.6f)).reduced (4, 0);
    colorArea  = row1.reduced (4, 0);

    {
        auto inner = repairArea.withTrimmedTop (24).reduced (6, 0);
        const int w = inner.getWidth() / 3;
        placeKnob (reparar,  inner.removeFromLeft (w));
        placeKnob (limpiar,  inner.removeFromLeft (w));
        placeKnob (claridad, inner);
    }
    {
        auto inner = colorArea.withTrimmedTop (24).reduced (6, 0);
        const int w = inner.getWidth() / 2;
        placeKnob (cuerpo, inner.removeFromLeft (w));
        placeKnob (saturacion, inner);
    }

    area.removeFromTop (10);

    // Fila 2: Niveles | controles
    auto row2 = area.removeFromTop (205);
    levelsArea = row2.removeFromLeft ((int) (row2.getWidth() * 0.6f)).reduced (4, 0);
    auto controls = row2.reduced (4, 0);

    {
        auto inner = levelsArea.withTrimmedTop (24).reduced (6, 0);
        const int w = inner.getWidth() / 3;
        placeKnob (entrada, inner.removeFromLeft (w));
        placeKnob (mezcla,  inner.removeFromLeft (w));
        placeKnob (salida,  inner);
    }

    {
        auto c = controls.reduced (16, 14);
        modoLabel.setBounds (c.removeFromTop (20));
        modoBox.setBounds (c.removeFromTop (30));
        c.removeFromTop (16);
        antiSiseoButton.setBounds (c.removeFromTop (28));
        c.removeFromTop (6);
        bypassButton.setBounds (c.removeFromTop (28));
    }
}
