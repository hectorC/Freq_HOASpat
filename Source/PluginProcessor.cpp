/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
Freq_HOASpatAudioProcessor::Freq_HOASpatAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                                             .withOutput ("Output", juce::AudioChannelSet::discreteChannels (kMaxHoaChannels), true)
                     #endif
                       )
#endif
        , apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

Freq_HOASpatAudioProcessor::~Freq_HOASpatAudioProcessor()
{
}

//==============================================================================
const juce::String Freq_HOASpatAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool Freq_HOASpatAudioProcessor::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool Freq_HOASpatAudioProcessor::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool Freq_HOASpatAudioProcessor::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double Freq_HOASpatAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int Freq_HOASpatAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int Freq_HOASpatAudioProcessor::getCurrentProgram()
{
    return 0;
}

void Freq_HOASpatAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String Freq_HOASpatAudioProcessor::getProgramName (int index)
{
    return {};
}

void Freq_HOASpatAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void Freq_HOASpatAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    currentBlockSize = samplesPerBlock;

    inputScratch.setSize (2, samplesPerBlock, false, false, true);
    splitScratch.setSize (kMaxBands * 2, samplesPerBlock, false, false, true);
    delayedSplitScratch.setSize (kMaxBands * 2, samplesPerBlock, false, false, true);

    // Per-band delay lines (used for inter-band decorrelation).
    constexpr float maxBandDelayMs = 2000.0f;
    const int maxBandDelaySamples = (int) std::ceil (maxBandDelayMs * (float) sampleRate / 1000.0f);
    bandDelayLines.resize ((size_t) (kMaxBands * 2));
    for (auto& dl : bandDelayLines)
    {
        dl.prepare (maxBandDelaySamples);
        dl.reset();
    }

    splitter.prepare (sampleRate);
    splitter.setBands (lastNumBands);

    // Seeded so band/cloud positions are deterministic but re-randomizable.
    juce::Random rng ((juce::int64) (0x5eeda11u ^ positionSeed.load()));
    for (int b = 0; b < kMaxBands; ++b)
    {
        bandPositionPhaseOffsets[(size_t) b] = rng.nextFloat() * juce::MathConstants<float>::twoPi;
        for (int s = 0; s < kCloudSize; ++s)
        {
            cloudAlphaUnit[(size_t) b][(size_t) s] = rng.nextFloat();
            cloudBeta[(size_t) b][(size_t) s] = rng.nextFloat() * juce::MathConstants<float>::twoPi;

            decorrelators[(size_t) b][(size_t) s].prepare (sampleRate);

            const int baseDelay = 8 + (int) rng.nextInt (80);
            const float depth = 1.0f + rng.nextFloat() * 4.0f;
            const float lfoHz = 0.05f + rng.nextFloat() * 0.35f;
            const float apA1 = 0.2f + rng.nextFloat() * 0.6f;
            const float apA2 = 0.2f + rng.nextFloat() * 0.6f;
            decorrelators[(size_t) b][(size_t) s].configure (baseDelay, depth, lfoHz, apA1, apA2);
        }
    }

    lastHorizSpread = -1.0f;
    lastSphereSpread = -1.0f;
    lastDecorrelation = -1.0f;
    lastBandDelayMs = -1.0f;
    lastPositionSeed = ~positionSeed.load();
        lastBandDistributionBias = -1.0f;
    positionModPhase = 0.0;
    updateDSPFromParametersIfNeeded();
}

void Freq_HOASpatAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool Freq_HOASpatAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
        return false;

    const int outChans = out.size();
    if (! (outChans == 4 || outChans == 9 || outChans == 16))
        return false;

    // Require discrete output (native HOA channels only).
    if (out != juce::AudioChannelSet::discreteChannels (outChans))
        return false;

    return true;
  #endif
}
#endif

