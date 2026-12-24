#pragma once

#include "DSP/ZapDSPChain.h"

#include <juce_audio_processors/juce_audio_processors.h>

class ZapFXAudioProcessor : public juce::AudioProcessor
{
public:
    ZapFXAudioProcessor();
    ~ZapFXAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    juce::AudioProcessorValueTreeState apvts;

    /** Thread-safe manual trigger from the UI "TEST ZAP" button. */
    void triggerTestZap() noexcept
    {
        manualTriggerPending.store (true, std::memory_order_release);
    }

    /** Telemetry read by the UI timer thread. */
    float getUiPulse() const noexcept            { return dsp.getUiPulse(); }
    float getUiInputPeak() const noexcept        { return dsp.getUiInputPeak(); }
    float getUiPlayheadNorm() const noexcept     { return dsp.getUiPlayheadNorm(); }
    float getUiCurrentBpm() const noexcept       { return dsp.getUiCurrentBpm(); }
    uint32_t getUiTriggerCount() const noexcept  { return dsp.getUiTriggerCount(); }

    zapfx::ZapParams readCurrentParams() const noexcept;

private:
    zapfx::ZapDSPChain dsp;
    std::atomic<bool> manualTriggerPending { false };

    // Cached atomic parameter pointers for lock-free audio thread reads
    std::atomic<float>* pZap         = nullptr;
    std::atomic<float>* pLength      = nullptr;
    std::atomic<float>* pSweepDepth  = nullptr;
    std::atomic<float>* pSweepSpeed  = nullptr;
    std::atomic<float>* pEndPitch    = nullptr;
    std::atomic<float>* pGate        = nullptr;
    std::atomic<float>* pDryWet      = nullptr;
    std::atomic<float>* pMode        = nullptr;
    std::atomic<float>* pTempoSync   = nullptr;
    std::atomic<float>* pSensitivity = nullptr;
    std::atomic<float>* pOutputDb    = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZapFXAudioProcessor)
};
