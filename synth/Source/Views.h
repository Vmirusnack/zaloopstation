// Look and extra pictures of the Cosmix editor: colour palettes (two themes), rotary knob style, filter curve and envelope editors.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>

namespace cx
{
struct Palette
{
    juce::Colour bg, card, edge, text, dim;
    juce::Colour accent[5];   // 0 lime, 1 magenta, 2 orange, 3 cyan, 4 violet
};

inline const Palette& palette (int theme)
{
    static const Palette neon { juce::Colour (0xff0b0e13), juce::Colour (0xff141922), juce::Colour (0xff252c39), juce::Colour (0xffdde3ee), juce::Colour (0xff8a93a6),
        { juce::Colour (0xffb8ff2a), juce::Colour (0xffff2bd1), juce::Colour (0xffff9a2e), juce::Colour (0xff27e0ff), juce::Colour (0xffa35cff) } };
    static const Palette cyan { juce::Colour (0xff09111a), juce::Colour (0xff111b27), juce::Colour (0xff21344a), juce::Colour (0xffdde3ee), juce::Colour (0xff8a93a6),
        { juce::Colour (0xff3be8ff), juce::Colour (0xff6e8dff), juce::Colour (0xff2de2b6), juce::Colour (0xff8fdcff), juce::Colour (0xffa08cff) } };
    return theme == 1 ? cyan : neon;
}

// which accent colour a section uses
inline int accentFor (const juce::String& title)
{
    if (title == "OSC A" || title == "SUB / MIX" || title == "FILTER" || title == "FILTER ENVELOPE" || title == "FX 1") return 0;
    if (title == "OSC B" || title == "NOISE" || title == "FILTER 2 (SERIES)" || title == "ENVELOPE 3" || title == "LFO 2" || title == "FX 2") return 1;
    if (title == "OSC C" || title == "AMP ENVELOPE" || title == "DISTORTION" || title == "LFO 3") return 2;
    if (title == "PLAY" || title == "LFO 1" || title == "MODULATION MATRIX" || title == "FX 4") return 3;
    return 4;   // warp / FM, macros, FX 3
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff0e1219));
        setColour (juce::ComboBox::textColourId, juce::Colour (0xffdde3ee));
        setColour (juce::ComboBox::arrowColourId, juce::Colour (0xffdde3ee));
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff141922));
        setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xff8a93a6));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::TextButton::textColourOffId, juce::Colour (0xffdde3ee));
        setColour (juce::TextButton::textColourOnId, juce::Colour (0xffdde3ee));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto fill = s.findColour (juce::Slider::rotarySliderFillColourId);
        const float size = (float) juce::jmin (w, h), r = size * 0.5f - 3.0f;
        const float cxp = (float) x + (float) w * 0.5f, cyp = (float) y + (float) h * 0.5f;
        const float ang = a0 + pos * (a1 - a0);
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zero = bipolar ? a0 + (float) ((0.0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum())) * (a1 - a0) : a0;

        juce::Path track; track.addCentredArc (cxp, cyp, r, r, 0.0f, a0, a1, true);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.strokePath (track, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (std::fabs (ang - zero) > 0.01f)
        {
            juce::Path val; val.addCentredArc (cxp, cyp, r, r, 0.0f, juce::jmin (zero, ang), juce::jmax (zero, ang), true);
            g.setColour (fill.withAlpha (0.25f)); g.strokePath (val, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));   // glow
            g.setColour (fill);                   g.strokePath (val, juce::PathStrokeType (3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        const float br = r * 0.68f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b4458), cxp, cyp - br, juce::Colour (0xff1a202b), cxp, cyp + br, false));
        g.fillEllipse (cxp - br, cyp - br, br * 2.0f, br * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawEllipse (cxp - br, cyp - br, br * 2.0f, br * 2.0f, 1.0f);
        juce::Path tick; tick.addRoundedRectangle (-1.0f, -br + 2.0f, 2.0f, br * 0.45f, 1.0f);
        g.setColour (juce::Colours::white);
        g.fillPath (tick, juce::AffineTransform::rotation (ang).translated (cxp, cyp));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.0f)); }
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto b = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (b, 6.0f);
        g.setColour (box.findColour (juce::ComboBox::outlineColourId)); g.drawRoundedRectangle (b, 6.0f, 1.0f);
        juce::Path arrow; const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (0.8f)); g.fillPath (arrow);
    }
};

// Base of the little pictures: knows its accent colour and does the common drawing.
class Pic : public juce::Component, protected juce::Timer
{
public:
    juce::Colour accent { 0xffb8ff2a };
    ~Pic() override { stopTimer(); }
protected:
    void begin() { startTimerHz (20); }
    virtual float stamp() const = 0;
    void timerCallback() override { const float s = stamp(); if (s != last) { last = s; repaint(); } }
    float last = -12345.0f;
};