void Freq_HOASpatAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    juce::ignoreUnused (midiMessages);
    updateDSPFromParametersIfNeeded();

    const int numSamples = buffer.getNumSamples();
    const int numInputChans = juce::jmin (2, getTotalNumInputChannels());

    // Copy input aside before clearing output.
    inputScratch.clear();
    for (int ch = 0; ch < numInputChans; ++ch)
        inputScratch.copyFrom (ch, 0, buffer, ch, 0, numSamples);

    buffer.clear();

    splitter.process (inputScratch, numInputChans, splitScratch);

    // Apply per-band delays into delayedSplitScratch.
    delayedSplitScratch.clear();
    const int numBands = splitter.getNumBands();
    for (int b = 0; b < numBands; ++b)
    {
        for (int ch = 0; ch < numInputChans; ++ch)
        {
            const int idx = b * 2 + ch;
            jassert (idx < (int) bandDelayLines.size());
            const float* inPtr = splitScratch.getReadPointer (idx);
            float* outPtr = delayedSplitScratch.getWritePointer (idx);
            bandDelayLines[(size_t) idx].processBlock (inPtr, outPtr, numSamples);
        }
    }

    const float decorAmount = apvts.getRawParameterValue (paramDecorrelation)->load();
    const float dryAmount = 1.0f - decorAmount;
    const bool cloudsEnabled = apvts.getRawParameterValue (paramCloudsEnabled)->load() >= 0.5f;
    const float posModRateHz = apvts.getRawParameterValue (paramPosModRateHz)->load();
    const float posModDepthDeg = apvts.getRawParameterValue (paramPosModDepthDeg)->load();
    const float outputTrimDb = apvts.getRawParameterValue (paramOutputTrimDb)->load();
    const float outputGain = juce::Decibels::decibelsToGain (outputTrimDb);
    const float cloudTrimDb = apvts.getRawParameterValue (paramCloudTrimDb)->load();
    const float cloudGain = juce::Decibels::decibelsToGain (cloudTrimDb);

    // Weaker normalization so level doesn't drop as quickly with more bands.
    // Clouds are additionally normalised per-band so they don't just sound louder.
    const float perBandScale = 1.0f / std::pow ((float) juce::jmax (1, numBands), 0.25f);
    const float perCloudSourceScale = perBandScale / std::sqrt ((float) kCloudSize);

    const bool posModEnabled = (posModRateHz > 0.0001f && posModDepthDeg > 0.0001f);
    if (posModEnabled)
        updateModulatedDirectionsAndWeights (numBands, numSamples);

    const auto& centerW = (posModEnabled ? shCenterMod : shCenter);
    const auto& centerWL = (posModEnabled ? shCenterLMod : shCenterL);
    const auto& centerWR = (posModEnabled ? shCenterRMod : shCenterR);
    const auto& cloudW = (posModEnabled ? shWeightsMod : shWeights);
    const auto& cloudWL = (posModEnabled ? shWeightsLMod : shWeightsL);
    const auto& cloudWR = (posModEnabled ? shWeightsRMod : shWeightsR);

    float* outPtrs[kMaxHoaChannels]{};
    for (int ch = 0; ch < effectiveHoaChannels; ++ch)
        outPtrs[ch] = buffer.getWritePointer (ch);

    for (int b = 0; b < numBands; ++b)
    {
        const float* bandL = delayedSplitScratch.getReadPointer (b * 2);
        const float* bandR = (numInputChans > 1) ? delayedSplitScratch.getReadPointer (b * 2 + 1) : nullptr;

        if (! cloudsEnabled)
        {
            const auto& weights = (numInputChans > 1 ? centerW[(size_t) b] : centerW[(size_t) b]);
            const auto& weightsL = centerWL[(size_t) b];
            const auto& weightsR = centerWR[(size_t) b];

            auto& dec = decorrelators[(size_t) b][0];

            for (int n = 0; n < numSamples; ++n)
            {
                const float inL = bandL[n];
                const float inR = (bandR != nullptr ? bandR[n] : inL);

                // Use mid as the point source signal (preserves mono compatibility).
                const float mid = 0.5f * (inL + inR);
                const float inScaled = mid * perBandScale;

                const float decOut = dec.process (inScaled);
                const float src = (dryAmount * inScaled + decorAmount * decOut) * outputGain;

                if (numInputChans > 1)
                {
                    // Preserve stereo a bit by encoding mid with a tiny L/R azimuth offset.
                    // (This avoids recomputing SH per-sample.)
                    for (int ch = 0; ch < effectiveHoaChannels; ++ch)
                        outPtrs[ch][n] += src * 0.5f * (weightsL[(size_t) ch] + weightsR[(size_t) ch]);
                }
                else
                {
                    for (int ch = 0; ch < effectiveHoaChannels; ++ch)
                        outPtrs[ch][n] += src * weights[(size_t) ch];
                }
            }

            continue;
        }

        // Clouds mode: keep a dry point at band center, and distribute only the decorrelated
        // component across the cloud directions. This avoids duplicating the dry signal across
        // many sources (which mainly reads as louder, not wider).
        {
            const auto& weights = (numInputChans > 1 ? centerW[(size_t) b] : centerW[(size_t) b]);
            const auto& weightsL = centerWL[(size_t) b];
            const auto& weightsR = centerWR[(size_t) b];

            for (int n = 0; n < numSamples; ++n)
            {
                const float inL = bandL[n];
                const float inR = (bandR != nullptr ? bandR[n] : inL);
                const float mid = 0.5f * (inL + inR);
                const float inScaled = mid * perBandScale;

                const float src = (dryAmount * inScaled) * outputGain;

                if (numInputChans > 1)
                {
                    for (int ch = 0; ch < effectiveHoaChannels; ++ch)
                        outPtrs[ch][n] += src * 0.5f * (weightsL[(size_t) ch] + weightsR[(size_t) ch]);
                }
                else
                {
                    for (int ch = 0; ch < effectiveHoaChannels; ++ch)
                        outPtrs[ch][n] += src * weights[(size_t) ch];
                }
            }
        }

        for (int s = 0; s < kCloudSize; ++s)
        {
            const bool useLeft = (s % 2 == 0);
            const auto& weights = (numInputChans > 1 ? (useLeft ? cloudWL[(size_t) b][(size_t) s]
                                            : cloudWR[(size_t) b][(size_t) s])
                                        : cloudW[(size_t) b][(size_t) s]);

            auto& dec = decorrelators[(size_t) b][(size_t) s];

            for (int n = 0; n < numSamples; ++n)
            {
                // Use mid here so Clouds doesn't accidentally amplify stereo side content
                // (which can happen if we feed raw L/R into multiple uncorrelated decorrelators).
                const float inRaw = (numInputChans > 1 ? (0.5f * (bandL[n] + bandR[n])) : bandL[n]);
                const float inScaled = inRaw * perCloudSourceScale;

                const float decOut = dec.process (inScaled);
                const float src = (decorAmount * decOut) * outputGain * cloudGain;

                for (int ch = 0; ch < effectiveHoaChannels; ++ch)
                    outPtrs[ch][n] += src * weights[(size_t) ch];
            }
        }
    }
}

