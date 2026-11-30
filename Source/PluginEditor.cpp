#include "PluginEditor.h"

namespace ui
{
// =============================================================================================
LookAndFeel::LookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, background);
    setColour (juce::Label::textColourId, text);
    setColour (juce::Slider::textBoxTextColourId, textDim);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, panelLight);
    setColour (juce::ComboBox::backgroundColourId, panelLight);
    setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::arrowColourId, textDim);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.8f));
    setColour (juce::PopupMenu::headerTextColourId, accent);
    setColour (juce::ToggleButton::textColourId, text);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float lineW = juce::jmax (2.5f, radius * 0.14f);
    const float arcR = radius - lineW * 0.5f;
    const float angle = start + pos * (end - start);

    juce::Path track;
    track.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour (s.findColour (juce::Slider::rotarySliderOutlineColourId));
    g.strokePath (track, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // bipolare Regler (z. B. Tone) starten in der Mitte
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? (start + end) * 0.5f : start;
    juce::Path value;
    value.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId).withAlpha (s.isEnabled() ? 1.0f : 0.3f));
    g.strokePath (value, juce::PathStrokeType (lineW, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float knobR = arcR - lineW * 1.4f;
    g.setColour (panelLight);
    g.fillEllipse (centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f);
    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -knobR, 3.0f, knobR * 0.55f, 1.5f);
    g.setColour (text);
    g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre));
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const bool on = b.getToggleState();
    const auto onColour = b.findColour (juce::ToggleButton::tickColourId);
    g.setColour (on ? onColour : (highlighted ? panelLight.brighter (0.1f) : panelLight));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? juce::Colours::black : text);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (juce::FontOptions (12.0f));
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    return l;
}

// =============================================================================================
Knob::Knob()
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 16);
    slider.setPopupDisplayEnabled (false, false, nullptr);
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    label.setColour (juce::Label::textColourId, textDim);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (slider);
    addAndMakeVisible (label);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (16));
    slider.setBounds (r);
}

// =============================================================================================
CrossoverView::CrossoverView (DistortionBankProcessor& p) : proc (p)
{
    startTimerHz (30);
}

float CrossoverView::freqToX (float f) const
{
    const float t = std::log (f / 20.0f) / std::log (1000.0f);
    return t * (float) getWidth();
}

float CrossoverView::xToFreq (float x) const
{
    return 20.0f * std::pow (1000.0f, juce::jlimit (0.0f, 1.0f, x / (float) getWidth()));
}

int CrossoverView::numBands() const
{
    return juce::roundToInt (proc.apvts.getRawParameterValue (ids::numBands)->load());
}

float CrossoverView::crossover (int i) const
{
    return proc.apvts.getRawParameterValue (ids::crossover (i))->load();
}