// Filter response picture; drag the dot: left/right = cutoff, up/down = resonance.
class FilterView : public Pic
{
public:
    // offIsZero: type 0 of the combo means "off" (second filter) and the remaining types are shifted by one
    FilterView (juce::AudioProcessorValueTreeState& a, const char* typeId, const char* cutId, const char* resId, bool offIsZero)
        : apvts (a), off0 (offIsZero), typeP (a.getParameter (typeId)), cutP (a.getParameter (cutId)), resP (a.getParameter (resId)) { begin(); }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0a0d12)); g.fillRoundedRectangle (b, 6.0f);
        const int t0 = (int) std::lround (typeP->convertFrom0to1 (typeP->getValue()));
        const bool off = off0 && t0 == 0;
        const int type = off ? 0 : (off0 ? t0 - 1 : t0);
        const float fc = cutP->convertFrom0to1 (cutP->getValue()), res = resP->convertFrom0to1 (resP->getValue());
        const float w = b.getWidth(), h = b.getHeight();
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        for (float f : { 100.0f, 1000.0f, 10000.0f }) { const float x = std::log (f / 20.0f) / std::log (1000.0f) * w; g.drawVerticalLine ((int) x, 0.0f, h); }
        auto Y = [&] (float db) { return h - (juce::jlimit (-48.0f, 18.0f, db) + 48.0f) / 66.0f * h; };
        juce::Path p; p.startNewSubPath (0.0f, h);
        for (float x = 0.0f; x <= w; x += 2.0f)
        {
            const float f = 20.0f * std::pow (1000.0f, x / w), m = off ? 1.0f : mag (type, fc, res, f);
            p.lineTo (x, Y (20.0f * std::log10 (juce::jmax (1.0e-4f, m))));
        }
        juce::Path area (p); area.lineTo (w, h); area.closeSubPath();
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (off ? 0.12f : 0.55f), 0.0f, 0.0f, accent.withAlpha (0.05f), 0.0f, h, false));
        g.fillPath (area);
        g.setColour (accent.withAlpha (off ? 0.3f : 1.0f)); g.strokePath (p, juce::PathStrokeType (2.0f));
        if (! off)
        {
            const float x = std::log (juce::jlimit (20.0f, 20000.0f, fc) / 20.0f) / std::log (1000.0f) * w;
            const float y = juce::jlimit (5.0f, h - 5.0f, Y (20.0f * std::log10 (juce::jmax (1.0e-4f, mag (type, fc, res, fc)))));
            g.setColour (accent.withAlpha (0.35f)); g.fillEllipse (x - 8.0f, y - 8.0f, 16.0f, 16.0f);
            g.setColour (juce::Colours::white); g.fillEllipse (x - 4.5f, y - 4.5f, 9.0f, 9.0f);
        }
        else { g.setColour (juce::Colours::white.withAlpha (0.5f)); g.setFont (juce::FontOptions (11.0f)); g.drawText ("Off", getLocalBounds(), juce::Justification::centred); }
    }

    void mouseDown (const juce::MouseEvent& e) override { if (off0 && (int) std::lround (typeP->convertFrom0to1 (typeP->getValue())) == 0) { active = false; return; } active = true; cutP->beginChangeGesture(); resP->beginChangeGesture(); set (e); }
    void mouseDrag (const juce::MouseEvent& e) override { if (active) set (e); }
    void mouseUp (const juce::MouseEvent&) override { if (active) { cutP->endChangeGesture(); resP->endChangeGesture(); } active = false; }

private:
    float stamp() const override { return typeP->getValue() * 3.1f + cutP->getValue() * 7.7f + resP->getValue() * 11.3f; }
    void set (const juce::MouseEvent& e)
    {
        const float x = juce::jlimit (0.0f, 1.0f, e.position.x / (float) juce::jmax (1, getWidth())), y = juce::jlimit (0.0f, 1.0f, e.position.y / (float) juce::jmax (1, getHeight()));
        cutP->setValueNotifyingHost (cutP->convertTo0to1 (20.0f * std::pow (1000.0f, x)));
        resP->setValueNotifyingHost (resP->convertTo0to1 (juce::jlimit (0.0f, 1.0f, 1.0f - y * 1.15f)));
    }
    // drawn response of the four filter types (a picture, not the exact DSP): 0 ladder 24, 1 ladder 12, 2 band, 3 high
    static float mag (int type, float fc, float res, float f)
    {
        const float w = f / fc;
        if (type == 2) { const float q = 0.6f + res * 9.0f; return (w / q) / std::hypot (1.0f - w * w, w / q); }
        const int n = type == 1 ? 2 : 4; const float k = (type == 1 ? 2.0f : 4.0f) * juce::jmin (res, 1.02f);
        float re = 1.0f, im = 0.0f;
        for (int i = 0; i < n; ++i) { const float nr = re - im * w, ni = re * w + im; re = nr; im = ni; }
        const float d = std::hypot (re + k, im);
        return type == 3 ? std::pow (w, (float) n) / d : 1.0f / d;
    }
    juce::AudioProcessorValueTreeState& apvts;
    bool off0, active = false;
    juce::RangedAudioParameter *typeP, *cutP, *resP;
};