//==============================================================================
bool Freq_HOASpatAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* Freq_HOASpatAudioProcessor::createEditor()
{
    return new Freq_HOASpatAudioProcessorEditor (*this);
}

//==============================================================================
void Freq_HOASpatAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Persist non-parameter state alongside parameters.
    apvts.state.setProperty ("delaySeed", (juce::int64) delaySeed.load(), nullptr);
    apvts.state.setProperty ("positionSeed", (juce::int64) positionSeed.load(), nullptr);

    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void Freq_HOASpatAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xmlState = getXmlFromBinary (data, sizeInBytes))
        if (xmlState->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xmlState));

    // Restore non-parameter state (if present).
    if (apvts.state.hasProperty ("delaySeed"))
        delaySeed.store ((uint32_t) (juce::int64) apvts.state.getProperty ("delaySeed"));

    if (apvts.state.hasProperty ("positionSeed"))
        positionSeed.store ((uint32_t) (juce::int64) apvts.state.getProperty ("positionSeed"));

    lastHorizSpread = -1.0f;
    lastSphereSpread = -1.0f;
    lastBandDistributionBias = -1.0f;
    lastDecorrelation = -1.0f;
    lastCloudsEnabled = ! lastCloudsEnabled;
    lastBandDelayMs = -1.0f;
    lastDelaySeed = ~delaySeed.load();
    lastPositionSeed = ~positionSeed.load();
}

void Freq_HOASpatAudioProcessor::randomiseBandDelays()
{
    delaySeed.fetch_add (1u);
}

void Freq_HOASpatAudioProcessor::randomiseBandPositions()
{
    positionSeed.fetch_add (1u);
}

