#include "PluginEditor.h"

// ---------------------------------------------------------------- wavetable picture
WtView::WtView (LoopSynthProcessor& p, const char* tableId, const char* posId)
    : proc (p), tableP (p.apvts.getRawParameterValue (tableId)), posP (p.apvts.getRawParameterValue (posId)),
      posParam (p.apvts.getParameter (posId))
{
    startTimerHz (15);
}

LfoDraw::LfoDraw (LoopSynthProcessor& p, int lfoIndex)
{
    const juce::String pre = "l" + juce::String (lfoIndex + 1) + "_";
    shapeP = p.apvts.getRawParameterValue (pre + "shape");
    for (int k = 0; k < ls::kLfoPts; ++k) ps[k] = p.apvts.getParameter (pre + "s" + juce::String (k + 1));
    startTimerHz (15);
}

void LfoDraw::timerCallback()
{
    bool dirty = false;
    const bool c = (int) shapeP->load() == 5; if (c != custom) { custom = c; dirty = true; }
    for (int k = 0; k < ls::kLfoPts; ++k) { const float v = ps[k]->convertFrom0to1 (ps[k]->getValue()); if (v != vals[k]) { vals[k] = v; dirty = true; } }
    if (dirty) repaint();
}

void LfoDraw::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff12131a)); g.fillRoundedRectangle (b, 4.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f)); g.drawLine (b.getX(), b.getCentreY(), b.getRight(), b.getCentreY());
    const float w = b.getWidth() / ls::kLfoPts;
    const auto col = accent.withAlpha (custom ? 1.0f : 0.25f);
    juce::Path line;
    for (int k = 0; k < ls::kLfoPts; ++k)
    {
        const float y = b.getCentreY() - vals[k] * (b.getHeight() * 0.5f - 3.0f), x = b.getX() + (k + 0.5f) * w;
        g.setColour (col.withAlpha (custom ? 0.35f : 0.1f)); g.fillRect (x - w * 0.35f, juce::jmin (y, b.getCentreY()), w * 0.7f, std::abs (y - b.getCentreY()));
        if (k == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
    }
    g.setColour (col); g.strokePath (line, juce::PathStrokeType (1.6f));
    if (! custom) { g.setColour (juce::Colours::white.withAlpha (0.5f)); g.setFont (juce::FontOptions (10.0f)); g.drawText ("Set shape to Custom, then draw here", getLocalBounds(), juce::Justification::centred); }
}

void LfoDraw::draw (const juce::MouseEvent& e)
{
    const int k = juce::jlimit (0, ls::kLfoPts - 1, (int) (e.position.x / (float) getWidth() * ls::kLfoPts));
    if (k != last) { if (last >= 0) ps[last]->endChangeGesture(); ps[k]->beginChangeGesture(); last = k; }
    const float v = juce::jlimit (-1.0f, 1.0f, 1.0f - 2.0f * e.position.y / (float) getHeight());
    ps[k]->setValueNotifyingHost (ps[k]->convertTo0to1 (v));
}

void WtView::timerCallback()
{
    const int t = (int) tableP->load();
    const float ps = posP->load();
    const ls::TSet* s = proc.tables().get (t);
    if (t != lastTable || ps != lastPos || s != lastSet) { lastTable = t; lastPos = ps; lastSet = s; repaint(); }
}

