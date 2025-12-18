/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
Freq_HOASpatAudioProcessorEditor::Freq_HOASpatAudioProcessorEditor (Freq_HOASpatAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
  title.setText ("Freq HOASpat", juce::dontSendNotification);
  title.setJustificationType (juce::Justification::centredLeft);
  title.setFont (juce::FontOptions (18.0f));
  addAndMakeVisible (title);

  orderLabel.setText ("Order", juce::dontSendNotification);
  addAndMakeVisible (orderLabel);
  order.addItemList (juce::StringArray { "1st (4ch)", "2nd (9ch)", "3rd (16ch)" }, 1);
  addAndMakeVisible (order);
  orderAttachment = std::make_unique<ComboBoxAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramOrder, order);

  bandsLabel.setText ("Bands (4-48)", juce::dontSendNotification);
  addAndMakeVisible (bandsLabel);
  bands.setSliderStyle (juce::Slider::LinearHorizontal);
  bands.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  bands.setRange (Freq_HOASpatAudioProcessor::kMinBands, Freq_HOASpatAudioProcessor::kMaxBands, 1.0);
  addAndMakeVisible (bands);
  bandsAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramBands, bands);

  bandBiasLabel.setText ("Band Distribution Bias", juce::dontSendNotification);
  addAndMakeVisible (bandBiasLabel);
  bandBias.setSliderStyle (juce::Slider::LinearHorizontal);
  bandBias.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (bandBias);
  bandBiasAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramBandDistributionBias, bandBias);

  posModRateLabel.setText ("Position Mod Rate (Hz)", juce::dontSendNotification);
  addAndMakeVisible (posModRateLabel);
  posModRate.setSliderStyle (juce::Slider::LinearHorizontal);
  posModRate.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (posModRate);
  posModRateAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramPosModRateHz, posModRate);

  posModDepthLabel.setText ("Position Mod Depth (deg)", juce::dontSendNotification);
  addAndMakeVisible (posModDepthLabel);
  posModDepth.setSliderStyle (juce::Slider::LinearHorizontal);
  posModDepth.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (posModDepth);
  posModDepthAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramPosModDepthDeg, posModDepth);

  horizLabel.setText ("Horizontal Spread", juce::dontSendNotification);
  addAndMakeVisible (horizLabel);
  horiz.setSliderStyle (juce::Slider::LinearHorizontal);
  horiz.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (horiz);
  horizAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramHorizSpread, horiz);

  sphereLabel.setText ("Sphere Spread", juce::dontSendNotification);
  addAndMakeVisible (sphereLabel);
  sphere.setSliderStyle (juce::Slider::LinearHorizontal);
  sphere.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (sphere);
  sphereAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramSphereSpread, sphere);

  decorLabel.setText ("Decorrelation", juce::dontSendNotification);
  addAndMakeVisible (decorLabel);
  decor.setSliderStyle (juce::Slider::LinearHorizontal);
  decor.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (decor);
  decorAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramDecorrelation, decor);

  bandDelayLabel.setText ("Band Delay Spread (ms)", juce::dontSendNotification);
  addAndMakeVisible (bandDelayLabel);
  bandDelay.setSliderStyle (juce::Slider::LinearHorizontal);
  bandDelay.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (bandDelay);
  bandDelayAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramBandDelayMs, bandDelay);

  rerandomizeDelays.setButtonText ("Re-randomize delays");
  rerandomizeDelays.onClick = [this]
  {
    audioProcessor.randomiseBandDelays();
  };
  addAndMakeVisible (rerandomizeDelays);

  rerandomizePositions.setButtonText ("Re-randomize positions");
  rerandomizePositions.onClick = [this]
  {
    audioProcessor.randomiseBandPositions();
  };
  addAndMakeVisible (rerandomizePositions);

  clouds.setButtonText ("Clouds (on/off)");
  addAndMakeVisible (clouds);
  cloudsAttachment = std::make_unique<ButtonAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramCloudsEnabled, clouds);

  cloudsTimeVar.setButtonText ("Cloud motion (time variance)");
  addAndMakeVisible (cloudsTimeVar);
  cloudsTimeVarAttachment = std::make_unique<ButtonAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramCloudsTimeVarianceEnabled, cloudsTimeVar);

  cloudTrimLabel.setText ("Cloud Trim (dB)", juce::dontSendNotification);
  addAndMakeVisible (cloudTrimLabel);
  cloudTrim.setSliderStyle (juce::Slider::LinearHorizontal);
  cloudTrim.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (cloudTrim);
  cloudTrimAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramCloudTrimDb, cloudTrim);

  trimLabel.setText ("Output Trim (dB)", juce::dontSendNotification);
  addAndMakeVisible (trimLabel);
  trim.setSliderStyle (juce::Slider::LinearHorizontal);
  trim.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 18);
  addAndMakeVisible (trim);
  trimAttachment = std::make_unique<SliderAttachment> (audioProcessor.getAPVTS(), Freq_HOASpatAudioProcessor::paramOutputTrimDb, trim);

  setSize (520, 488);
}