juce::AudioProcessorValueTreeState::ParameterLayout Freq_HOASpatAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        paramOrder,
        "Order",
        juce::StringArray { "1st", "2nd", "3rd" },
        2));

    params.push_back (std::make_unique<juce::AudioParameterInt> (
        paramBands,
        "Bands",
        kMinBands,
        kMaxBands,
        8));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramBandDistributionBias,
        "Band Distribution Bias",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0f, 1.0f),
        0.5f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramPosModRateHz,
        "Position Mod Rate (Hz)",
        juce::NormalisableRange<float> (0.0f, 2.0f, 0.001f, 1.0f),
        0.25f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramPosModDepthDeg,
        "Position Mod Depth (deg)",
        juce::NormalisableRange<float> (0.0f, 90.0f, 0.01f, 1.0f),
        0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramHorizSpread,
        "Horizontal Spread",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0f, 1.0f),
        1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramSphereSpread,
        "Sphere Spread",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0f, 1.0f),
        0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramDecorrelation,
        "Decorrelation",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.0f, 1.0f),
        0.65f));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        paramCloudsEnabled,
        "Clouds",
        true));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        paramCloudsTimeVarianceEnabled,
        "Cloud Time Variance",
        true));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramCloudTrimDb,
        "Cloud Trim",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.01f, 1.0f),
        0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramBandDelayMs,
        "Band Delay Spread (ms)",
        juce::NormalisableRange<float> (0.0f, 2000.0f, 0.1f, 1.0f),
        0.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        paramOutputTrimDb,
        "Output Trim",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f, 1.0f),
        0.0f));

    return { params.begin(), params.end() };
}

