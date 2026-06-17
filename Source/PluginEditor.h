#pragma once
#include "PluginProcessor.h"

class KnobLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KnobLookAndFeel()
    {
        setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                           float pos, float startAngle, float endAngle,
                           juce::Slider&) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        auto centre = bounds.getCentre();
        auto angle = startAngle + pos * (endAngle - startAngle);

        g.setColour (juce::Colour (0xff2b2f3a));
        g.fillEllipse (bounds);
        g.setColour (juce::Colour (0xff00d1b2));
        juce::Path arc;
        arc.addCentredArc (centre.x, centre.y, radius - 3.0f, radius - 3.0f, 0.0f, startAngle, angle, true);
        g.strokePath (arc, juce::PathStrokeType (3.0f));

        juce::Path pointer;
        pointer.addRectangle (-1.5f, -radius + 4.0f, 3.0f, radius * 0.5f);
        g.setColour (juce::Colours::white);
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
    }
};

class DuoSynthAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit DuoSynthAudioProcessorEditor (DuoSynthAudioProcessor&);
    ~DuoSynthAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    struct Knob
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<SliderAtt> att;
    };

    // Build a rotary knob bound to paramID with a caption.
    Knob& addKnob (const char* paramID, const juce::String& caption);
    void addCombo (const char* paramID, const juce::String& caption, const juce::StringArray& items);

    DuoSynthAudioProcessor& proc;
    KnobLookAndFeel lnf;

    juce::OwnedArray<Knob> knobs;
    juce::OwnedArray<juce::ComboBox> combos;
    juce::OwnedArray<juce::Label> comboLabels;
    juce::OwnedArray<ComboAtt> comboAtts;

    juce::MidiKeyboardComponent keyboard { proc.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DuoSynthAudioProcessorEditor)
};
