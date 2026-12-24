#include "PluginEditor.h"

ZapFXAudioProcessorEditor::ZapFXAudioProcessorEditor (ZapFXAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    setLookAndFeel (&lnf);

    configureKnob (zapSlider,        zapLabel,        "MACRO INTENSITY", true,  false);
    configureKnob (lengthSlider,     lengthLabel,     "LENGTH",          false, false);
    configureKnob (gateSlider,       gateLabel,       "GATE",            false, false);
    configureKnob (sweepDepthSlider, sweepDepthLabel, "SWEEP DEPTH",     false, false);
    configureKnob (sweepSpeedSlider, sweepSpeedLabel, "SWEEP SPEED",     false, false);
    configureKnob (dryWetSlider,     dryWetLabel,     "DRY / WET",       false, false);

    configureKnob (endPitchSlider, endPitchLabel, "END PITCH", false, true);
    configureKnob (sensSlider,     sensLabel,     "TRIG SENS", false, true);
    configureKnob (outputSlider,   outputLabel,   "OUTPUT",    false, true);

    // Hero macro knob renders its bold % readout inside the center dial cap
    zapSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);

    // Mode segmented selector
    auto setupModeBtn = [this] (juce::TextButton& btn, int idx)
    {
        btn.setClickingTogglesState (false);
        btn.onClick = [this, idx] { setMode (idx); };
        addAndMakeVisible (btn);
    };
    setupModeBtn (modeInputBtn,  0);
    setupModeBtn (modeHybridBtn, 1);
    setupModeBtn (modeSynthBtn,  2);

    addAndMakeVisible (tempoSyncBtn);

    // High-voltage audition button
    testZapBtn.setColour (juce::TextButton::buttonColourId, zapfx::Palette::amberDeep);
    testZapBtn.setColour (juce::TextButton::textColourOffId, zapfx::Palette::hotWhite);
    testZapBtn.onClick = [this] { audioProcessor.triggerTestZap(); };
    addAndMakeVisible (testZapBtn);

    addAndMakeVisible (curveDisplay);

    // APVTS attachments
    auto& state = audioProcessor.apvts;
    zapAtt        = std::make_unique<SliderAttachment> (state, "zap",         zapSlider);
    lengthAtt     = std::make_unique<SliderAttachment> (state, "length",      lengthSlider);
    gateAtt       = std::make_unique<SliderAttachment> (state, "gate",        gateSlider);
    sweepDepthAtt = std::make_unique<SliderAttachment> (state, "sweepDepth",  sweepDepthSlider);
    sweepSpeedAtt = std::make_unique<SliderAttachment> (state, "sweepSpeed",  sweepSpeedSlider);
    dryWetAtt     = std::make_unique<SliderAttachment> (state, "dryWet",      dryWetSlider);
    endPitchAtt   = std::make_unique<SliderAttachment> (state, "endPitch",    endPitchSlider);
    sensAtt       = std::make_unique<SliderAttachment> (state, "sensitivity", sensSlider);
    outputAtt     = std::make_unique<SliderAttachment> (state, "outputDb",    outputSlider);
    tempoSyncAtt  = std::make_unique<ButtonAttachment> (state, "tempoSync",   tempoSyncBtn);

    updateModeButtons();

    setSize (820, 540);
    startTimerHz (60);
}

ZapFXAudioProcessorEditor::~ZapFXAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void ZapFXAudioProcessorEditor::configureKnob (juce::Slider& s,
                                               juce::Label& nameLbl,
                                               const juce::String& name,
                                               bool isMacro,
                                               bool isMini)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                           juce::MathConstants<float>::pi * 2.75f,
                           true);

    if (isMacro)
        s.getProperties().set (zapfx::ZapLookAndFeel::kMacroProp, true);
    else if (isMini)
        s.getProperties().set (zapfx::ZapLookAndFeel::kMiniProp, true);

    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, isMini ? 66 : 86, isMini ? 15 : 18);
    s.setColour (juce::Slider::textBoxTextColourId, isMini ? zapfx::Palette::textPrimary : zapfx::Palette::gold);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setDoubleClickReturnValue (true, s.getValue());
    addAndMakeVisible (s);

    nameLbl.setText (name, juce::dontSendNotification);
    nameLbl.setJustificationType (juce::Justification::centred);
    nameLbl.setFont (juce::FontOptions (isMini ? 9.5f : 10.5f).withStyle ("Bold"));
    nameLbl.setColour (juce::Label::textColourId, isMacro ? zapfx::Palette::amber : zapfx::Palette::textSecondary);
    addAndMakeVisible (nameLbl);
}

