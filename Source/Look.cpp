#include "Look.h"

//==============================================================================
BoomBapLookAndFeel::BoomBapLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, colours::cream);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Label::textColourId, colours::dim);
    setColour (juce::ComboBox::backgroundColourId, colours::knobBody);
    setColour (juce::ComboBox::textColourId, colours::cream);
    setColour (juce::ComboBox::outlineColourId, colours::border);
    setColour (juce::ComboBox::arrowColourId, colours::amber);
    setColour (juce::PopupMenu::backgroundColourId, colours::panel);
    setColour (juce::PopupMenu::textColourId, colours::cream);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::amber.withAlpha (0.3f));
    setColour (juce::PopupMenu::highlightedTextColourId, colours::cream);
    setColour (juce::TextButton::buttonColourId, colours::knobBody);
    setColour (juce::TextButton::buttonOnColourId, colours::amber);
    setColour (juce::TextButton::textColourOffId, colours::cream);
    setColour (juce::TextButton::textColourOnId, colours::background);
    setColour (juce::TooltipWindow::backgroundColourId, colours::panel);
    setColour (juce::TooltipWindow::textColourId, colours::cream);
    setColour (juce::TooltipWindow::outlineColourId, colours::border);
}

void BoomBapLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                           float startAngle, float endAngle, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (5.0f);
    const float r = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float angle = startAngle + pos * (endAngle - startAngle);
    const float alpha = s.isEnabled() ? 1.0f : 0.35f;

    juce::Path track;
    track.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::border.withAlpha (alpha));
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path value;
    value.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, angle, true);
    g.setColour (colours::amber.withAlpha (alpha));
    g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float br = r * 0.74f;
    g.setColour (colours::knobBody.withAlpha (alpha));
    g.fillEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f);
    g.setColour (colours::border.withAlpha (alpha));
    g.drawEllipse (c.x - br, c.y - br, br * 2.0f, br * 2.0f, 1.0f);

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -br + 3.0f, 3.0f, br * 0.45f, 1.5f);
    g.setColour (colours::cream.withAlpha (alpha));
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void BoomBapLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto led = r.removeFromLeft (r.getHeight()).reduced (6.0f);
    const bool on = b.getToggleState();

    g.setColour (on ? colours::amber : juce::Colour (0xff3a342c));
    g.fillEllipse (led);
    g.setColour (colours::border);
    g.drawEllipse (led, 1.0f);
    if (on)
    {
        g.setColour (colours::amber.withAlpha (0.25f));
        g.fillEllipse (led.expanded (3.0f));
    }

    g.setColour (colours::cream.withAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.setFont (juce::Font (juce::FontOptions (12.0f)));
    g.drawText (b.getButtonText(), r.toNearestInt(), juce::Justification::centredLeft);
}

void drawPanelBox (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title)
{
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (colours::border);
    g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (colours::amber);
    g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
    g.drawText (title, r.getX() + 12, r.getY() + 7, r.getWidth() - 24, 16, juce::Justification::centredLeft);
}