void WtView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff0e1016)); g.fillRoundedRectangle (b, 6.0f);
    const ls::TSet* ts = proc.tables().get ((int) tableP->load());
    if (ts == nullptr) return;
    const float pos = juce::jlimit (0.0f, 1.0f, posP->load());
    const int nf = ts->frames;
    const int shown = juce::jmin (nf, 48);
    auto area = b.reduced (8.0f, 6.0f);
    const float skewX = area.getWidth() * 0.10f, skewY = area.getHeight() * 0.34f;
    const float w = area.getWidth() - skewX, h = area.getHeight() - skewY;
    constexpr int pts = 110;
    const float cur = nf > 1 ? pos * (float) (nf - 1) : 0.0f;
    auto framePath = [&] (int f, float d)
    {
        juce::Path pa;
        const float ox = area.getX() + d * skewX, oy = area.getBottom() - (1.0f - d) * 0.0f - d * skewY - h * 0.5f;
        const float* src = ts->at (f, 0);
        for (int i = 0; i < pts; ++i)
        {
            const float v = src[(i * (ls::kTable - 1)) / (pts - 1)];
            const float x = ox + w * i / (float) (pts - 1), y = oy - v * h * 0.42f;
            if (i == 0) pa.startNewSubPath (x, y); else pa.lineTo (x, y);
        }
        return pa;
    };
    // back to front: last frame is furthest away
    for (int k = shown - 1; k >= 0; --k)
    {
        const int f = shown == 1 ? 0 : (int) std::lround (k * (nf - 1) / (double) (shown - 1));
        const float d = nf > 1 ? f / (float) (nf - 1) : 0.0f;
        const float near = std::fabs ((float) f - cur);
        g.setColour (accent.darker (0.5f).withAlpha (near < 0.5f ? 0.0f : 0.20f + 0.35f * (1.0f - d)));
        g.strokePath (framePath (f, d), juce::PathStrokeType (1.0f));
    }
    const int fa = (int) std::floor (cur), fb = juce::jmin (nf - 1, fa + 1);
    const float fr = cur - (float) fa;
    for (int pass = 0; pass < 2; ++pass)
    {
        const int f = pass == 0 ? fa : fb;
        if (pass == 1 && (fb == fa || fr < 0.02f)) break;
        const float d = nf > 1 ? f / (float) (nf - 1) : 0.0f;
        g.setColour (accent.brighter (0.7f).withAlpha (pass == 0 ? 1.0f - fr * 0.7f : 0.3f + fr * 0.7f));
        g.strokePath (framePath (f, d), juce::PathStrokeType (pass == 0 ? 2.0f : 1.6f));
    }
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.setFont (juce::FontOptions (10.5f));
    g.drawText (juce::String (ts->name) + "   frame " + juce::String (juce::jmin (nf, fa + 1)) + " / " + juce::String (nf),
                getLocalBounds().reduced (8, 4), juce::Justification::topLeft);
}

void WtView::setFromX (float x)
{
    const float v = juce::jlimit (0.0f, 1.0f, (x - 8.0f) / juce::jmax (1.0f, (float) getWidth() - 16.0f));
    posParam->setValueNotifyingHost (posParam->convertTo0to1 (v));
}
void WtView::mouseDown (const juce::MouseEvent& e) { posParam->beginChangeGesture(); setFromX (e.position.x); }
void WtView::mouseDrag (const juce::MouseEvent& e) { setFromX (e.position.x); }
void WtView::mouseUp (const juce::MouseEvent&) { posParam->endChangeGesture(); }

// ---------------------------------------------------------------- editor
LoopSynthEditor::Knob* LoopSynthEditor::addKnob (Section& s, const char* id, const char* text)
{
    auto k = std::make_unique<Knob>();
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 62, 15);
    k->slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffb28cff));
    k->slider.setColour (juce::Slider::thumbColourId, juce::Colour (0xffe6d8ff));
    k->label.setText (text, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (juce::FontOptions (11.0f));
    k->label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    addAndMakeVisible (k->slider); addAndMakeVisible (k->label);
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
    auto* raw = k.get();
    knobs.push_back (std::move (k));
    s.knobs.push_back (raw);
    return raw;
}

LoopSynthEditor::Combo* LoopSynthEditor::addCombo (Section& s, const juce::String& id, const char* text)
{
    auto c = std::make_unique<Combo>();
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
        c->box.addItemList (p->choices, 1);
    c->label.setText (text, juce::dontSendNotification);
    c->label.setJustificationType (juce::Justification::centredLeft);
    c->label.setFont (juce::FontOptions (11.0f));
    c->label.setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.7f));
    addAndMakeVisible (c->box); addAndMakeVisible (c->label);
    c->att = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, id, c->box);
    auto* raw = c.get();
    combos.push_back (std::move (c));
    s.combos.push_back (raw);
    return raw;
}

