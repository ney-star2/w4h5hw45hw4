#include "VinylEditor.h"

namespace
{
    constexpr int kW = 900, kH = 626, kHeader = 62, kGap = 10, kPanelH = 200, kPad = 12;
    constexpr int kWeights[7] = { 4, 3, 4, 4, 3, 6, 2 };
    constexpr int kRowCount[2] = { 4, 3 };
}

BoomBapVinylEditor::BoomBapVinylEditor (BoomBapVinylProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);
    buildControls();
    setSize (kW, kH);
    startTimerHz (10);
}

BoomBapVinylEditor::~BoomBapVinylEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void BoomBapVinylEditor::buildControls()
{
    size_t n = 0;
    const bwp::Def* defs = bwp::defs (n);
    for (size_t i = 0; i < n; ++i)
    {
        const auto& d = defs[i];
        auto c = std::make_unique<Control>();
        c->def = &d;

        if (d.kind == bwp::kFloat)
        {
            c->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            c->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
            c->slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f, juce::MathConstants<float>::pi * 2.8f, true);
            c->slider.setTooltip (d.tip);
            addAndMakeVisible (c->slider);
            c->sAtt = std::make_unique<SliderAtt> (proc.apvts, d.id, c->slider);
        }
        else if (d.kind == bwp::kBool)
        {
            c->toggle.setButtonText (d.caption);
            c->toggle.setTooltip (d.tip);
            addAndMakeVisible (c->toggle);
            c->bAtt = std::make_unique<ButtonAtt> (proc.apvts, d.id, c->toggle);
        }
        else
        {
            c->combo.addItemList (juce::StringArray::fromTokens (d.choices, "|", ""), 1);
            c->combo.setTooltip (d.tip);
            addAndMakeVisible (c->combo);
            c->cAtt = std::make_unique<ComboAtt> (proc.apvts, d.id, c->combo);
        }
        if (d.kind != bwp::kBool)
        {
            c->caption.setText (d.caption, juce::dontSendNotification);
            c->caption.setJustificationType (d.kind == bwp::kFloat ? juce::Justification::centred : juce::Justification::centredLeft);
            c->caption.setFont (juce::Font (juce::FontOptions (10.5f)));
            addAndMakeVisible (c->caption);
        }

        Section* sec = nullptr;
        for (auto& s : sections) if (s.title == d.section) { sec = &s; break; }
        if (sec == nullptr) { sections.push_back ({}); sec = &sections.back(); sec->title = d.section; }
        sec->controls.push_back (c.get());
        controls.push_back (std::move (c));
    }
}

void BoomBapVinylEditor::layoutSection (Section& s)
{
    auto r = s.bounds.reduced (kPad, 0);
    r.removeFromTop (26);
    std::vector<Control*> toggles, combos, knobs;
    for (auto* c : s.controls)
        (c->def->kind == bwp::kBool ? toggles : c->def->kind == bwp::kChoice ? combos : knobs).push_back (c);

    if (! toggles.empty())
    {
        auto row = r.removeFromTop (28);
        const int w = row.getWidth() / (int) toggles.size();
        for (auto* c : toggles) c->toggle.setBounds (row.removeFromLeft (w));
    }
    if (! combos.empty())
    {
        auto row = r.removeFromTop (44);
        const int w = row.getWidth() / (int) combos.size();
        for (auto* c : combos)
        {
            auto cell = row.removeFromLeft (w).reduced (3, 0);
            c->caption.setBounds (cell.removeFromTop (15));
            c->combo.setBounds (cell.removeFromTop (24));
        }
    }
    if (! knobs.empty())
    {
        auto row = r.removeFromBottom (juce::jmin (100, r.getHeight()));
        const int w = row.getWidth() / (int) knobs.size();
        for (auto* c : knobs)
        {
            auto cell = row.removeFromLeft (w);
            c->caption.setBounds (cell.removeFromTop (14));
            c->slider.setBounds (cell);
        }
    }
}

void BoomBapVinylEditor::resized()
{
    auto area = getLocalBounds().withTrimmedTop (kHeader).reduced (kPad, 0);
    size_t k = 0;
    for (int row = 0; row < 2; ++row)
    {
        int total = 0; for (int i = 0; i < kRowCount[row]; ++i) total += kWeights[k + (size_t) i];
        const int usable = area.getWidth() - (kRowCount[row] - 1) * kGap;
        int xx = area.getX();
        for (int i = 0; i < kRowCount[row]; ++i, ++k)
        {
            if (k >= sections.size()) break;
            const int w = (int) (usable * kWeights[k] / (double) total);
            sections[k].bounds = { xx, area.getY() + row * (kPanelH + kGap), w, kPanelH };
            layoutSection (sections[k]);
            xx += w + kGap;
        }
    }
    const int top = area.getY() + 2 * (kPanelH + kGap);
    liveArea = { area.getX(), top, area.getWidth(), getHeight() - top - kGap };
}