void Freq_HOASpatAudioProcessor::updateDSPFromParametersIfNeeded()
{
    const int requestedBands = (int) apvts.getRawParameterValue (paramBands)->load();
    const float bandDistributionBias = apvts.getRawParameterValue (paramBandDistributionBias)->load();
    const float horizSpread = apvts.getRawParameterValue (paramHorizSpread)->load();
    const float sphereSpread = apvts.getRawParameterValue (paramSphereSpread)->load();
    const float decor = apvts.getRawParameterValue (paramDecorrelation)->load();
    const bool cloudsEnabled = apvts.getRawParameterValue (paramCloudsEnabled)->load() >= 0.5f;
    const bool cloudsTimeVarEnabled = apvts.getRawParameterValue (paramCloudsTimeVarianceEnabled)->load() >= 0.5f;
    const float bandDelayMs = apvts.getRawParameterValue (paramBandDelayMs)->load();
    const uint32_t seed = delaySeed.load();
    const uint32_t posSeed = positionSeed.load();

    const int outputChans = getTotalNumOutputChannels();
    const int maxOrderFromBus = (outputChans == 16 ? 3 : (outputChans == 9 ? 2 : 1));
    const int requestedOrder = (int) apvts.getRawParameterValue (paramOrder)->load() + 1;
    const int newEffectiveOrder = juce::jlimit (1, maxOrderFromBus, requestedOrder);
    const int newEffectiveHoaChans = (newEffectiveOrder + 1) * (newEffectiveOrder + 1);

    bool needsDirectionRecalc = false;

    const bool bandsChanged = (requestedBands != lastNumBands);
    if (bandsChanged)
    {
        lastNumBands = requestedBands;
        splitter.setBands (lastNumBands);
        needsDirectionRecalc = true;
    }

    if (bandDistributionBias != lastBandDistributionBias)
    {
        lastBandDistributionBias = bandDistributionBias;
        splitter.setBandDistributionBias (bandDistributionBias);
        // No need to recompute directions, just the crossover frequencies.
    }

    if (newEffectiveOrder != effectiveOrder || newEffectiveHoaChans != effectiveHoaChannels)
    {
        effectiveOrder = newEffectiveOrder;
        effectiveHoaChannels = newEffectiveHoaChans;
        needsDirectionRecalc = true;
    }

    if (horizSpread != lastHorizSpread || sphereSpread != lastSphereSpread)
    {
        lastHorizSpread = horizSpread;
        lastSphereSpread = sphereSpread;
        needsDirectionRecalc = true;
    }

    const bool cloudsTimeVarChanged = (cloudsTimeVarEnabled != lastCloudsTimeVarianceEnabled);
    if (decor != lastDecorrelation || cloudsTimeVarChanged)
    {
        lastDecorrelation = decor;
        lastCloudsTimeVarianceEnabled = cloudsTimeVarEnabled;

        // Scale decorrelator depth with the user parameter.
        juce::Random rng (0xDEC0DEu);
        for (int b = 0; b < kMaxBands; ++b)
        {
            const float bandScale = juce::jmap ((float) b / (float) (kMaxBands - 1), 0.4f, 1.0f);
            for (int s = 0; s < kCloudSize; ++s)
            {
                const int baseDelay = 6 + (int) rng.nextInt (90);
                float depth = (0.2f + 10.0f * decor) * bandScale;

                // Optional A/B: remove time variance for the cloud sources.
                // When Clouds is enabled, sources are indices [0..kCloudSize-1].
                // When Clouds is disabled, only index 0 is used (keep its motion unchanged).
                if (cloudsEnabled && ! cloudsTimeVarEnabled)
                    depth = 0.0f;

                const float lfoHz = 0.05f + rng.nextFloat() * 0.35f;
                const float apA1 = 0.2f + rng.nextFloat() * 0.6f;
                const float apA2 = 0.2f + rng.nextFloat() * 0.6f;
                decorrelators[(size_t) b][(size_t) s].configure (baseDelay, depth, lfoHz, apA1, apA2);
            }
        }

        needsDirectionRecalc = true; // cloud radius depends on decor
    }

    if (cloudsEnabled != lastCloudsEnabled)
    {
        lastCloudsEnabled = cloudsEnabled;
        // Doesn't change weights/directions, but it changes scaling and which weights we use.

        // Force a decorrelator reconfigure on next call so the cloud time-variance toggle
        // is applied consistently when entering/leaving Clouds mode.
        lastDecorrelation = -1.0f;
    }

    // Re-randomize per-band position assignment and cloud offsets.
    if (posSeed != lastPositionSeed)
    {
        lastPositionSeed = posSeed;
        juce::Random rng ((juce::int64) (0x5eeda11u ^ posSeed));
        for (int b = 0; b < kMaxBands; ++b)
        {
            bandPositionPhaseOffsets[(size_t) b] = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            for (int s = 0; s < kCloudSize; ++s)
            {
                cloudAlphaUnit[(size_t) b][(size_t) s] = rng.nextFloat();
                cloudBeta[(size_t) b][(size_t) s] = rng.nextFloat() * juce::MathConstants<float>::twoPi;
            }
        }

        needsDirectionRecalc = true;
    }

    // Inter-band decorrelation via static per-band delays.
    if (bandsChanged || bandDelayMs != lastBandDelayMs || seed != lastDelaySeed)
    {
        lastBandDelayMs = bandDelayMs;
        lastDelaySeed = seed;
        if (! bandDelayLines.empty() && currentSampleRate > 0.0)
        {
            auto hash01 = [] (uint32_t x)
            {
                // Deterministic integer hash -> [0, 1).
                x ^= x >> 16;
                x *= 0x7feb352du;
                x ^= x >> 15;
                x *= 0x846ca68bu;
                x ^= x >> 16;
                return (float) (x & 0x00ffffffu) / (float) 0x01000000u;
            };

            for (int b = 0; b < kMaxBands; ++b)
            {
                const float u = hash01 (seed ^ (uint32_t) (0xBADC0FFEu + (uint32_t) b * 2654435761u));
                const float ms = bandDelayMs * u;
                const int delaySamps = (int) std::round (ms * (float) currentSampleRate / 1000.0f);

                for (int ch = 0; ch < 2; ++ch)
                {
                    const int idx = b * 2 + ch;
                    if (idx < (int) bandDelayLines.size())
                        bandDelayLines[(size_t) idx].setDelaySamples (delaySamps);
                }
            }
        }
    }

    if (needsDirectionRecalc)
        computeBandAndCloudDirections();
}