LoopSynthEditor::Toggle* LoopSynthEditor::addToggle (Section& s, const juce::String& id, const char* text)
{
    auto t = std::make_unique<Toggle>();
    t->button.setButtonText (text);
    addAndMakeVisible (t->button);
    t->att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, t->button);
    auto* raw = t.get();
    toggles.push_back (std::move (t));
    s.toggles.push_back (raw);
    return raw;
}

void LoopSynthEditor::addExtra (Section& s, std::unique_ptr<cx::Pic> p)
{
    addAndMakeVisible (*p); s.extra = p.get(); pics.push_back (std::move (p));
}

LoopSynthEditor::LoopSynthEditor (LoopSynthProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&look);
    theme = (int) proc.apvts.state.getProperty ("cxTheme", 0) == 1 ? 1 : 0;
    auto newSection = [&] (const char* name, int pg) -> Section&
    {
        sections.push_back (std::make_unique<Section>()); auto& s = *sections.back(); s.title = name; s.page = pg; return s;
    };

    // ---- page 0: sound
    int oscIdx = 0;
    auto osc = [&] (const char* name, const char* t, const char* ps, const char* oc, const char* fn, const char* lv, const char* un, const char* dt, const char* sp)
    {
        auto& s = newSection (name, 0); s.osc = oscIdx++;
        addCombo (s, t, "Table");
        auto v = std::make_unique<WtView> (proc, t, ps); addAndMakeVisible (*v); s.view = v.get(); views.push_back (std::move (v));
        auto b = std::make_unique<juce::TextButton> ("Load .wav…"); addAndMakeVisible (*b); s.load = b.get();
        b->setTooltip ("Load a wavetable .wav (Serum format works: 2048 samples per frame, up to 256 frames) into the selected User table");
        const int idx = s.osc; b->onClick = [this, idx] { loadTable (idx); }; buttons.push_back (std::move (b));
        auto l = std::make_unique<juce::Label>(); l->setFont (juce::FontOptions (10.5f)); l->setColour (juce::Label::textColourId, juce::Colours::white.withAlpha (0.55f));
        addAndMakeVisible (*l); s.tname = l.get(); labels.push_back (std::move (l));
        addKnob (s, ps, "Position"); addKnob (s, lv, "Level"); addKnob (s, oc, "Octave"); addKnob (s, fn, "Fine");
        addKnob (s, un, "Unison"); addKnob (s, dt, "Detune"); addKnob (s, sp, "Spread");
    };
    osc ("OSC A", "a_table", "a_pos", "a_oct", "a_fine", "a_level", "a_uni", "a_det", "a_spread");
    osc ("OSC B", "b_table", "b_pos", "b_oct", "b_fine", "b_level", "b_uni", "b_det", "b_spread");
    osc ("OSC C", "c_table", "c_pos", "c_oct", "c_fine", "c_level", "c_uni", "c_det", "c_spread");

    { auto& s = newSection ("WARP / FM", 0);
      addCombo (s, "a_warpm", "A warp"); addCombo (s, "b_warpm", "B warp"); addCombo (s, "c_warpm", "C warp");
      addKnob (s, "a_warp", "A amount"); addKnob (s, "b_warp", "B amount"); addKnob (s, "c_warp", "C amount"); addKnob (s, "fm", "FM B>A"); }

    { auto& s = newSection ("NOISE", 0);
      addCombo (s, "ntype", "Type");
      addKnob (s, "noise", "Level"); addKnob (s, "ntone", "Tone"); addKnob (s, "nwidth", "Width"); }

    { auto& s = newSection ("SUB / MIX", 0);
      addCombo (s, "subshape", "Shape"); addCombo (s, "suboct", "Oct");
      addKnob (s, "sub", "Sub"); addKnob (s, "rnd", "Rand phase"); addKnob (s, "master", "Master"); }

    { auto& s = newSection ("FILTER", 0);
      addCombo (s, "ftype", "Type");
      addExtra (s, std::make_unique<cx::FilterView> (proc.apvts, "ftype", "cut", "res", false));
      addKnob (s, "cut", "Cutoff"); addKnob (s, "res", "Resonance"); addKnob (s, "fdrive", "Drive"); addKnob (s, "fenv", "Env amount"); }

    { auto& s = newSection ("FILTER 2 (SERIES)", 0);
      addCombo (s, "f2type", "Type");
      addExtra (s, std::make_unique<cx::FilterView> (proc.apvts, "f2type", "f2cut", "f2res", true));
      addKnob (s, "f2cut", "Cutoff"); addKnob (s, "f2res", "Resonance"); }

    { auto& s = newSection ("FILTER ENVELOPE", 0);
      addExtra (s, std::make_unique<cx::EnvView> (proc.apvts, "fa", "fd", "fs", "fr"));
      addKnob (s, "fa", "Attack"); addKnob (s, "fd", "Decay"); addKnob (s, "fs", "Sustain"); addKnob (s, "fr", "Release"); }

    { auto& s = newSection ("AMP ENVELOPE", 0);
      addExtra (s, std::make_unique<cx::EnvView> (proc.apvts, "aa", "ad", "as", "ar"));
      addKnob (s, "aa", "Attack"); addKnob (s, "ad", "Decay"); addKnob (s, "as", "Sustain"); addKnob (s, "ar", "Release"); }

    { auto& s = newSection ("PLAY", 0);
      addToggle (s, "mono", "Mono");
      addKnob (s, "glide", "Glide"); addKnob (s, "bend", "Bend range"); addKnob (s, "vel", "Velocity");
      addKnob (s, "fkey", "Filter key"); addKnob (s, "poslenv", "Pos by env"); }

    { auto& s = newSection ("DISTORTION", 0);
      addCombo (s, "dtype", "Type");
      addKnob (s, "dist", "Amount"); }

    // ---- page 1: modulation
    for (int i = 1; i <= 3; ++i)
    {
        auto& s = newSection (("LFO " + juce::String (i)).toRawUTF8(), 1);
        const juce::String pre = "l" + juce::String (i) + "_";
        addCombo (s, pre + "shape", "Shape");
        addToggle (s, pre + "sync", "Tempo sync");
        addCombo (s, pre + "div", "Rate");
        addKnob (s, pre + "rate", "Hz (free)");
        auto lv = std::make_unique<LfoDraw> (proc, i - 1); addAndMakeVisible (*lv); s.lfoView = lv.get(); lfoViews.push_back (std::move (lv));
    }
    { auto& s = newSection ("ENVELOPE 3", 1);
      addExtra (s, std::make_unique<cx::EnvView> (proc.apvts, "e3a", "e3d", "e3s", "e3r"));
      addKnob (s, "e3a", "Attack"); addKnob (s, "e3d", "Decay"); addKnob (s, "e3s", "Sustain"); addKnob (s, "e3r", "Release"); }
    { auto& s = newSection ("MACROS", 1);
      addKnob (s, "mac1", "Macro 1"); addKnob (s, "mac2", "Macro 2"); addKnob (s, "mac3", "Macro 3"); addKnob (s, "mac4", "Macro 4"); }
    {
        auto& s = newSection ("MODULATION MATRIX", 1);
        for (int i = 1; i <= 8; ++i)
        {
            const juce::String pre = "m" + juce::String (i) + "_";
            auto* a = addCombo (s, pre + "src", "");
            auto* d = addCombo (s, pre + "dst", "");
            auto* k = addKnob (s, pre + "amt", "");
            k->slider.setSliderStyle (juce::Slider::LinearHorizontal);
            k->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 18);
            s.knobs.pop_back();            // laid out by hand below
            matrix.push_back ({ a, d, k });
            s.combos.pop_back (); s.combos.pop_back();
        }
    }

    // ---- page 2: effect rack (four slots; the four knobs change meaning with the effect type)
    for (int i = 0; i < ls::kRackSlots; ++i)
    {
        auto& s = newSection (("FX " + juce::String (i + 1)).toRawUTF8(), 2); s.fx = i;
        const juce::String pre = "fx" + juce::String (i + 1) + "_";
        auto* c = addCombo (s, pre + "type", "Type");
        c->box.onChange = [this] { refreshFx(); };
        for (int k = 1; k <= 4; ++k) addKnob (s, pre + "p" + juce::String (k), "-");
    }

    title.setText ("COSMIX", juce::dontSendNotification);
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, juce::Colour (0xffd9c6ff));
    addAndMakeVisible (title);

    for (auto* b : { &tabSound, &tabMod, &tabFx }) { addAndMakeVisible (*b); b->setClickingTogglesState (false); }
    tabSound.onClick = [this] { showPage (0); };
    tabMod.onClick = [this] { showPage (1); };
    tabFx.onClick = [this] { showPage (2); };

    for (int i = 0; i < proc.getNumPrograms(); ++i) presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);

    themeBtn.onClick = [this]
    {
        theme = 1 - theme; proc.apvts.state.setProperty ("cxTheme", theme, nullptr); applyTheme();
    };
    addAndMakeVisible (themeBtn);

    setSize (1120, 800);
    applyTheme();
    showPage (0);
    refreshNames();
}