Freq_HOASpatAudioProcessorEditor::~Freq_HOASpatAudioProcessorEditor()
{
}

//==============================================================================
void Freq_HOASpatAudioProcessorEditor::paint (juce::Graphics& g)
{
    // (Our component is opaque, so we must completely fill the background with a solid colour)
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
}

void Freq_HOASpatAudioProcessorEditor::resized()
{
  auto r = getLocalBounds().reduced (12);

  title.setBounds (r.removeFromTop (26));
  r.removeFromTop (10);

  auto row = [&r] (int h)
  {
    auto line = r.removeFromTop (h);
    r.removeFromTop (8);
    return line;
  };

  auto line1 = row (24);
  orderLabel.setBounds (line1.removeFromLeft (140));
  order.setBounds (line1);

  auto line2 = row (24);
  bandsLabel.setBounds (line2.removeFromLeft (140));
  bands.setBounds (line2);

  auto line2b = row (24);
  bandBiasLabel.setBounds (line2b.removeFromLeft (140));
  bandBias.setBounds (line2b);

  auto line2c = row (24);
  posModRateLabel.setBounds (line2c.removeFromLeft (140));
  posModRate.setBounds (line2c);

  auto line2d = row (24);
  posModDepthLabel.setBounds (line2d.removeFromLeft (140));
  posModDepth.setBounds (line2d);

  auto line3 = row (24);
  horizLabel.setBounds (line3.removeFromLeft (140));
  horiz.setBounds (line3);

  auto line4 = row (24);
  sphereLabel.setBounds (line4.removeFromLeft (140));
  sphere.setBounds (line4);

  auto line5 = row (24);
  decorLabel.setBounds (line5.removeFromLeft (140));
  decor.setBounds (line5);

  auto line5a = row (24);
  bandDelayLabel.setBounds (line5a.removeFromLeft (140));
  bandDelay.setBounds (line5a);

  auto line5b = row (24);
  auto leftTog = line5b.removeFromLeft ((line5b.getWidth() / 2) - 6);
  auto rightTog = line5b;
  leftTog.removeFromRight (6);
  clouds.setBounds (leftTog);
  cloudsTimeVar.setBounds (rightTog);

  auto line5c = row (24);
  cloudTrimLabel.setBounds (line5c.removeFromLeft (140));
  cloudTrim.setBounds (line5c);

  auto line6 = row (24);
  trimLabel.setBounds (line6.removeFromLeft (140));
  trim.setBounds (line6);

  // Bottom row: re-randomize buttons
  auto line7 = row (48);
  auto left = line7.removeFromLeft ((line7.getWidth() / 2) - 4);
  auto right = line7;
  left.removeFromRight (4);
  rerandomizeDelays.setBounds (left);
  rerandomizePositions.setBounds (right);
}
