#pragma once

#include "PluginProcessor.h"
#include "UI/ZapCurveDisplay.h"
#include "UI/ZapLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

class ZapFXAudioProcessorEditor : public juce::AudioProcessorEditor,
                                  private juce::Timer
{
public:
    explicit ZapFXAudioProcessorEditor (ZapFXAudioProcessor&);
    ~ZapFXAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void configureKnob (juce::Slider& s, juce::Label& nameLbl, const juce::String& name,
                        bool isMacro = false, bool isMini = false);
    void updateModeButtons();
    void setMode (int modeIndex);

    ZapFXAudioProcessor& audioProcessor;
    zapfx::ZapLookAndFeel lnf;

    // Hero macro knob
    juce::Slider zapSlider;
    juce::Label  zapLabel;

    // Primary surrounding knobs
    juce::Slider lengthSlider, gateSlider, sweepDepthSlider, sweepSpeedSlider, dryWetSlider;
    juce::Label  lengthLabel,  gateLabel,  sweepDepthLabel,  sweepSpeedLabel,  dryWetLabel;

    // Compact utility knobs
    juce::Slider endPitchSlider, sensSlider, outputSlider;
    juce::Label  endPitchLabel,  sensLabel,  outputLabel;

    // Mode selector buttons
    juce::TextButton modeInputBtn  { "INPUT" };
    juce::TextButton modeHybridBtn { "HYBRID" };
    juce::TextButton modeSynthBtn  { "SYNTH" };

    // Toggles & audition
    juce::ToggleButton tempoSyncBtn { "TEMPO SYNC" };
    juce::TextButton   testZapBtn   { "TEST ZAP" };

    // Live envelope + pitch sweep visualizer
    zapfx::ZapCurveDisplay curveDisplay;

    // Telemetry state
    uint32_t lastSeenTriggerCount = 0;
    float ledFlash = 0.0f;
    float currentBpm = 128.0f;

    // APVTS attachments
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<SliderAttachment> zapAtt, lengthAtt, gateAtt, sweepDepthAtt,
                                      sweepSpeedAtt, dryWetAtt, endPitchAtt, sensAtt, outputAtt;
    std::unique_ptr<ButtonAttachment> tempoSyncAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZapFXAudioProcessorEditor)
};