void ZapFXAudioProcessorEditor::setMode (int modeIndex)
{
    if (auto* param = audioProcessor.apvts.getParameter ("mode"))
    {
        const float norm = static_cast<float> (juce::jlimit (0, 2, modeIndex)) / 2.0f;
        param->beginChangeGesture();
        param->setValueNotifyingHost (norm);
        param->endChangeGesture();
    }
    updateModeButtons();
}

void ZapFXAudioProcessorEditor::updateModeButtons()
{
    const auto params = audioProcessor.readCurrentParams();
    const int m = static_cast<int> (params.mode);

    auto styleBtn = [] (juce::TextButton& btn, bool active)
    {
        btn.setToggleState (active, juce::dontSendNotification);
        btn.setColour (juce::TextButton::buttonColourId,
                       active ? zapfx::Palette::amber : zapfx::Palette::bgInset);
        btn.setColour (juce::TextButton::textColourOffId,
                       active ? zapfx::Palette::bgObsidian : zapfx::Palette::textSecondary);
    };

    styleBtn (modeInputBtn,  m == 0);
    styleBtn (modeHybridBtn, m == 1);
    styleBtn (modeSynthBtn,  m == 2);
}

void ZapFXAudioProcessorEditor::timerCallback()
{
    const auto params = audioProcessor.readCurrentParams();
    currentBpm = audioProcessor.getUiCurrentBpm();

    const uint32_t trigCount = audioProcessor.getUiTriggerCount();
    if (trigCount != lastSeenTriggerCount)
    {
        lastSeenTriggerCount = trigCount;
        ledFlash = 1.0f;
    }
    else
    {
        ledFlash *= 0.86f;
    }

    const float pulse = juce::jmax (audioProcessor.getUiPulse(), ledFlash);
    lnf.setMacroPulse (pulse);
    zapSlider.repaint();

    zapfx::ZapCurveDisplay::State cs;
    cs.zapMacro     = params.zapMacro;
    cs.lengthMs     = params.lengthMs;
    cs.sweepDepthSt = params.sweepDepthSt;
    cs.sweepSpeedMs = params.sweepSpeedMs;
    cs.endPitchSt   = params.endPitchSt;
    cs.gate         = params.gate;
    cs.tempoSync    = params.tempoSync;
    cs.bpm          = currentBpm;
    cs.playheadNorm = audioProcessor.getUiPlayheadNorm();
    cs.pulse        = pulse;
    curveDisplay.updateState (cs);

    updateModeButtons();

    // Repaint header badges (trigger LED + BPM)
    repaint (0, 0, getWidth(), 60);
}