void LoopSynthEditor::refreshNames()
{
    for (auto& s : sections)
        if (s->tname != nullptr)
        {
            const juce::String id = s->osc == 0 ? "a_table" : s->osc == 1 ? "b_table" : "c_table";
            const int t = (int) *proc.apvts.getRawParameterValue (id);
            s->tname->setText (t >= ls::kSets ? (proc.wavetableName (t - ls::kSets).isEmpty() ? "(empty: press Load .wav)" : proc.wavetableName (t - ls::kSets)) : juce::String(), juce::dontSendNotification);
        }
}

void LoopSynthEditor::showPage (int pg)
{
    page = pg;
    const auto& pal = cx::palette (theme);
    const juce::Colour on0 = pal.accent[4].darker (0.6f), off0 = pal.card;
    tabSound.setColour (juce::TextButton::buttonColourId, pg == 0 ? on0 : off0);
    tabMod.setColour (juce::TextButton::buttonColourId, pg == 1 ? on0 : off0);
    tabFx.setColour (juce::TextButton::buttonColourId, pg == 2 ? on0 : off0);
    for (auto& s : sections)
    {
        const bool on = s->page == pg;
        for (auto* k : s->knobs) { k->slider.setVisible (on); k->label.setVisible (on); }
        for (auto* c : s->combos) { c->box.setVisible (on); c->label.setVisible (on); }
        for (auto* t : s->toggles) t->button.setVisible (on);
        if (s->view) s->view->setVisible (on);
        if (s->lfoView) s->lfoView->setVisible (on);
        if (s->extra) s->extra->setVisible (on);
        if (s->load) s->load->setVisible (on);
        if (s->tname) s->tname->setVisible (on);
    }
    for (auto& m : matrix) { m.src->box.setVisible (pg == 1); m.dst->box.setVisible (pg == 1); m.amt->slider.setVisible (pg == 1); m.src->label.setVisible (false); m.dst->label.setVisible (false); m.amt->label.setVisible (false); }
    refreshFx();
    resized(); repaint();
}

