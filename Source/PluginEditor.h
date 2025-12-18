/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
/**
*/
class Freq_HOASpatAudioProcessorEditor  : public juce::AudioProcessorEditor
{
public:
    Freq_HOASpatAudioProcessorEditor (Freq_HOASpatAudioProcessor&);
    ~Freq_HOASpatAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // This reference is provided as a quick way for your editor to
    // access the processor object that created it.
    Freq_HOASpatAudioProcessor& audioProcessor;

  using APVTS = juce::AudioProcessorValueTreeState;
  using SliderAttachment = APVTS::SliderAttachment;
  using ComboBoxAttachment = APVTS::ComboBoxAttachment;
  using ButtonAttachment = APVTS::ButtonAttachment;

  juce::Label title;

  juce::Label orderLabel;
  juce::ComboBox order;
  std::unique_ptr<ComboBoxAttachment> orderAttachment;

  juce::Label bandsLabel;
  juce::Slider bands;
  std::unique_ptr<SliderAttachment> bandsAttachment;

  juce::Label bandBiasLabel;
  juce::Slider bandBias;
  std::unique_ptr<SliderAttachment> bandBiasAttachment;

  juce::Label posModRateLabel;
  juce::Slider posModRate;
  std::unique_ptr<SliderAttachment> posModRateAttachment;

  juce::Label posModDepthLabel;
  juce::Slider posModDepth;
  std::unique_ptr<SliderAttachment> posModDepthAttachment;

  juce::Label horizLabel;
  juce::Slider horiz;
  std::unique_ptr<SliderAttachment> horizAttachment;

  juce::Label sphereLabel;
  juce::Slider sphere;
  std::unique_ptr<SliderAttachment> sphereAttachment;

  juce::Label decorLabel;
  juce::Slider decor;
  std::unique_ptr<SliderAttachment> decorAttachment;

  juce::Label bandDelayLabel;
  juce::Slider bandDelay;
  std::unique_ptr<SliderAttachment> bandDelayAttachment;

  juce::TextButton rerandomizeDelays;
  juce::TextButton rerandomizePositions;

  juce::ToggleButton clouds;
  juce::ToggleButton cloudsTimeVar;
  std::unique_ptr<ButtonAttachment> cloudsAttachment;
  std::unique_ptr<ButtonAttachment> cloudsTimeVarAttachment;

  juce::Label cloudTrimLabel;
  juce::Slider cloudTrim;
  std::unique_ptr<SliderAttachment> cloudTrimAttachment;

  juce::Label trimLabel;
  juce::Slider trim;
  std::unique_ptr<SliderAttachment> trimAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Freq_HOASpatAudioProcessorEditor)
};