void ZapFXAudioProcessorEditor::paint (juce::Graphics& g)
{
    // High-voltage obsidian chassis gradient
    juce::ColourGradient bgGrad (juce::Colour (0xFF13161D), 0.0f, 0.0f,
                                 zapfx::Palette::bgObsidian, 0.0f, static_cast<float> (getHeight()), false);
    g.setGradientFill (bgGrad);
    g.fillAll();

    // Top metallic bevel highlight
    g.setColour (zapfx::Palette::borderBright.withAlpha (0.55f));
    g.drawHorizontalLine (0, 0.0f, static_cast<float> (getWidth()));

    // Header bar
    g.setColour (zapfx::Palette::bgGunmetal);
    g.fillRect (0, 0, getWidth(), 58);
    g.setColour (zapfx::Palette::borderSubtle);
    g.drawHorizontalLine (58, 0.0f, static_cast<float> (getWidth()));

    // Electric amber accent rail on left of header
    g.setColour (zapfx::Palette::amber);
    g.fillRect (0, 0, 5, 58);

    // Lightning bolt vector emblem
    juce::Path bolt;
    bolt.startNewSubPath (30.0f, 13.0f);
    bolt.lineTo (19.0f, 31.0f);
    bolt.lineTo (26.5f, 31.0f);
    bolt.lineTo (23.0f, 46.0f);
    bolt.lineTo (36.5f, 26.0f);
    bolt.lineTo (28.5f, 26.0f);
    bolt.closeSubPath();

    g.setColour (zapfx::Palette::amber.withAlpha (0.28f + ledFlash * 0.45f));
    g.fillPath (bolt, juce::AffineTransform::scale (1.18f, 1.18f, 27.5f, 29.0f));
    g.setColour (zapfx::Palette::gold.interpolatedWith (zapfx::Palette::hotWhite, ledFlash * 0.7f));
    g.fillPath (bolt);

    // Wordmark & subtitle
    g.setColour (zapfx::Palette::hotWhite);
    g.setFont (juce::FontOptions (23.0f).withStyle ("Bold"));
    g.drawText ("ZAP FX", 46, 9, 140, 26, juce::Justification::centredLeft, false);

    g.setColour (zapfx::Palette::amber.withAlpha (0.85f));
    g.setFont (juce::FontOptions (9.2f).withStyle ("Bold"));
    g.drawText ("PRE-SNARE TRANSIENT ZAP ENGINE", 47, 34, 260, 14, juce::Justification::centredLeft, false);

    // BPM readout pill
    const auto bpmBox = juce::Rectangle<float> (getWidth() - 216.0f, 16.0f, 102.0f, 26.0f);
    g.setColour (zapfx::Palette::bgInset);
    g.fillRoundedRectangle (bpmBox, 6.0f);
    g.setColour (zapfx::Palette::borderSubtle);
    g.drawRoundedRectangle (bpmBox, 6.0f, 1.0f);
    g.setColour (zapfx::Palette::textSecondary);
    g.setFont (juce::FontOptions (11.0f).withStyle ("Bold"));
    g.drawText (juce::String (currentBpm, 1) + " BPM", bpmBox, juce::Justification::centred, false);

    // Trigger LED pill
    const auto trigBox = juce::Rectangle<float> (getWidth() - 104.0f, 16.0f, 84.0f, 26.0f);
    g.setColour (zapfx::Palette::bgInset);
    g.fillRoundedRectangle (trigBox, 6.0f);
    g.setColour (ledFlash > 0.1f ? zapfx::Palette::amber : zapfx::Palette::borderSubtle);
    g.drawRoundedRectangle (trigBox, 6.0f, 1.0f);

    const float ledX = trigBox.getX() + 14.0f;
    const float ledY = trigBox.getCentreY();
    if (ledFlash > 0.05f)
    {
        g.setColour (zapfx::Palette::amber.withAlpha (ledFlash * 0.55f));
        g.fillEllipse (ledX - 8.0f, ledY - 8.0f, 16.0f, 16.0f);
    }
    g.setColour (zapfx::Palette::textMuted.interpolatedWith (zapfx::Palette::hotWhite, ledFlash));
    g.fillEllipse (ledX - 4.0f, ledY - 4.0f, 8.0f, 8.0f);

    g.setColour (zapfx::Palette::textSecondary.interpolatedWith (zapfx::Palette::hotWhite, ledFlash * 0.6f));
    g.setFont (juce::FontOptions (10.0f).withStyle ("Bold"));
    g.drawText ("TRIG", trigBox.withTrimmedLeft (22.0f), juce::Justification::centred, false);

    // Helper to draw gunmetal module cards
    auto drawCard = [&] (int x, int y, int w, int h)
    {
        const auto r = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                               static_cast<float> (w), static_cast<float> (h));
        g.setColour (zapfx::Palette::bgCard);
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (zapfx::Palette::borderSubtle);
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
    };

    // Left module card: TRANSIENT / GATE
    drawCard (20, 74, 236, 280);
    g.setColour (zapfx::Palette::textMuted);
    g.setFont (juce::FontOptions (9.5f).withStyle ("Bold"));
    g.drawText ("TRANSIENT / GATE", 20, 82, 236, 14, juce::Justification::centred, false);
    g.setColour (zapfx::Palette::borderSubtle.withAlpha (0.65f));
    g.drawHorizontalLine (230, 38.0f, 238.0f);

    // Center hero card
    drawCard (272, 74, 276, 280);
    g.setColour (zapfx::Palette::textMuted);
    g.setFont (juce::FontOptions (8.8f).withStyle ("Bold"));
    g.drawText ("SCALES SWEEP  ·  PUNCH  ·  SNAP  ·  GATE", 278, 329, 264, 13,
                juce::Justification::centred, false);

    // Right module card: PITCH SWEEP
    drawCard (564, 74, 236, 280);
    g.setColour (zapfx::Palette::textMuted);
    g.setFont (juce::FontOptions (9.5f).withStyle ("Bold"));
    g.drawText ("PITCH SWEEP", 564, 82, 236, 14, juce::Justification::centred, false);
    g.setColour (zapfx::Palette::borderSubtle.withAlpha (0.65f));
    g.drawHorizontalLine (230, 582.0f, 782.0f);

    // Bottom right control card
    drawCard (456, 370, 344, 150);
    g.setColour (zapfx::Palette::textMuted);
    g.setFont (juce::FontOptions (9.2f).withStyle ("Bold"));
    g.drawText ("SIGNAL MODE", 472, 379, 180, 14, juce::Justification::centredLeft, false);

    // Divider between mode/buttons and DRY/WET
    g.setColour (zapfx::Palette::borderSubtle.withAlpha (0.8f));
    g.drawVerticalLine (666, 386.0f, 504.0f);
}