// colours of the whole editor follow the theme (Neon / Cyan); every section has its own accent colour
void LoopSynthEditor::applyTheme()
{
    const auto& pal = cx::palette (theme);
    themeBtn.setButtonText (theme == 0 ? "Neon" : "Cyan");
    title.setColour (juce::Label::textColourId, pal.accent[0]);
    for (auto& s : sections)
    {
        s->accentIdx = s->fx >= 0 ? (s->fx == 0 ? 0 : s->fx == 1 ? 1 : s->fx == 2 ? 4 : 3) : cx::accentFor (s->title);
        const auto col = pal.accent[s->accentIdx];
        for (auto* k : s->knobs) { k->slider.setColour (juce::Slider::rotarySliderFillColourId, col); k->slider.setColour (juce::Slider::thumbColourId, col); k->label.setColour (juce::Label::textColourId, pal.text); }
        for (auto* c : s->combos) { c->box.setColour (juce::ComboBox::outlineColourId, col.withAlpha (0.55f)); c->label.setColour (juce::Label::textColourId, pal.dim); }
        for (auto* t : s->toggles) t->button.setColour (juce::ToggleButton::tickColourId, col);
        if (s->view) s->view->accent = col;
        if (s->lfoView) s->lfoView->accent = col;
        if (s->extra) s->extra->accent = col;
        if (s->view) s->view->repaint();
        if (s->lfoView) s->lfoView->repaint();
        if (s->extra) s->extra->repaint();
    }
    for (auto& m : matrix)
    {
        m.src->box.setColour (juce::ComboBox::outlineColourId, pal.accent[3].withAlpha (0.55f));
        m.dst->box.setColour (juce::ComboBox::outlineColourId, pal.accent[3].withAlpha (0.55f));
        m.amt->slider.setColour (juce::Slider::rotarySliderFillColourId, pal.accent[3]);
    }
    presetBox.setColour (juce::ComboBox::outlineColourId, pal.accent[0].withAlpha (0.6f));
    themeBtn.setColour (juce::TextButton::buttonColourId, pal.card);
    for (auto* b : { &tabSound, &tabMod, &tabFx }) b->setColour (juce::TextButton::buttonColourId, pal.card);
    repaint();
}