void Freq_HOASpatAudioProcessor::computeBandAndCloudDirections()
{
    const int numBands = splitter.getNumBands();
    const float horiz = lastHorizSpread;
    const float sphere = lastSphereSpread;
    const float decor = lastDecorrelation;

    // Deterministic per-instance randomization of band positions.
    std::vector<int> perm;
    perm.resize ((size_t) juce::jmax (0, numBands));
    for (int i = 0; i < numBands; ++i)
        perm[(size_t) i] = i;

    {
        juce::Random rng ((juce::int64) (0xC001D00Du ^ positionSeed.load()));
        for (int i = numBands - 1; i > 0; --i)
        {
            const int j = (int) rng.nextInt (i + 1);
            std::swap (perm[(size_t) i], perm[(size_t) j]);
        }
    }

    const float span = horiz * juce::MathConstants<float>::twoPi;
    const float step = (numBands > 0) ? (span / (float) numBands) : 0.0f;
    const float start = -0.5f * span;

    const float maxCloudAngle = (juce::MathConstants<float>::pi / 3.5f); // ~51deg
    const float cloudAngle = juce::jlimit (0.0f, maxCloudAngle, decor * maxCloudAngle);

    const float stereoOffsetRad = horiz * (juce::MathConstants<float>::pi / 6.0f); // up to 30deg

    const float goldenAngle = juce::MathConstants<float>::pi * (3.0f - std::sqrt (5.0f));

    for (int b = 0; b < numBands; ++b)
    {
        const int p = perm[(size_t) b];
        // Horizontal direction
        const float azH = (span <= 1.0e-5f) ? 0.0f : (start + ((float) p + 0.5f) * step);
        const Vec3 dH = azElToVec (azH, 0.0f);

        // Full-sphere (Fibonacci)
        const float i = (float) p + 0.5f;
        const float z = 1.0f - 2.0f * i / (float) numBands;
        const float r = std::sqrt (juce::jmax (0.0f, 1.0f - z * z));
        const float phi = goldenAngle * i;
        const Vec3 dS { r * std::cos (phi), r * std::sin (phi), z };

        const Vec3 center = normalise (Vec3 { dH.x * (1.0f - sphere) + dS.x * sphere,
                                             dH.y * (1.0f - sphere) + dS.y * sphere,
                                             dH.z * (1.0f - sphere) + dS.z * sphere });

        bandCenterDirections[(size_t) b] = center;
        {
            float azC = 0.0f, elC = 0.0f;
            vecToAzEl (center, azC, elC);
            computeRealSH_AcnSn3d (effectiveOrder, azC, elC, shCenter[(size_t) b]);
            computeRealSH_AcnSn3d (effectiveOrder, azC - stereoOffsetRad, elC, shCenterL[(size_t) b]);
            computeRealSH_AcnSn3d (effectiveOrder, azC + stereoOffsetRad, elC, shCenterR[(size_t) b]);
        }

        // Orthonormal basis around center
        Vec3 ref { 0.0f, 0.0f, 1.0f };
        if (std::abs (dot (center, ref)) > 0.9f)
            ref = Vec3 { 0.0f, 1.0f, 0.0f };

        Vec3 e1 = normalise (cross (ref, center));
        Vec3 e2 = normalise (cross (center, e1));

        for (int s = 0; s < kCloudSize; ++s)
        {
            const float alpha = cloudAlphaUnit[(size_t) b][(size_t) s] * cloudAngle;
            const float beta = cloudBeta[(size_t) b][(size_t) s];
            const float ca = std::cos (alpha);
            const float sa = std::sin (alpha);

            const Vec3 dir = normalise (Vec3 {
                center.x * ca + (e1.x * std::cos (beta) + e2.x * std::sin (beta)) * sa,
                center.y * ca + (e1.y * std::cos (beta) + e2.y * std::sin (beta)) * sa,
                center.z * ca + (e1.z * std::cos (beta) + e2.z * std::sin (beta)) * sa
            });

            sourceDirections[(size_t) b][(size_t) s] = dir;

            float az = 0.0f, el = 0.0f;
            vecToAzEl (dir, az, el);
            computeRealSH_AcnSn3d (effectiveOrder, az, el, shWeights[(size_t) b][(size_t) s]);

            computeRealSH_AcnSn3d (effectiveOrder, az - stereoOffsetRad, el, shWeightsL[(size_t) b][(size_t) s]);
            computeRealSH_AcnSn3d (effectiveOrder, az + stereoOffsetRad, el, shWeightsR[(size_t) b][(size_t) s]);
        }
    }

    for (int b = numBands; b < kMaxBands; ++b)
        for (int s = 0; s < kCloudSize; ++s)
            sourceDirections[(size_t) b][(size_t) s] = Vec3 { 1.0f, 0.0f, 0.0f };

    for (int b = numBands; b < kMaxBands; ++b)
    {
        bandCenterDirections[(size_t) b] = Vec3 { 1.0f, 0.0f, 0.0f };
        shCenter[(size_t) b].fill (0.0f);
        shCenterL[(size_t) b].fill (0.0f);
        shCenterR[(size_t) b].fill (0.0f);
    }
}