void CrossoverView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 6.0f);

    // Frequenzraster
    g.setFont (juce::FontOptions (11.0f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = freqToX (f);
        g.setColour (panelLight);
        g.drawVerticalLine ((int) x, 0.0f, r.getBottom());
        g.setColour (textDim.withAlpha (0.6f));
        g.drawText (f >= 1000.0f ? juce::String ((int) (f / 1000.0f)) + "k" : juce::String ((int) f), (int) x + 3, (int) r.getBottom() - 16, 40, 14, juce::Justification::left);
    }

    const int nb = numBands();
    std::array<float, dbank::kMaxBands - 1> xo {};
    for (int i = 0; i < dbank::kMaxBands - 1; ++i) xo[(size_t) i] = crossover (i);
    const auto sorted = dbank::Engine::sanitizeCrossovers (xo, 96000.0);

    for (int b = 0; b < nb; ++b)
    {
        const float x0 = b == 0 ? 0.0f : freqToX (sorted[(size_t) b - 1]);
        const float x1 = b == nb - 1 ? r.getRight() : freqToX (sorted[(size_t) b]);
        auto area = juce::Rectangle<float> (x0, 0.0f, x1 - x0, r.getHeight());
        const auto col = bandColour (b);
        g.setColour (col.withAlpha (b == selectedBand ? 0.22f : 0.08f));
        g.fillRect (area);

        // Pegelanzeige des Bandes
        const float lvl = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (proc.getBandLevel (b), -60.0f) + 60.0f) / 60.0f);
        g.setColour (col.withAlpha (0.55f));
        g.fillRect (area.withTop (area.getBottom() - lvl * (area.getHeight() - 30.0f)).reduced (6.0f, 0.0f).withTrimmedBottom (18.0f));

        g.setColour (b == selectedBand ? col : text.withAlpha (0.7f));
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText ("Band " + juce::String (b + 1), area.reduced (8.0f, 6.0f).removeFromTop (16.0f), juce::Justification::left, true);
    }

    for (int i = 0; i < nb - 1; ++i)
    {
        const float x = freqToX (sorted[(size_t) i]);
        g.setColour (dragging == i ? accent : text.withAlpha (0.8f));
        g.fillRect (x - 1.0f, 0.0f, 2.0f, r.getHeight());
        g.fillEllipse (x - 5.0f, r.getHeight() * 0.5f - 5.0f, 10.0f, 10.0f);
        const float f = sorted[(size_t) i];
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (f >= 1000.0f ? juce::String (f / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz",
                    (int) x + 6, (int) (r.getHeight() * 0.5f) - 20, 70, 14, juce::Justification::left);
    }
}

int CrossoverView::hitCrossover (float x) const
{
    const int nb = numBands();
    for (int i = 0; i < nb - 1; ++i)
        if (std::abs (freqToX (crossover (i)) - x) < 7.0f)
            return i;
    return -1;
}

void CrossoverView::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (hitCrossover ((float) e.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
}

void CrossoverView::mouseDown (const juce::MouseEvent& e)
{
    dragging = hitCrossover ((float) e.x);
    if (dragging >= 0)
    {
        if (auto* p = proc.apvts.getParameter (ids::crossover (dragging)))
            p->beginChangeGesture();
        return;
    }
    // Band auswählen
    const int nb = numBands();
    const float f = xToFreq ((float) e.x);
    int b = 0;
    while (b < nb - 1 && f > crossover (b)) ++b;
    selectedBand = b;
    if (onBandSelected) onBandSelected (b);
    repaint();
}

void CrossoverView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging < 0) return;
    float f = xToFreq ((float) e.x);
    // Reihenfolge der Crossover beibehalten
    if (dragging > 0) f = juce::jmax (f, crossover (dragging - 1) * 1.25f);
    if (dragging < numBands() - 2) f = juce::jmin (f, crossover (dragging + 1) / 1.25f);
    if (auto* p = proc.apvts.getParameter (ids::crossover (dragging)))
        p->setValueNotifyingHost (p->convertTo0to1 (f));
}

void CrossoverView::mouseUp (const juce::MouseEvent&)
{
    if (dragging >= 0)
        if (auto* p = proc.apvts.getParameter (ids::crossover (dragging)))
            p->endChangeGesture();
    dragging = -1;
}

// =============================================================================================
SlotPanel::SlotPanel (DistortionBankProcessor& p) : proc (p)
{
    // Effektliste nach Kategorien gruppiert; Item-ID = Registry-Index + 1
    const auto& reg = dbank::getEffectRegistry();
    typeBox.addItem (reg[0].name, 1);
    for (auto cat : { dbank::Category::Colour, dbank::Category::Clip, dbank::Category::Shape, dbank::Category::LoFi,
                      dbank::Category::Experimental, dbank::Category::Motion, dbank::Category::Filter, dbank::Category::Dynamics })
    {
        typeBox.addSectionHeading (dbank::categoryName (cat));
        for (size_t i = 1; i < reg.size(); ++i)
            if (reg[i].category == cat)
                typeBox.addItem (reg[i].name, (int) i + 1);
    }
    typeBox.onChange = [this] { typeChosenByUser(); };
    addAndMakeVisible (typeBox);

    title.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, textDim);
    addAndMakeVisible (title);
    category.setFont (juce::FontOptions (11.0f));
    category.setJustificationType (juce::Justification::right);
    category.setColour (juce::Label::textColourId, textDim);
    addAndMakeVisible (category);

    for (auto& k : knobs) addAndMakeVisible (k);
    knobs[3].setLabel ("Tone");
    knobs[4].setLabel ("Mix");
}