void ZapFXAudioProcessorEditor::resized()
{
    auto placeAbove = [] (juce::Slider& s, juce::Label& l, int cx, int y, int size, int boxH)
    {
        l.setBounds (cx - size / 2 - 14, y, size + 28, 14);
        s.setBounds (cx - size / 2 - 4, y + 14, size + 8, size + boxH);
    };

    // Left Card (x=20..256, y=74..354): LENGTH, GATE, TRIG SENS, OUTPUT
    placeAbove (lengthSlider, lengthLabel,  80, 106, 78, 18);
    placeAbove (gateSlider,   gateLabel,   196, 106, 78, 18);
    placeAbove (sensSlider,   sensLabel,    80, 244, 56, 16);
    placeAbove (outputSlider, outputLabel, 196, 244, 56, 16);

    // Center Hero Card (x=272..548, y=74..354): massive ZAP macro knob
    zapSlider.setBounds (410 - 106, 88, 212, 212);
    zapLabel.setBounds  (410 - 110, 307, 220, 18);

    // Right Card (x=564..800, y=74..354): SWEEP DEPTH, SWEEP SPEED, END PITCH
    placeAbove (sweepDepthSlider, sweepDepthLabel, 624, 106, 78, 18);
    placeAbove (sweepSpeedSlider, sweepSpeedLabel, 740, 106, 78, 18);
    placeAbove (endPitchSlider,   endPitchLabel,   682, 244, 58, 16);

    // Bottom Left: Live Envelope + Pitch Sweep Curve Visualizer
    curveDisplay.setBounds (20, 370, 420, 150);

    // Bottom Right Card (x=456..800, y=370..520): MODE, TEMPO SYNC, TEST ZAP, DRY/WET
    modeInputBtn.setBounds  (472, 396, 56, 28);
    modeHybridBtn.setBounds (531, 396, 62, 28);
    modeSynthBtn.setBounds  (596, 396, 56, 28);

    tempoSyncBtn.setBounds (472, 436, 180, 30);
    testZapBtn.setBounds   (472, 474, 180, 30);

    placeAbove (dryWetSlider, dryWetLabel, 733, 386, 82, 18);
}