// Envelope picture with draggable attack / decay+sustain / release points.
class EnvView : public Pic
{
public:
    EnvView (juce::AudioProcessorValueTreeState& a, const char* idA, const char* idD, const char* idS, const char* idR)
        : pa (a.getParameter (idA)), pd (a.getParameter (idD)), ps (a.getParameter (idS)), pr (a.getParameter (idR)) { begin(); }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff0a0d12)); g.fillRoundedRectangle (b, 6.0f);
        const Geo G = geo();
        const float w = b.getWidth() * 0.97f, h = b.getHeight(), pad = 8.0f;
        auto X = [&] (float x) { return 4.0f + x * w; };
        auto Y = [&] (float v) { return pad + (1.0f - v) * (h - 2.0f * pad); };
        juce::Path p; p.startNewSubPath (X (0.0f), Y (0.0f)); p.lineTo (X (G.xa), Y (1.0f));
        for (int i = 1; i <= 14; ++i) { const float f = i / 14.0f; p.lineTo (X (G.xa + (G.xd - G.xa) * f), Y (G.s + (1.0f - G.s) * std::exp (-4.6f * f * 0.85f))); }
        p.lineTo (X (G.xs), Y (G.s));
        for (int i = 1; i <= 14; ++i) { const float f = i / 14.0f; p.lineTo (X (G.xs + (G.xr - G.xs) * f), Y (G.s * std::exp (-4.6f * f * 0.85f))); }
        p.lineTo (X (G.xr), Y (0.0f));
        juce::Path area (p); area.closeSubPath();
        g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.55f), 0.0f, 0.0f, accent.withAlpha (0.05f), 0.0f, h, false)); g.fillPath (area);
        g.setColour (accent); g.strokePath (p, juce::PathStrokeType (2.0f));
        const float px[3] = { G.xa, G.xd, G.xr }, py[3] = { 1.0f, G.s, 0.0f };
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (accent.withAlpha (0.35f)); g.fillEllipse (X (px[i]) - 7.0f, Y (py[i]) - 7.0f, 14.0f, 14.0f);
            g.setColour (juce::Colours::white); g.fillEllipse (X (px[i]) - 4.0f, Y (py[i]) - 4.0f, 8.0f, 8.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const Geo G = geo();
        const float x = e.position.x / (float) juce::jmax (1, getWidth()) / 0.97f, y = e.position.y / (float) juce::jmax (1, getHeight());
        const float d[3] = { std::fabs (x - G.xa), std::fabs (x - G.xd) + std::fabs (y - (0.07f + (1.0f - G.s) * 0.86f)) * 0.2f, std::fabs (x - G.xr) };
        which = d[0] <= d[1] && d[0] <= d[2] ? 0 : d[1] <= d[2] ? 1 : 2;
        for (auto* q : { pa, pd, ps, pr }) q->beginChangeGesture();
        mouseDrag (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const Geo G = geo();
        const float x = juce::jlimit (0.0f, 1.0f, e.position.x / (float) juce::jmax (1, getWidth()) / 0.97f), y = juce::jlimit (0.0f, 1.0f, e.position.y / (float) juce::jmax (1, getHeight()));
        if (which == 0) setTime (pa, (x - 0.02f) / WA);
        else if (which == 1) { setTime (pd, (x - G.xa - 0.02f) / WD); ps->setValueNotifyingHost (ps->convertTo0to1 (juce::jlimit (0.0f, 1.0f, 1.0f - (y * getHeight() - 8.0f) / juce::jmax (1.0f, (float) getHeight() - 16.0f)))); }
        else setTime (pr, (x - G.xs - 0.02f) / WR);
    }
    void mouseUp (const juce::MouseEvent&) override { for (auto* q : { pa, pd, ps, pr }) q->endChangeGesture(); }

private:
    static constexpr float WA = 0.28f, WD = 0.28f, WH = 0.12f, WR = 0.28f;
    struct Geo { float xa, xd, xs, xr, s; };
    // times are shown on a log scale 1 ms .. 10 s
    static float tU (juce::RangedAudioParameter* p) { return juce::jlimit (0.0f, 1.0f, std::log (juce::jmax (0.001f, p->convertFrom0to1 (p->getValue())) / 0.001f) / std::log (10000.0f)); }
    static void setTime (juce::RangedAudioParameter* p, float u) { p->setValueNotifyingHost (p->convertTo0to1 (0.001f * std::pow (10000.0f, juce::jlimit (0.0f, 1.0f, u)))); }
    Geo geo() const
    {
        Geo G; G.s = ps->convertFrom0to1 (ps->getValue());
        G.xa = 0.02f + WA * tU (pa); G.xd = G.xa + 0.02f + WD * tU (pd); G.xs = G.xd + WH; G.xr = G.xs + 0.02f + WR * tU (pr);
        return G;
    }
    float stamp() const override { return pa->getValue() * 3.3f + pd->getValue() * 5.1f + ps->getValue() * 7.9f + pr->getValue() * 13.7f; }
    juce::RangedAudioParameter *pa, *pd, *ps, *pr;
    int which = 0;
};
}