// the four knobs of an FX slot are named, ranged and shown per effect type
void LoopSynthEditor::refreshFx()
{
    for (auto& s : sections)
    {
        if (s->fx < 0) continue;
        const int type = (int) *proc.apvts.getRawParameterValue ("fx" + juce::String (s->fx + 1) + "_type");
        const auto& d = ls::rackDef (type);
        for (int k = 0; k < 4; ++k)
        {
            auto* kn = s->knobs[(size_t) k];
            const bool used = k < d.n;
            kn->label.setText (used ? d.k[k].label : "", juce::dontSendNotification);
            const bool vis = used && s->page == page;
            kn->slider.setVisible (vis); kn->label.setVisible (vis);
            if (used)
            {
                const auto rk = d.k[k];
                kn->slider.textFromValueFunction = [rk] (double v) { const float x = ls::rackMap (rk, (float) v); return juce::String (x, x >= 100.f ? 0 : x >= 10.f ? 1 : 2); };
                kn->slider.updateText();
            }
        }
    }
}

void LoopSynthEditor::loadTable (int osc)
{
    const juce::String tid = osc == 0 ? "a_table" : osc == 1 ? "b_table" : "c_table";
    int cur = (int) *proc.apvts.getRawParameterValue (tid) - ls::kSets, slot = cur;
    if (slot < 0)
    {
        slot = 0;
        for (int i = 0; i < ls::kCustom; ++i) if (! proc.tables().hasCustom (i)) { slot = i; break; }
    }
    chooser = std::make_unique<juce::FileChooser> ("Load a wavetable", juce::File(), "*.wav;*.WAV");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this, slot, tid] (const juce::FileChooser& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            juce::MemoryBlock mb;
            juce::String err;
            if (! f.loadFileAsData (mb)) err = "Could not read the file";
            else proc.loadWavetable (slot, mb.getData(), mb.getSize(), f.getFileNameWithoutExtension().substring (0, 24), err);
            if (err.isNotEmpty()) { juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Wavetable", err); return; }
            if (auto* prm = proc.apvts.getParameter (tid))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->convertTo0to1 ((float) (ls::kSets + slot)));
                prm->endChangeGesture();
            }
            refreshNames();
        });
}

void LoopSynthEditor::paint (juce::Graphics& g)
{
    const auto& pal = cx::palette (theme);
    g.fillAll (pal.bg);
    for (auto& s : sections)
    {
        if (s->page != page) continue;
        const auto col = pal.accent[s->accentIdx];
        g.setColour (pal.card);
        g.fillRoundedRectangle (s->area.toFloat(), 10.0f);
        g.setColour (col.withAlpha (0.28f));
        g.drawRoundedRectangle (s->area.toFloat().reduced (0.5f), 10.0f, 1.0f);
        juce::Path tri; const float tx = (float) s->area.getX() + 12.0f, ty = (float) s->area.getY() + 9.0f;
        tri.addTriangle (tx, ty, tx + 9.0f, ty, tx + 4.5f, ty + 7.0f);
        g.setColour (col.withAlpha (0.35f)); g.fillPath (tri, juce::AffineTransform::scale (1.5f, 1.5f, tx + 4.5f, ty + 3.5f));
        g.setColour (col); g.fillPath (tri);
        g.setColour (pal.text);
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (s->title, s->area.withHeight (22).withTrimmedLeft (28), juce::Justification::centredLeft);
    }
    if (page == 1)
    {
        g.setColour (juce::Colours::white.withAlpha (0.45f)); g.setFont (juce::FontOptions (10.5f));
        for (auto& s : sections)
            if (s->title == "MODULATION MATRIX")
            {
                const int y = s->area.getY() + 24;
                g.drawText ("Source", juce::Rectangle<int> (s->area.getX() + 12, y, 200, 14), juce::Justification::centredLeft);
                g.drawText ("Destination", juce::Rectangle<int> (s->area.getX() + 12 + 210, y, 200, 14), juce::Justification::centredLeft);
                g.drawText ("Amount", juce::Rectangle<int> (s->area.getX() + 12 + 434, y, 200, 14), juce::Justification::centredLeft);
            }
    }
}