void SlotPanel::attach (int band, int slot)
{
    bandIndex = band;
    slotIndex = slot;
    for (auto& a : attachments) a.reset();
    static const char* names[5] = { "p1", "p2", "p3", "tone", "mix" };
    for (int i = 0; i < 5; ++i)
    {
        knobs[(size_t) i].setColour (bandColour (band));
        attachments[(size_t) i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            proc.apvts, ids::slot (band, slot, names[i]), knobs[(size_t) i].slider);
    }
    typeParam = proc.apvts.getParameter (ids::slot (band, slot, "type"));
    title.setText ("SLOT " + juce::String (slot + 1), juce::dontSendNotification);
    shownType = -1;
    refreshFromParameter();
    repaint();
}

void SlotPanel::refreshFromParameter()
{
    if (typeParam == nullptr) return;
    const int type = juce::roundToInt (proc.apvts.getRawParameterValue (ids::slot (bandIndex, slotIndex, "type"))->load());
    if (type == shownType) return;
    shownType = type;
    typeBox.setSelectedId (type + 1, juce::dontSendNotification);

    const auto& info = dbank::getEffectRegistry()[(size_t) juce::jlimit (0, (int) dbank::getEffectRegistry().size() - 1, type)];
    for (int i = 0; i < 3; ++i)
        knobs[(size_t) i].setLabel (info.labels[(size_t) i]);
    category.setText (dbank::categoryName (info.category), juce::dontSendNotification);
    for (auto& k : knobs) k.setEnabled (type != 0);
    repaint();
}

void SlotPanel::typeChosenByUser()
{
    if (typeParam == nullptr) return;
    const int type = typeBox.getSelectedId() - 1;
    if (type < 0 || type == shownType) return;

    typeParam->beginChangeGesture();
    typeParam->setValueNotifyingHost (typeParam->convertTo0to1 ((float) type));
    typeParam->endChangeGesture();

    // Regler auf die sinnvollen Startwerte des neuen Effekts setzen
    const auto& info = dbank::getEffectRegistry()[(size_t) type];
    auto setParam = [this] (const char* id, float v)
    {
        if (auto* p = proc.apvts.getParameter (ids::slot (bandIndex, slotIndex, id)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (v));
            p->endChangeGesture();
        }
    };
    setParam ("p1", info.defaults[0]);
    setParam ("p2", info.defaults[1]);
    setParam ("p3", info.defaults[2]);
    setParam ("mix", info.defaultMix);
    refreshFromParameter();
}

void SlotPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (shownType > 0 ? bandColour (bandIndex).withAlpha (0.6f) : panelLight);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
}

void SlotPanel::resized()
{
    auto r = getLocalBounds().reduced (10);
    auto head = r.removeFromTop (16);
    title.setBounds (head.removeFromLeft (head.getWidth() / 2));
    category.setBounds (head);
    r.removeFromTop (4);
    typeBox.setBounds (r.removeFromTop (28));
    r.removeFromTop (10);

    auto top = r.removeFromTop (r.getHeight() / 2);
    const int w3 = top.getWidth() / 3;
    for (int i = 0; i < 3; ++i)
        knobs[(size_t) i].setBounds (top.removeFromLeft (w3).reduced (2));
    const int w2 = r.getWidth() / 3;
    r.removeFromLeft (w2 / 2);
    knobs[3].setBounds (r.removeFromLeft (w2).reduced (2));
    knobs[4].setBounds (r.removeFromLeft (w2).reduced (2));
}
} // namespace ui