void BoomBapVinylEditor::timerCallback() { repaint(); }

void BoomBapVinylEditor::paintHeader (juce::Graphics& g)
{
    g.setColour (colours::cream);
    g.setFont (juce::Font (juce::FontOptions (22.0f, juce::Font::bold)));
    g.drawText ("BOOM BAP VINYL", 16, 12, 320, 30, juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (juce::Font (juce::FontOptions (11.5f)));
    g.drawText ("last in the chain, after the master  |  lathe cut  |  separation  |  groove  |  cartridge  |  dust", 16, 38, 620, 16, juce::Justification::centredLeft);

    const double latMs = 1000.0 * proc.getLatencySamples() / juce::jmax (1.0, proc.currentSampleRate());
    g.setFont (juce::Font (juce::FontOptions (9.5f)));
    g.drawText ("LATENCY", getWidth() - 110, 10, 94, 14, juce::Justification::centredRight);
    g.setColour (colours::dim);
    g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
    g.drawText (juce::String (latMs, 1) + " ms", getWidth() - 110, 25, 94, 18, juce::Justification::centredRight);
}

void BoomBapVinylEditor::paintLive (juce::Graphics& g, juce::Rectangle<int> area)
{
    using L = VinylLive;
    drawPanelBox (g, area, "THE RECORD  (what the needle is doing right now)");
    auto r = area.reduced (kPad, 0);
    r.removeFromTop (26);

    // the record turns once per revolution; the dot is the scratch position the needle is passing
    auto disc = r.removeFromLeft (96).withSizeKeepingCentre (84, 84).toFloat();
    g.setColour (juce::Colour (0xff0b0907)); g.fillEllipse (disc);
    g.setColour (colours::border);
    for (float k = 0.58f; k < 0.98f; k += 0.1f) g.drawEllipse (disc.getCentreX() - k * 42.0f, disc.getCentreY() - k * 42.0f, k * 84.0f, k * 84.0f, 0.8f);
    g.setColour (colours::amber); g.fillEllipse (disc.withSizeKeepingCentre (26.0f, 26.0f));
    g.setColour (colours::background); g.fillEllipse (disc.withSizeKeepingCentre (5.0f, 5.0f));
    const float ang = juce::MathConstants<float>::twoPi * proc.live.get (L::RevPhase) - juce::MathConstants<float>::halfPi;
    g.setColour (colours::cream);
    g.fillEllipse (disc.getCentreX() + std::cos (ang) * 35.0f - 3.0f, disc.getCentreY() + std::sin (ang) * 35.0f - 3.0f, 6.0f, 6.0f);
    r.removeFromLeft (14);

    auto bar = [&] (juce::Rectangle<int> row, const juce::String& label, const juce::String& value, float frac, juce::Colour col)
    {
        g.setColour (colours::dim); g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.drawText (label, row.removeFromLeft (140), juce::Justification::centredLeft);
        g.setColour (colours::cream); g.drawText (value, row.removeFromRight (90), juce::Justification::centredRight);
        auto track = row.reduced (4, 6).toFloat();
        g.setColour (colours::knobBody); g.fillRoundedRectangle (track, 3.0f);
        const float f = juce::jlimit (0.0f, 1.0f, frac);
        if (f > 0.003f) { g.setColour (col); g.fillRoundedRectangle (track.getX(), track.getY(), juce::jmax (3.0f, f * track.getWidth()), track.getHeight(), 3.0f); }
    };
    const float stress = proc.live.get (L::GrooveStress), crack = proc.live.get (L::CrackleDb), lim = proc.live.get (L::LimiterGr);
    bar (r.removeFromTop (22), "NEEDLE STRESS (groove)", juce::String (juce::roundToInt (juce::jmin (1.0f, stress / 0.3f) * 100.0f)) + " %", stress / 0.3f, colours::warn);
    bar (r.removeFromTop (22), "LATEST CRACKLE", crack <= -100.0f ? juce::String ("--") : juce::String (crack, 1) + " dBFS", (crack + 80.0f) / 60.0f, colours::cool);
    const float cut = proc.live.get (L::CutGr);
    bar (r.removeFromTop (22), "LATHE (highs held down)", juce::String (cut, 1) + " dB", -cut / 6.0f, cut < -0.1f ? colours::warn : colours::good);
    bar (r.removeFromTop (22), "SAFETY LIMITER", juce::String (lim, 1) + " dB", -lim / 6.0f, lim < -0.1f ? colours::warn : colours::good);
}

void BoomBapVinylEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::background);
    paintHeader (g);
    for (const auto& s : sections)
        drawPanelBox (g, s.bounds, s.title);
    paintLive (g, liveArea);
}