void LoopSynthEditor::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto top = r.removeFromTop (34);
    title.setBounds (top.removeFromLeft (170));
    tabSound.setBounds (top.removeFromLeft (90).reduced (0, 4)); top.removeFromLeft (4);
    tabMod.setBounds (top.removeFromLeft (130).reduced (0, 4)); top.removeFromLeft (4);
    tabFx.setBounds (top.removeFromLeft (70).reduced (0, 4));
    themeBtn.setBounds (top.removeFromRight (70).reduced (0, 4)); top.removeFromRight (6);
    presetBox.setBounds (top.removeFromRight (240).reduced (0, 4));
    r.removeFromTop (6);

    auto layoutSection = [&] (Section& s)
    {
        auto inner = s.area.reduced (8, 0).withTrimmedTop (22).withTrimmedBottom (4);
        if (s.extra != nullptr)
        {
            for (auto* c : s.combos)
            {
                auto line = inner.removeFromTop (22);
                c->label.setBounds (line.removeFromLeft (38)); c->box.setBounds (line);
                inner.removeFromTop (4);
            }
            s.extra->setBounds (inner.removeFromTop (juce::jlimit (40, 84, inner.getHeight() - 96)));
            inner.removeFromTop (4);
        }
        else if (s.view != nullptr)
        {
            auto line = inner.removeFromTop (22);
            s.load->setBounds (line.removeFromRight (84));
            line.removeFromRight (6);
            s.tname->setBounds (line.removeFromRight (150));
            auto* c = s.combos.front();
            c->label.setBounds (line.removeFromLeft (38)); c->box.setBounds (line);
            inner.removeFromTop (4);
            s.view->setBounds (inner.removeFromTop (juce::jmax (80, inner.getHeight() - 160)));
            inner.removeFromTop (4);
        }
        else
        {
            for (auto* c : s.combos)
            {
                auto line = inner.removeFromTop (22);
                c->label.setBounds (line.removeFromLeft (38));
                c->box.setBounds (line);
                inner.removeFromTop (4);
            }
        }
        for (auto* t : s.toggles) { t->button.setBounds (inner.removeFromTop (22)); inner.removeFromTop (2); }
        const int n = (int) s.knobs.size();
        if (n > 0)
        {
            const int perRow = n > 4 ? (n + 1) / 2 : n;
            const int rows = (n + perRow - 1) / perRow;
            const int cellW = inner.getWidth() / perRow, cellH = inner.getHeight() / rows;
            for (int k = 0; k < n; ++k)
            {
                auto cell = juce::Rectangle<int> (inner.getX() + (k % perRow) * cellW, inner.getY() + (k / perRow) * cellH, cellW, cellH);
                s.knobs[(size_t) k]->label.setBounds (cell.removeFromTop (14));
                s.knobs[(size_t) k]->slider.setBounds (cell);
            }
        }
    };

    if (page == 0)
    {
        // row 0: OSC A, OSC B (with the table pictures); row 1: sub, filter, filter env; row 2: amp env, play, distortion
        const int h0 = 300, h = (r.getHeight() - h0 - 16) / 2;
        // OSC A, B, C | warp/FM, noise, sub/mix, filter, filter 2 | filter env, amp env, play, distortion
        constexpr int nSec = 12;
        const int rowOf[nSec] = { 0, 0, 0, 1, 1, 1, 1, 1, 2, 2, 2, 2 };
        const int colsOf[nSec] = { 2, 2, 2, 2, 1, 1, 3, 2, 2, 2, 2, 1 };
        const int rowY[3] = { r.getY(), r.getY() + h0 + 8, r.getY() + h0 + h + 16 };
        const int rowH[3] = { h0, h, h };
        int usedW[3] = { 0, 0, 0 }, totalW[3] = { 0, 0, 0 };
        int idx = 0;
        for (auto& s : sections) if (s->page == 0) { totalW[rowOf[idx]] += colsOf[idx]; ++idx; }
        idx = 0;
        for (auto& s : sections)
        {
            if (s->page != 0) continue;
            const int row = rowOf[idx];
            const int w = (r.getWidth() - 8 * ((int) std::count (rowOf, rowOf + nSec, row) - 1)) * colsOf[idx] / totalW[row];
            s->area = { r.getX() + usedW[row], rowY[row], w, rowH[row] };
            usedW[row] += w + 8;
            layoutSection (*s);
            ++idx;
        }
    }
    else if (page == 2)
    {
        const int w = (r.getWidth() - 3 * 8) / 4;
        int x = r.getX(), n = 0;
        for (auto& s : sections)
        {
            if (s->page != 2) continue;
            s->area = { x, r.getY(), w, 290 }; x += w + 8; ++n;
            layoutSection (*s);
        }
    }
    else
    {
        const int hl = 200;
        int x = r.getX(); const int w = (r.getWidth() - 16) / 3;
        for (auto& s : sections)
        {
            if (s->page != 1) continue;
            if (s->title == "ENVELOPE 3" || s->title == "MACROS")
            {
                const bool env = s->title == "ENVELOPE 3";
                const int hh = 176, ww = env ? (r.getWidth() - 8) / 2 : (r.getWidth() - 8) / 2;
                s->area = { r.getX() + (env ? 0 : ww + 8), r.getY() + hl + 8, ww, hh };
                auto inner = s->area.reduced (8, 0).withTrimmedTop (22).withTrimmedBottom (4);
                if (s->extra != nullptr) { s->extra->setBounds (inner.removeFromTop (70)); inner.removeFromTop (4); }
                const int n = (int) s->knobs.size(), cw = inner.getWidth() / juce::jmax (1, n);
                for (int k = 0; k < n; ++k)
                {
                    auto cell = juce::Rectangle<int> (inner.getX() + k * cw, inner.getY(), cw, inner.getHeight());
                    s->knobs[(size_t) k]->label.setBounds (cell.removeFromTop (14)); s->knobs[(size_t) k]->slider.setBounds (cell);
                }
            }
            else if (s->title.startsWith ("LFO"))
            {
                s->area = { x, r.getY(), w, hl }; x += w + 8;
                auto inner = s->area.reduced (8, 0).withTrimmedTop (22).withTrimmedBottom (4);
                auto c0 = s->combos[0]; auto line = inner.removeFromTop (22); c0->label.setBounds (line.removeFromLeft (42)); c0->box.setBounds (line); inner.removeFromTop (6);
                s->toggles[0]->button.setBounds (inner.removeFromTop (22)); inner.removeFromTop (4);
                auto c1 = s->combos[1]; line = inner.removeFromTop (22); c1->label.setBounds (line.removeFromLeft (42)); c1->box.setBounds (line); inner.removeFromTop (6);
                auto cell = inner.removeFromLeft (110);
                s->knobs[0]->label.setBounds (cell.removeFromTop (14)); s->knobs[0]->slider.setBounds (cell);
                inner.removeFromLeft (8); s->lfoView->setBounds (inner.reduced (0, 6));
            }
            else
            {
                s->area = { r.getX(), r.getY() + hl + 8 + 176 + 8, r.getWidth(), 8 * 34 + 58 };
                auto rows = s->area.withTrimmedTop (42).reduced (12, 0);
                for (auto& m : matrix)
                {
                    auto line = rows.removeFromTop (34).reduced (0, 3);
                    m.src->box.setBounds (line.removeFromLeft (200)); line.removeFromLeft (10);
                    m.dst->box.setBounds (line.removeFromLeft (210)); line.removeFromLeft (14);
                    m.amt->slider.setBounds (line.removeFromLeft (juce::jmin (420, line.getWidth())));
                }
            }
        }
    }
}