// =============================================================================================
DistortionBankEditor::DistortionBankEditor (DistortionBankProcessor& p)
    : AudioProcessorEditor (&p), proc (p), crossoverView (p)
{
    setLookAndFeel (&lnf);

    auto setupKnob = [this] (ui::Knob& k, const juce::String& label, const juce::String& paramId, std::unique_ptr<SA>& att)
    {
        k.setLabel (label);
        addAndMakeVisible (k);
        att = std::make_unique<SA> (proc.apvts, paramId, k.slider);
    };
    setupKnob (input, "Input", ids::input, inputAtt);
    setupKnob (wet, "Wet", ids::wet, wetAtt);
    setupKnob (dryThru, "Dry Thru", ids::dryThru, dryAtt);
    setupKnob (output, "Output", ids::output, outputAtt);
    dryThru.setColour (juce::Colour (0xffd8d2c4));

    autoGain.setColour (juce::ToggleButton::tickColourId, ui::accent);
    addAndMakeVisible (autoGain);
    autoGainAtt = std::make_unique<BA> (proc.apvts, ids::autoGain, autoGain);

    oversampling.addItemList ({ "Aus", "2x", "4x", "8x" }, 1);
    addAndMakeVisible (oversampling);
    osAtt = std::make_unique<CA> (proc.apvts, ids::oversampling, oversampling);
    osLabel.setText ("Oversampling", juce::dontSendNotification);
    osLabel.setColour (juce::Label::textColourId, ui::textDim);
    osLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    addAndMakeVisible (osLabel);

    bandCount.addItemList ({ "1 Band", juce::String::fromUTF8 ("2 B\xc3\xa4nder"), juce::String::fromUTF8 ("3 B\xc3\xa4nder"), juce::String::fromUTF8 ("4 B\xc3\xa4nder") }, 1);
    addAndMakeVisible (bandCount);
    bandsAtt = std::make_unique<CA> (proc.apvts, ids::numBands, bandCount);
    bandsLabel.setText ("Multiband", juce::dontSendNotification);
    bandsLabel.setColour (juce::Label::textColourId, ui::textDim);
    bandsLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    addAndMakeVisible (bandsLabel);

    crossoverView.onBandSelected = [this] (int b) { selectBand (b); };
    addAndMakeVisible (crossoverView);

    bandTitle.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    addAndMakeVisible (bandTitle);
    bandGain.setLabel ("Band Gain");
    bandMix.setLabel ("Band Mix");
    addAndMakeVisible (bandGain);
    addAndMakeVisible (bandMix);
    for (auto* b : { &solo, &mute, &bypass })
        addAndMakeVisible (*b);
    solo.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xffe8c33a));
    mute.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff9aa0ab));
    bypass.setColour (juce::ToggleButton::tickColourId, juce::Colour (0xff9aa0ab));

    for (auto& sp : slotPanels)
    {
        sp = std::make_unique<ui::SlotPanel> (proc);
        addAndMakeVisible (*sp);
    }

    selectBand (0);
    setResizable (true, true);
    setResizeLimits (900, 600, 1600, 1000);
    setSize (1000, 660);
    startTimerHz (20);
}

DistortionBankEditor::~DistortionBankEditor()
{
    setLookAndFeel (nullptr);
}