void Freq_HOASpatAudioProcessor::updateModulatedDirectionsAndWeights (int numBands, int numSamples)
{
    // Reads the current modulation parameters directly (audio-thread safe).
    const float rateHz = apvts.getRawParameterValue (paramPosModRateHz)->load();
    const float depthDeg = apvts.getRawParameterValue (paramPosModDepthDeg)->load();
    const float depthRad = juce::jlimit (0.0f, 89.9f, depthDeg) * juce::MathConstants<float>::pi / 180.0f;

    if (currentSampleRate <= 0.0 || rateHz <= 0.0f || depthRad <= 0.0f)
        return;

    // Advance global phase once per block.
    const double phaseInc = juce::MathConstants<double>::twoPi * (double) rateHz * (double) numSamples / currentSampleRate;
    positionModPhase += phaseInc;
    positionModPhase = std::fmod (positionModPhase, juce::MathConstants<double>::twoPi);

    const float decor = lastDecorrelation;
    const float horiz = lastHorizSpread;
    const float stereoOffsetRad = horiz * (juce::MathConstants<float>::pi / 6.0f); // up to 30deg

    const float maxCloudAngle = (juce::MathConstants<float>::pi / 3.5f); // ~51deg
    const float cloudAngle = juce::jlimit (0.0f, maxCloudAngle, decor * maxCloudAngle);

    for (int b = 0; b < numBands; ++b)
    {
        const Vec3 baseCenter = bandCenterDirections[(size_t) b];

        // Tangent basis around base center
        Vec3 ref { 0.0f, 0.0f, 1.0f };
        if (std::abs (dot (baseCenter, ref)) > 0.9f)
            ref = Vec3 { 0.0f, 1.0f, 0.0f };

        const Vec3 e1 = normalise (cross (ref, baseCenter));
        const Vec3 e2 = normalise (cross (baseCenter, e1));

        const float ph = (float) positionModPhase + bandPositionPhaseOffsets[(size_t) b];
        const Vec3 tangent = normalise (Vec3 { e1.x * std::cos (ph) + e2.x * std::sin (ph),
                                              e1.y * std::cos (ph) + e2.y * std::sin (ph),
                                              e1.z * std::cos (ph) + e2.z * std::sin (ph) });

        const float cd = std::cos (depthRad);
        const float sd = std::sin (depthRad);
        const Vec3 center = normalise (Vec3 { baseCenter.x * cd + tangent.x * sd,
                                              baseCenter.y * cd + tangent.y * sd,
                                              baseCenter.z * cd + tangent.z * sd });

        float azC = 0.0f, elC = 0.0f;
        vecToAzEl (center, azC, elC);

        computeRealSH_AcnSn3d (effectiveOrder, azC, elC, shCenterMod[(size_t) b]);
        computeRealSH_AcnSn3d (effectiveOrder, azC - stereoOffsetRad, elC, shCenterLMod[(size_t) b]);
        computeRealSH_AcnSn3d (effectiveOrder, azC + stereoOffsetRad, elC, shCenterRMod[(size_t) b]);

        // Orthonormal basis around modulated center
        ref = Vec3 { 0.0f, 0.0f, 1.0f };
        if (std::abs (dot (center, ref)) > 0.9f)
            ref = Vec3 { 0.0f, 1.0f, 0.0f };

        const Vec3 m1 = normalise (cross (ref, center));
        const Vec3 m2 = normalise (cross (center, m1));

        for (int s = 0; s < kCloudSize; ++s)
        {
            const float alpha = cloudAlphaUnit[(size_t) b][(size_t) s] * cloudAngle;
            const float beta = cloudBeta[(size_t) b][(size_t) s];
            const float ca = std::cos (alpha);
            const float sa = std::sin (alpha);

            const Vec3 dir = normalise (Vec3 {
                center.x * ca + (m1.x * std::cos (beta) + m2.x * std::sin (beta)) * sa,
                center.y * ca + (m1.y * std::cos (beta) + m2.y * std::sin (beta)) * sa,
                center.z * ca + (m1.z * std::cos (beta) + m2.z * std::sin (beta)) * sa
            });

            float az = 0.0f, el = 0.0f;
            vecToAzEl (dir, az, el);
            computeRealSH_AcnSn3d (effectiveOrder, az, el, shWeightsMod[(size_t) b][(size_t) s]);
            computeRealSH_AcnSn3d (effectiveOrder, az - stereoOffsetRad, el, shWeightsLMod[(size_t) b][(size_t) s]);
            computeRealSH_AcnSn3d (effectiveOrder, az + stereoOffsetRad, el, shWeightsRMod[(size_t) b][(size_t) s]);
        }
    }
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Freq_HOASpatAudioProcessor();
}
