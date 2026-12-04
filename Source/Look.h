// Shared look of both plugins: warm 90s colours, amber rotary knobs, LED toggles.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace colours
{
    const juce::Colour background { 0xff15120f };
    const juce::Colour panel      { 0xff1e1a16 };
    const juce::Colour border     { 0xff3b3128 };
    const juce::Colour amber      { 0xffe2a23b };
    const juce::Colour cream      { 0xffeadfc9 };
    const juce::Colour dim        { 0xff8d8170 };
    const juce::Colour knobBody   { 0xff2b251f };
    const juce::Colour good       { 0xff7fb069 };
    const juce::Colour warn       { 0xffd9644a };
    const juce::Colour cool       { 0xff6aa6c8 };
}

class BoomBapLookAndFeel : public juce::LookAndFeel_V4
{
public:
    BoomBapLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
};

// Rounded panel with an amber title, used by both editors.
void drawPanelBox (juce::Graphics&, juce::Rectangle<int>, const juce::String& title);