void DistortionBankEditor::selectBand (int b)
{
    band = b;
    crossoverView.selectedBand = b;
    const auto col = ui::bandColour (b);
    bandTitle.setText ("Band " + juce::String (b + 1), juce::dontSendNotification);
    bandTitle.setColour (juce::Label::textColourId, col);

    bandGainAtt.reset();
    bandMixAtt.reset();
    soloAtt.reset();
    muteAtt.reset();
    bypassAtt.reset();
    bandGain.setColour (col);
    bandMix.setColour (col);
    bandGainAtt = std::make_unique<SA> (proc.apvts, ids::band (b, "gain"), bandGain.slider);
    bandMixAtt = std::make_unique<SA> (proc.apvts, ids::band (b, "mix"), bandMix.slider);
    soloAtt = std::make_unique<BA> (proc.apvts, ids::band (b, "solo"), solo);
    muteAtt = std::make_unique<BA> (proc.apvts, ids::band (b, "mute"), mute);
    bypassAtt = std::make_unique<BA> (proc.apvts, ids::band (b, "bypass"), bypass);

    for (int s = 0; s < dbank::kSlotsPerBand; ++s)
        slotPanels[(size_t) s]->attach (b, s);
    crossoverView.repaint();
    repaint();
}

void DistortionBankEditor::timerCallback()
{
    for (auto& sp : slotPanels)
        sp->refreshFromParameter();

    // Ausgewähltes Band bleibt gültig, wenn die Bandanzahl sinkt
    const int nb = juce::roundToInt (proc.apvts.getRawParameterValue (ids::numBands)->load());
    if (band >= nb)
        selectBand (nb - 1);
}

void DistortionBankEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::background);
    auto r = getLocalBounds().reduced (16);
    auto header = r.removeFromTop (64);
    g.setColour (ui::text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("DISTORTION", header.removeFromTop (28), juce::Justification::left);
    g.setColour (ui::accent);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("& COLOUR BANK", header.removeFromTop (18), juce::Justification::left);

    // Verbindungspfeile zwischen den Slots
    g.setColour (ui::textDim);
    for (int s = 0; s < dbank::kSlotsPerBand - 1; ++s)
    {
        const auto a = slotPanels[(size_t) s]->getBounds();
        const float x = (float) a.getRight() + 2.0f;
        const float y = (float) a.getCentreY();
        juce::Path arrow;
        arrow.addTriangle (x, y - 5.0f, x, y + 5.0f, x + 7.0f, y);
        g.fillPath (arrow);
    }
}

void DistortionBankEditor::resized()
{
    auto r = getLocalBounds().reduced (16);

    auto header = r.removeFromTop (64);
    header.removeFromLeft (200);
    const int knobW = 76;
    for (auto* k : { &input, &wet, &dryThru, &output })
        k->setBounds (header.removeFromLeft (knobW));
    header.removeFromLeft (16);
    autoGain.setBounds (header.removeFromLeft (96).withSizeKeepingCentre (96, 28));
    header.removeFromLeft (16);
    auto osCol = header.removeFromLeft (110);
    osLabel.setBounds (osCol.removeFromTop (22));
    oversampling.setBounds (osCol.removeFromTop (28));
    header.removeFromLeft (12);
    auto bandsCol = header.removeFromLeft (110);
    bandsLabel.setBounds (bandsCol.removeFromTop (22));
    bandCount.setBounds (bandsCol.removeFromTop (28));

    r.removeFromTop (12);
    crossoverView.setBounds (r.removeFromTop (juce::jmax (140, getHeight() / 4)));
    r.removeFromTop (12);

    auto bandRow = r.removeFromTop (74);
    bandTitle.setBounds (bandRow.removeFromLeft (120));
    bandGain.setBounds (bandRow.removeFromLeft (84));
    bandMix.setBounds (bandRow.removeFromLeft (84));
    bandRow.removeFromLeft (12);
    for (auto* b : { &solo, &mute, &bypass })
    {
        b->setBounds (bandRow.removeFromLeft (76).withSizeKeepingCentre (70, 28));
        bandRow.removeFromLeft (4);
    }

    r.removeFromTop (8);
    const int gap = 14;
    const int w = (r.getWidth() - gap * (dbank::kSlotsPerBand - 1)) / dbank::kSlotsPerBand;
    for (int s = 0; s < dbank::kSlotsPerBand; ++s)
    {
        slotPanels[(size_t) s]->setBounds (r.removeFromLeft (w));
        r.removeFromLeft (gap);
    }
}
