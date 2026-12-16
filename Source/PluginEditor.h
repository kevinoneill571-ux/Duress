#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

namespace duress::ui
{
/** Draws the 0–10 scaled black knobs. */
struct Look : juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider&) override;
};

/** A knob with its name and a value readout underneath. */
struct Knob : juce::Component
{
    Knob (DuressProcessor&, const char* paramId, const juce::String& name, int knobSize);
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::Slider slider;
    juce::Label readout;
    juce::String name;
    int size;
    juce::RangedAudioParameter* param;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

/** One hardware mode button with a stack of labelled LEDs (kernel-cycler in KobUI). */
struct Cycler : juce::Component
{
    enum class Layout { buttonBelow, buttonLeft };
    Cycler (juce::StringArray labels, juce::String buttonText, Layout);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    std::function<std::vector<bool>()> lit;
    std::function<void (int dir)> step;     // button: +1, Shift-click: -1
    std::function<void (int led)> pick;     // click on an LED label

private:
    juce::Rectangle<int> buttonArea() const;
    juce::Rectangle<int> ledRow (int i) const;
    juce::StringArray labels;
    juce::String buttonText;
    Layout layout;
    bool down = false;
};

/** The IN button with its red lamp. */
struct InButton : juce::Component
{
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { down = true; repaint(); if (onClick) onClick(); }
    void mouseUp (const juce::MouseEvent&) override { down = false; repaint(); }
    std::function<void()> onClick;
    bool on = true, down = false;
};

/** The faceplate, drawn at its natural 1510 x 300 and scaled by the editor. */
struct Panel : juce::Component, private juce::Timer
{
    explicit Panel (DuressProcessor&);
    ~Panel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int W = 1510, H = 300;

private:
    void timerCallback() override;
    float get (const char* id) const;
    std::vector<float> snapshot() const;
    void set (const char* id, float plainValue);

    DuressProcessor& proc;
    Look look;
    Knob input, attack, release, grit, mix, output;
    juce::ComboBox presets;
    Cycler ratio, det, audio, gritType;
    InButton inButton;
    float grShown = 0.0f;
    std::vector<float> presetSnapshot;
    juce::Rectangle<int> meterArea;
};
} // namespace duress::ui

class DuressEditor : public juce::AudioProcessorEditor
{
public:
    explicit DuressEditor (DuressProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff141518)); }

private:
    duress::ui::Panel panel;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DuressEditor)
};
