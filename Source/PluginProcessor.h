/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#include <JuceHeader.h>

//==============================================================================
/**
*/
class Freq_HOASpatAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    Freq_HOASpatAudioProcessor();
    ~Freq_HOASpatAudioProcessor() override;

  juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
  const juce::AudioProcessorValueTreeState& getAPVTS() const { return apvts; }

  void randomiseBandDelays();
  void randomiseBandPositions();

  static constexpr int kMaxAmbisonicOrder = 3;
  static constexpr int kMaxHoaChannels = (kMaxAmbisonicOrder + 1) * (kMaxAmbisonicOrder + 1); // 16
  static constexpr int kMinBands = 4;
  static constexpr int kMaxBands = 48;

  static constexpr const char* paramOrder = "hoaOrder";
  static constexpr const char* paramBands = "numBands";
  static constexpr const char* paramBandDistributionBias = "bandDistributionBias";
  static constexpr const char* paramPosModRateHz = "posModRateHz";
  static constexpr const char* paramPosModDepthDeg = "posModDepthDeg";
  static constexpr const char* paramHorizSpread = "horizSpread";
  static constexpr const char* paramSphereSpread = "sphereSpread";
  static constexpr const char* paramDecorrelation = "decorrelation";
  static constexpr const char* paramCloudsEnabled = "cloudsEnabled";
  static constexpr const char* paramCloudsTimeVarianceEnabled = "cloudsTimeVarianceEnabled";
  static constexpr const char* paramCloudTrimDb = "cloudTrimDb";
  static constexpr const char* paramBandDelayMs = "bandDelayMs";
  static constexpr const char* paramOutputTrimDb = "outputTrimDb";

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    //==============================================================================

  static constexpr int kCloudSize = 6; // virtual sources per band

  static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    struct LR4Crossover
    {
      void prepare (double sampleRate)
      {
        sr = sampleRate;
        reset();
      }

      void setCutoff (double newCutoffHz)
      {
        cutoffHz = newCutoffHz;

        constexpr float butterworthQ = 0.70710678f;
        auto low = juce::dsp::IIR::Coefficients<float>::makeLowPass ((float) sr, (float) cutoffHz, butterworthQ);
        auto high = juce::dsp::IIR::Coefficients<float>::makeHighPass ((float) sr, (float) cutoffHz, butterworthQ);

        for (int ch = 0; ch < 2; ++ch)
        {
          low1[ch].coefficients = low;
          low2[ch].coefficients = low;
          high1[ch].coefficients = high;
          high2[ch].coefficients = high;
        }
      }

      void reset()
      {
        for (int ch = 0; ch < 2; ++ch)
        {
          low1[ch].reset();
          low2[ch].reset();
          high1[ch].reset();
          high2[ch].reset();
        }
      }

      inline void processSample (int channel, float input, float& lowOut, float& highOut)
      {
        auto low = low2[channel].processSample (low1[channel].processSample (input));
        auto high = high2[channel].processSample (high1[channel].processSample (input));
        lowOut = low;
        highOut = high;
      }

      double sr = 48000.0;
      double cutoffHz = 1000.0;
      juce::dsp::IIR::Filter<float> low1[2], low2[2], high1[2], high2[2];
    };

    struct MultiBandSplitter
    {
      void prepare (double sampleRate)
      {
        sr = sampleRate;
        for (auto& xo : crossovers)
          xo.prepare (sr);
      }

      void reset()
      {
        for (auto& xo : crossovers)
          xo.reset();
      }

      void setBands (int newNumBands)
      {
        numBands = juce::jlimit (kMinBands, kMaxBands, newNumBands);
        updateCrossoverFrequencies();
        reset();
      }

      void setBandDistributionBias (float newBias)
      {
        bandDistributionBias = (double) juce::jlimit (0.0f, 1.0f, newBias);
        updateCrossoverFrequencies();
        reset();
      }

      int getNumBands() const { return numBands; }

      void process (const juce::AudioBuffer<float>& in, int numInputChans, juce::AudioBuffer<float>& out)
      {
        jassert (out.getNumChannels() >= numBands * 2);
        const int numSamples = in.getNumSamples();

        for (int ch = 0; ch < 2; ++ch)
          for (int b = 0; b < numBands; ++b)
            juce::FloatVectorOperations::clear (out.getWritePointer (b * 2 + ch), numSamples);

        const float* inL = in.getReadPointer (0);
        const float* inR = (numInputChans > 1) ? in.getReadPointer (1) : nullptr;

        float* outPtrs[kMaxBands * 2]{};
        for (int b = 0; b < numBands; ++b)
        {
          outPtrs[b * 2 + 0] = out.getWritePointer (b * 2 + 0);
          outPtrs[b * 2 + 1] = out.getWritePointer (b * 2 + 1);
        }

        for (int n = 0; n < numSamples; ++n)
        {
          for (int ch = 0; ch < numInputChans; ++ch)
          {
            const float x = (ch == 0 ? inL[n] : (inR != nullptr ? inR[n] : inL[n]));
            float stageIn = x;

            for (int xo = 0; xo < numBands - 1; ++xo)
            {
              float low = 0.0f, high = 0.0f;
              crossovers[(size_t) xo].processSample (ch, stageIn, low, high);
              outPtrs[xo * 2 + ch][n] = low;
              stageIn = high;
            }

            outPtrs[(numBands - 1) * 2 + ch][n] = stageIn;
          }
        }
      }

      void updateCrossoverFrequencies()
      {
        constexpr double minHz = 80.0;
        constexpr double maxHz = 16000.0;
        const int numXovers = numBands - 1;

        // 0.0 = bias toward lows (more bands below), 0.5 = neutral log spacing, 1.0 = bias toward highs.
        // We implement this as a symmetric exponent curve.
        constexpr double maxGamma = 4.0;
        const double bias = juce::jlimit (0.0, 1.0, bandDistributionBias);
        const double lowAmount = juce::jmax (0.0, (0.5 - bias) / 0.5);
        const double highAmount = juce::jmax (0.0, (bias - 0.5) / 0.5);
        const double lowGamma = 1.0 + lowAmount * (maxGamma - 1.0);
        const double highGamma = 1.0 + highAmount * (maxGamma - 1.0);

        for (int i = 0; i < numXovers; ++i)
        {
          const double t = (double) (i + 1) / (double) numBands;
          double shaped = juce::jlimit (0.0, 1.0, t);
          if (lowAmount > 0.0)
            shaped = std::pow (shaped, lowGamma);
          else if (highAmount > 0.0)
            shaped = 1.0 - std::pow (1.0 - shaped, highGamma);
          const double freq = minHz * std::pow (maxHz / minHz, shaped);
          crossovers[(size_t) i].setCutoff (freq);
        }
      }

      double sr = 48000.0;
      int numBands = kMinBands;
      double bandDistributionBias = 0.5;
      std::array<LR4Crossover, (size_t) (kMaxBands - 1)> crossovers;
    };

    struct ModulatedDelay
    {
      void prepare (double sampleRate)
      {
        sr = sampleRate;
        reset();
      }

      void reset()
      {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writePos = 0;
        phase = phaseOffset;
      }

      void setParams (int baseDelaySamplesIn, float depthSamplesIn, float lfoHzIn)
      {
        baseDelaySamples = juce::jlimit (1, (int) buffer.size() - 2, baseDelaySamplesIn);
        // Prevent negative delay times (which can push readPos beyond buffer bounds).
        const float maxDepth = juce::jmax (0.0f, (float) baseDelaySamples - 1.0f);
        depthSamples = juce::jlimit (0.0f, maxDepth, depthSamplesIn);
        lfoHz = juce::jlimit (0.01f, 2.0f, lfoHzIn);
      }

      float process (float x)
      {
        buffer[(size_t) writePos] = x;

        const float phaseInc = juce::MathConstants<float>::twoPi * lfoHz / (float) sr;
        phase += phaseInc;
        if (phase >= juce::MathConstants<float>::twoPi)
          phase -= juce::MathConstants<float>::twoPi;

        const float mod = std::sin (phase) * depthSamples;
        float delaySamples = (float) baseDelaySamples + mod;
        delaySamples = juce::jlimit (1.0f, (float) buffer.size() - 2.0f, delaySamples);

        float readPos = (float) writePos - delaySamples;
        while (readPos < 0.0f)
          readPos += (float) buffer.size();
        while (readPos >= (float) buffer.size())
          readPos -= (float) buffer.size();

        const int index0 = (int) readPos;
        const int index1 = (index0 + 1) % (int) buffer.size();
        const float frac = readPos - (float) index0;
        const float y = juce::jmap (frac, buffer[(size_t) index0], buffer[(size_t) index1]);

        writePos = (writePos + 1) % (int) buffer.size();
        return y;
      }

      double sr = 48000.0;
      std::array<float, 2048> buffer{};
      int writePos = 0;

      int baseDelaySamples = 20;
      float depthSamples = 0.0f;
      float lfoHz = 0.2f;
      float phase = 0.0f;
      float phaseOffset = 0.0f;
    };

    struct Allpass1
    {
      void reset() { x1 = 0.0f; y1 = 0.0f; }

      void setCoefficient (float newA)
      {
        a = juce::jlimit (0.0f, 0.99f, newA);
      }

      float process (float x)
      {
        const float y = -a * x + x1 + a * y1;
        x1 = x;
        y1 = y;
        return y;
      }

      float a = 0.5f;
      float x1 = 0.0f;
      float y1 = 0.0f;
    };

    struct Decorrelator
    {
      void prepare (double sampleRate)
      {
        delay.prepare (sampleRate);
        ap1.reset();
        ap2.reset();
      }

      void reset()
      {
        delay.reset();
        ap1.reset();
        ap2.reset();
      }

      void configure (int baseDelaySamples, float depthSamples, float lfoHz, float apA1, float apA2)
      {
        delay.setParams (baseDelaySamples, depthSamples, lfoHz);
        ap1.setCoefficient (apA1);
        ap2.setCoefficient (apA2);
      }

      float process (float x)
      {
        auto y = delay.process (x);
        y = ap1.process (y);
        y = ap2.process (y);
        return y;
      }

      ModulatedDelay delay;
      Allpass1 ap1, ap2;
    };

    struct Vec3
    {
      float x = 0.0f, y = 0.0f, z = 0.0f;
      Vec3() = default;
      Vec3 (float xIn, float yIn, float zIn) : x (xIn), y (yIn), z (zIn) {}
    };

    static inline Vec3 normalise (Vec3 v)
    {
      const float len = std::sqrt (v.x * v.x + v.y * v.y + v.z * v.z);
      if (len <= 0.0f)
        return Vec3 { 1.0f, 0.0f, 0.0f };
      const float inv = 1.0f / len;
      return Vec3 { v.x * inv, v.y * inv, v.z * inv };
    }

    static inline Vec3 cross (Vec3 a, Vec3 b)
    {
      return Vec3 { a.y * b.z - a.z * b.y,
              a.z * b.x - a.x * b.z,
              a.x * b.y - a.y * b.x };
    }

    static inline float dot (Vec3 a, Vec3 b)
    {
      return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    static inline Vec3 rotateAroundZ (Vec3 v, float radians)
    {
      const float c = std::cos (radians);
      const float s = std::sin (radians);
      return Vec3 { v.x * c - v.y * s, v.x * s + v.y * c, v.z };
    }

    static inline Vec3 azElToVec (float azimuth, float elevation)
    {
      const float ce = std::cos (elevation);
      return Vec3 { std::cos (azimuth) * ce, std::sin (azimuth) * ce, std::sin (elevation) };
    }

    static inline void vecToAzEl (Vec3 v, float& azimuth, float& elevation)
    {
      v = normalise (v);
      azimuth = std::atan2 (v.y, v.x);
      elevation = std::asin (juce::jlimit (-1.0f, 1.0f, v.z));
    }

    static inline double factorial (int n)
    {
      double out = 1.0;
      for (int i = 2; i <= n; ++i)
        out *= (double) i;
      return out;
    }

    static inline double legendreP (int l, int m, double x)
    {
      // Associated Legendre P_l^m(x) with Condon-Shortley phase.
      jassert (l >= 0);
      jassert (m >= 0);
      if (m > l)
        return 0.0;

      double pmm = 1.0;
      if (m > 0)
      {
        const double somx2 = std::sqrt (juce::jmax (0.0, 1.0 - x * x));
        double fact = 1.0;
        for (int i = 1; i <= m; ++i)
        {
          pmm *= (-fact) * somx2;
          fact += 2.0;
        }
      }

      if (l == m)
        return pmm;

      double pmmp1 = x * (2.0 * (double) m + 1.0) * pmm;
      if (l == m + 1)
        return pmmp1;

      double pll = 0.0;
      for (int ll = m + 2; ll <= l; ++ll)
      {
        pll = ((2.0 * (double) ll - 1.0) * x * pmmp1 - ((double) ll + (double) m - 1.0) * pmm) / ((double) ll - (double) m);
        pmm = pmmp1;
        pmmp1 = pll;
      }
      return pll;
    }

    static inline void computeRealSH_AcnSn3d (int order, float azimuth, float elevation, std::array<float, (size_t) kMaxHoaChannels>& out)
    {
      out.fill (0.0f);
      order = juce::jlimit (0, kMaxAmbisonicOrder, order);

      // elevation is measured from the horizontal plane; x = cos(theta) = sin(elevation)
      const double x = (double) std::sin (elevation);

      for (int l = 0; l <= order; ++l)
      {
        for (int m = -l; m <= l; ++m)
        {
          const int am = std::abs (m);
          const double p = legendreP (l, am, x);

          const double norm = std::sqrt (((am == 0) ? 1.0 : 2.0) * factorial (l - am) / factorial (l + am));
          double v = norm * p;

          if (m > 0)
            v *= std::cos ((double) am * (double) azimuth);
          else if (m < 0)
            v *= std::sin ((double) am * (double) azimuth);

          const int acn = l * (l + 1) + m;
          out[(size_t) acn] = (float) v;
        }
      }
    }

    void updateDSPFromParametersIfNeeded();
    void computeBandAndCloudDirections();
    void updateModulatedDirectionsAndWeights (int numBands, int numSamples);

    juce::AudioProcessorValueTreeState apvts;
    MultiBandSplitter splitter;

    double currentSampleRate = 48000.0;
    int currentBlockSize = 512;
    int lastNumBands = kMinBands;

    int effectiveOrder = 1;
    int effectiveHoaChannels = 4;
    float lastHorizSpread = -1.0f;
    float lastSphereSpread = -1.0f;
    float lastBandDistributionBias = -1.0f;
    float lastDecorrelation = -1.0f;
    bool lastCloudsEnabled = true;
    bool lastCloudsTimeVarianceEnabled = true;
    float lastBandDelayMs = -1.0f;
    uint32_t lastDelaySeed = 0;
    uint32_t lastPositionSeed = 0;

    std::atomic<uint32_t> delaySeed { 1u };
    std::atomic<uint32_t> positionSeed { 1u };

    juce::AudioBuffer<float> inputScratch; // [2][block]
    juce::AudioBuffer<float> splitScratch; // [kMaxBands*2][block]
    juce::AudioBuffer<float> delayedSplitScratch; // [kMaxBands*2][block]

    struct IntDelayLine
    {
      void prepare (int maximumDelaySamples)
      {
        buffer.assign ((size_t) juce::jmax (1, maximumDelaySamples + 1), 0.0f);
        writePos = 0;
        delaySamples = 0;
      }

      void reset()
      {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writePos = 0;
      }

      void setDelaySamples (int newDelay)
      {
        delaySamples = juce::jlimit (0, (int) buffer.size() - 1, newDelay);
      }

      inline float processSample (float x)
      {
        buffer[(size_t) writePos] = x;

        int readPos = writePos - delaySamples;
        if (readPos < 0)
          readPos += (int) buffer.size();

        const float y = buffer[(size_t) readPos];

        writePos++;
        if (writePos >= (int) buffer.size())
          writePos = 0;

        return y;
      }

      void processBlock (const float* in, float* out, int numSamples)
      {
        for (int i = 0; i < numSamples; ++i)
          out[i] = processSample (in[i]);
      }

      std::vector<float> buffer;
      int writePos = 0;
      int delaySamples = 0;
    };

    std::vector<IntDelayLine> bandDelayLines; // size = kMaxBands * 2

    std::array<std::array<Decorrelator, (size_t) kCloudSize>, (size_t) kMaxBands> decorrelators;
    std::array<std::array<float, (size_t) kCloudSize>, (size_t) kMaxBands> cloudAlphaUnit;
    std::array<std::array<float, (size_t) kCloudSize>, (size_t) kMaxBands> cloudBeta;

    std::array<float, (size_t) kMaxBands> bandPositionPhaseOffsets {};
    double positionModPhase = 0.0;

    std::array<Vec3, (size_t) kMaxBands> bandCenterDirections;
    std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kMaxBands> shCenter;
    std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kMaxBands> shCenterL;
    std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kMaxBands> shCenterR;

    std::array<std::array<Vec3, (size_t) kCloudSize>, (size_t) kMaxBands> sourceDirections;
    std::array<std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kCloudSize>, (size_t) kMaxBands> shWeights;
    std::array<std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kCloudSize>, (size_t) kMaxBands> shWeightsL;
    std::array<std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kCloudSize>, (size_t) kMaxBands> shWeightsR;

    // Per-block modulated weights (when position modulation is enabled).
    std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kMaxBands> shCenterMod;
    std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kMaxBands> shCenterLMod;
    std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kMaxBands> shCenterRMod;

    std::array<std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kCloudSize>, (size_t) kMaxBands> shWeightsMod;
    std::array<std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kCloudSize>, (size_t) kMaxBands> shWeightsLMod;
    std::array<std::array<std::array<float, (size_t) kMaxHoaChannels>, (size_t) kCloudSize>, (size_t) kMaxBands> shWeightsRMod;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Freq_HOASpatAudioProcessor)
};
