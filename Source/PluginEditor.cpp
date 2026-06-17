#include "PluginEditor.h"

DuoSynthAudioProcessorEditor::Knob& DuoSynthAudioProcessorEditor::addKnob (const char* paramID, const juce::String& caption)
{
    auto* k = new Knob();
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
    k->slider.setLookAndFeel (&lnf);
    addAndMakeVisible (k->slider);

    k->label.setText (caption, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (juce::Font (12.0f));
    addAndMakeVisible (k->label);

    k->att = std::make_unique<SliderAtt> (proc.apvts, paramID, k->slider);
    knobs.add (k);
    return *k;
}

void DuoSynthAudioProcessorEditor::addCombo (const char* paramID, const juce::String& caption, const juce::StringArray& items)
{
    auto* c = new juce::ComboBox();
    c->addItemList (items, 1);
    addAndMakeVisible (c);
    combos.add (c);

    auto* lbl = new juce::Label();
    lbl->setText (caption, juce::dontSendNotification);
    lbl->setJustificationType (juce::Justification::centred);
    lbl->setFont (juce::Font (12.0f));
    addAndMakeVisible (lbl);
    comboLabels.add (lbl);

    comboAtts.add (new ComboAtt (proc.apvts, paramID, *c));
}

DuoSynthAudioProcessorEditor::DuoSynthAudioProcessorEditor (DuoSynthAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    // OSC1
    addCombo (ParamID::osc1Wave, "OSC1 Wave", Params::waveChoices());
    addKnob (ParamID::osc1Oct,   "Oct");
    addKnob (ParamID::osc1Semi,  "Semi");
    addKnob (ParamID::osc1Fine,  "Fine");
    addKnob (ParamID::osc1Level, "Level");
    // OSC2
    addCombo (ParamID::osc2Wave, "OSC2 Wave", Params::waveChoices());
    addKnob (ParamID::osc2Oct,   "Oct");
    addKnob (ParamID::osc2Semi,  "Semi");
    addKnob (ParamID::osc2Fine,  "Fine");
    addKnob (ParamID::osc2Level, "Level");
    // UNISON
    addKnob (ParamID::uniVoices, "Voices");
    addKnob (ParamID::uniDetune, "Detune");
    addKnob (ParamID::uniWidth,  "Width");
    // FILTER
    addKnob (ParamID::fltCutoff, "Cutoff");
    addKnob (ParamID::fltReso,   "Reso");
    addKnob (ParamID::fltDrive,  "Drive");
    addKnob (ParamID::fltEnvAmt, "Env Amt");
    // FILTER ENV
    addKnob (ParamID::fEnvA, "F.Atk");
    addKnob (ParamID::fEnvD, "F.Dec");
    addKnob (ParamID::fEnvS, "F.Sus");
    addKnob (ParamID::fEnvR, "F.Rel");
    // AMP ENV
    addKnob (ParamID::aEnvA, "A.Atk");
    addKnob (ParamID::aEnvD, "A.Dec");
    addKnob (ParamID::aEnvS, "A.Sus");
    addKnob (ParamID::aEnvR, "A.Rel");
    // MASTER
    addKnob (ParamID::masterGain, "Master");

    addAndMakeVisible (keyboard);

    setSize (820, 460);
}

DuoSynthAudioProcessorEditor::~DuoSynthAudioProcessorEditor()
{
    for (auto* k : knobs) k->slider.setLookAndFeel (nullptr);
}

void DuoSynthAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1b1e26));
    g.setColour (juce::Colours::white);
    g.setFont (juce::Font (18.0f, juce::Font::bold));
    g.drawText ("DuoSynth", 12, 8, 200, 24, juce::Justification::left);
}

void DuoSynthAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    area.removeFromTop (28); // title

    auto keyArea = area.removeFromBottom (80);
    keyboard.setBounds (keyArea);

    // Simple flow layout: fixed-size cells wrapping left-to-right.
    const int cellW = 76, cellH = 92;
    int x = area.getX(), y = area.getY();
    auto place = [&] (juce::Component& c, juce::Component& cap)
    {
        if (x + cellW > area.getRight()) { x = area.getX(); y += cellH; }
        cap.setBounds (x, y, cellW, 16);
        c.setBounds (x, y + 16, cellW, cellH - 32);
        x += cellW;
    };

    // Place combos at the start of their osc groups; knobs flow after.
    if (combos.size() > 0) { comboLabels[0]->setBounds (x, y, cellW, 16); combos[0]->setBounds (x, y + 20, cellW, 24); x += cellW; }
    for (int i = 0; i < 4; ++i) place (knobs[i]->slider, knobs[i]->label);   // osc1 oct/semi/fine/level
    if (combos.size() > 1) { comboLabels[1]->setBounds (x, y, cellW, 16); combos[1]->setBounds (x, y + 20, cellW, 24); x += cellW; }
    for (int i = 4; i < (int) knobs.size(); ++i) place (knobs[i]->slider, knobs[i]->label);
}
