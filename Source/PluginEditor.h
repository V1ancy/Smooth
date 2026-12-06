#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "Look.h"

// The whole interface at a fixed base size; the editor scales it.
class SmoothView : public juce::Component, private juce::Timer
{
public:
    explicit SmoothView (SmoothProcessor&);
    ~SmoothView() override;
    static constexpr int baseW = 1120, baseH = 690;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct Knob
    {
        juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        std::unique_ptr<SliderAtt> att;
        juce::String paramId, title;
    };

    void timerCallback() override;
    void setupKnob (Knob&, const juce::String& paramId, const juce::String& title, const juce::String& tip);
    void setParam (const juce::String& id, float value);
    float param (const juce::String& id) const;
    juce::String paramText (const juce::String& id) const;

    void drawPanel (juce::Graphics&, juce::Rectangle<int>, const juce::String& title, const juce::String& sub = {});
    void drawKnobCaption (juce::Graphics&, const Knob&, int titleSize, int valueSize, bool valueBold = false);
    void drawAnalysis (juce::Graphics&, juce::Rectangle<int> display);
    void drawMeterBar (juce::Graphics&, juce::Rectangle<float>, float db, const juce::String& label);
    static void drawLed (juce::Graphics&, juce::Point<float> centre, bool on, float d = 7.0f);

    SmoothProcessor& proc;
    HardwareLookAndFeel lnf;

    Knob smoothKnob, ceilKnob, outKnob, bandKnob[3], tightKnob;

    juce::ComboBox presetBox;
    juce::TextButton abBtn[2], copyBtn, bypassBtn { "Bypass" }, hpfBtn[3], modeBtn[3];
    juce::ToggleButton phaseBtn, osBtn, tipsBtn, gainMatchBtn, deltaBtn;
    std::unique_ptr<ButtonAtt> phaseAtt, osAtt, tipsAtt, gainMatchAtt, deltaAtt, bypassAtt;
    std::unique_ptr<juce::TooltipWindow> tooltipWindow;

    juce::Rectangle<int> lissagePanel, analysePanel, avancePanel, display, bandCol, softCol, outCol, hpfLabel;
    juce::Rectangle<int> bandArea[3], tightArea;

    // smoothed values for display
    float meterIn = -100, meterOut = -100;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmoothView)
};

// Resizable editor: keeps the aspect ratio and scales the view.
class SmoothEditor : public juce::AudioProcessorEditor
{
public:
    explicit SmoothEditor (SmoothProcessor& p) : AudioProcessorEditor (&p), proc (p), view (p)
    {
        // read the saved scale first: setResizeLimits() triggers a resize that must not overwrite it
        const float scale = juce::jlimit (0.6f, 1.6f, proc.uiScale);
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits ((int) (SmoothView::baseW * 0.6f), (int) (SmoothView::baseH * 0.6f),
                         (int) (SmoothView::baseW * 1.6f), (int) (SmoothView::baseH * 1.6f));
        if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) SmoothView::baseW / SmoothView::baseH);
        setSize ((int) std::round (SmoothView::baseW * scale), (int) std::round (SmoothView::baseH * scale));
        ready = true;
    }

    void resized() override
    {
        const float s = (float) getWidth() / (float) SmoothView::baseW;
        view.setTransform (juce::AffineTransform::scale (s));
        if (ready) proc.uiScale = s;
    }

    bool ready = false;
    SmoothProcessor& proc;
    SmoothView view;
};
