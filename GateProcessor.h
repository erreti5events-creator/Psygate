#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <vector>
#include "GateEngine.h"

class PsyGateProcessor : public juce::AudioProcessor
{
public:
    PsyGateProcessor();
    ~PsyGateProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PsyGate"; }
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

    // ---- pattern (32 steps, stored lock-free so the editor can edit while the audio thread plays)
    psygate::Step getStep (int i) const { return unpack (stepData[(size_t) juce::jlimit (0, psygate::kMaxSteps - 1, i)].load()); }
    void setStep (int i, const psygate::Step& s) { stepData[(size_t) juce::jlimit (0, psygate::kMaxSteps - 1, i)].store (pack (s)); }

    static juce::StringArray patternNames();
    void loadPattern (int index);            // 0..patternNames().size()-1
    void randomizePattern();
    void clearPattern();
    void allOn();
    void rotatePattern (int by);
    void rerollSeed();

    // ---- read by the editor
    std::atomic<int>   uiStep { 0 };
    std::atomic<float> uiGate { 0.0f };
    std::atomic<bool>  uiPlaying { false };

    juce::AudioProcessorValueTreeState apvts;
    float get (const juce::String& id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float realValue);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static uint32_t pack (const psygate::Step& s);
    static psygate::Step unpack (uint32_t w);
    void readParams (psygate::Params& p) const;

    std::array<std::atomic<uint32_t>, psygate::kMaxSteps> stepData;
    psygate::GateEngine engine;
    std::vector<float> scratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PsyGateProcessor)
};
