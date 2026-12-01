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
    setColour (juce::TextButton::buttonColourId, panelLight);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::black);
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

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = bg;
    if (down) c = c.darker (0.2f);
    else if (highlighted) c = c.brighter (0.12f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 5.0f);
}

juce::Font LookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return juce::FontOptions (juce::jmin (15.0f, (float) buttonHeight * 0.55f), juce::Font::bold);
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
        g.drawText (nb == 1 ? juce::String ("Volles Signal") : "Band " + juce::String (b + 1), area.reduced (8.0f, 6.0f).removeFromTop (16.0f), juce::Justification::left, true);
    }

    if (nb == 1)
    {
        g.setColour (text.withAlpha (0.8f));
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        g.drawText ("Volles Signal  -  Frequenzweiche aus", r.reduced (12.0f, 8.0f).removeFromTop (20.0f), juce::Justification::centredRight, true);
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
const std::vector<dbank::Category>& browserCategories()
{
    static const std::vector<dbank::Category> cats { dbank::Category::Colour, dbank::Category::Clip, dbank::Category::Shape,
                                                     dbank::Category::LoFi, dbank::Category::Experimental, dbank::Category::Motion,
                                                     dbank::Category::Filter };
    return cats;
}

const std::vector<int>& browserOrder()
{
    static const std::vector<int> order = []
    {
        std::vector<int> o;
        const auto& reg = dbank::getEffectRegistry();
        for (auto cat : browserCategories())
            for (size_t i = 1; i < reg.size(); ++i)
                if (reg[i].category == cat)
                    o.push_back ((int) i);
        return o;
    }();
    return order;
}

// =============================================================================================
EffectBrowser::EffectBrowser()
{
    const auto& reg = dbank::getEffectRegistry();
    for (int type : browserOrder())
    {
        auto b = std::make_unique<juce::TextButton> (reg[(size_t) type].name);
        b->setClickingTogglesState (false);
        b->onClick = [this, type]
        {
            auto cb = pick;
            close();
            if (cb) cb (type);
        };
        addAndMakeVisible (*b);
        buttons.push_back (std::move (b));
    }
    for (auto cat : browserCategories())
    {
        auto l = std::make_unique<juce::Label> (juce::String(), juce::String (dbank::categoryName (cat)));
        l->setFont (juce::FontOptions (13.0f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, accent);
        addAndMakeVisible (*l);
        headings.push_back (std::move (l));
    }
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (closeButton);
    setWantsKeyboardFocus (true);
    setVisible (false);
}

void EffectBrowser::open (int band, int slot, int currentType, std::function<void (int)> onPick)
{
    pick = std::move (onPick);
    colour = bandColour (band);
    title = "Effekt " + juce::String::fromUTF8 ("w\xc3\xa4hlen") + "  -  Band " + juce::String (band + 1) + ", Slot " + juce::String (slot + 1);
    const auto& order = browserOrder();
    for (size_t i = 0; i < order.size(); ++i)
    {
        const bool active = order[i] == currentType;
        buttons[i]->setColour (juce::TextButton::buttonColourId, active ? colour : panelLight);
        buttons[i]->setColour (juce::TextButton::textColourOffId, active ? juce::Colours::black : text);
    }
    setVisible (true);
    toFront (true);
    grabKeyboardFocus();
    repaint();
}

void EffectBrowser::close()
{
    pick = nullptr;
    setVisible (false);
}

juce::Rectangle<int> EffectBrowser::panelBounds() const
{
    return getLocalBounds().reduced (24, 24);
}

void EffectBrowser::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black.withAlpha (0.6f));
    auto r = panelBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (colour.withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.5f);
    g.setColour (text);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText (title, panelBounds().reduced (20, 14).removeFromTop (28), juce::Justification::left);
}

void EffectBrowser::resized()
{
    auto r = panelBounds().reduced (20, 14);
    auto head = r.removeFromTop (28);
    closeButton.setBounds (head.removeFromRight (110));
    r.removeFromTop (14);

    const auto& reg = dbank::getEffectRegistry();
    const auto& cats = browserCategories();
    const int gap = 10;
    const int colW = (r.getWidth() - gap * ((int) cats.size() - 1)) / (int) cats.size();
    size_t idx = 0;
    const auto& order = browserOrder();
    for (size_t c = 0; c < cats.size(); ++c)
    {
        auto col = r.removeFromLeft (colW);
        r.removeFromLeft (gap);
        headings[c]->setBounds (col.removeFromTop (22));
        col.removeFromTop (4);
        const int rowH = juce::jmin (32, juce::jmax (22, col.getHeight() / 12));
        while (idx < order.size() && reg[(size_t) order[idx]].category == cats[c])
        {
            buttons[idx]->setBounds (col.removeFromTop (rowH).reduced (0, 2));
            ++idx;
        }
    }
}

void EffectBrowser::mouseDown (const juce::MouseEvent& e)
{
    if (! panelBounds().contains (e.getPosition()))
        close();
}

bool EffectBrowser::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

// =============================================================================================
SlotPanel::SlotPanel (DistortionBankProcessor& p) : proc (p)
{
    addButton.setButtonText ("+  Effekt " + juce::String::fromUTF8 ("w\xc3\xa4hlen"));
    addButton.onClick = [this] { if (onBrowse) onBrowse (*this); };
    nameButton.onClick = [this] { if (onBrowse) onBrowse (*this); };
    nameButton.setTooltip ("Klicken, um einen anderen Effekt zu " + juce::String::fromUTF8 ("w\xc3\xa4hlen"));
    prevButton.onClick = [this] { step (-1); };
    nextButton.onClick = [this] { step (+1); };
    clearButton.onClick = [this] { setSlotType (0); };
    for (auto* b : { &addButton, &nameButton, &prevButton, &nextButton, &clearButton })
        addChildComponent (*b);

    title.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, textDim);
    addAndMakeVisible (title);
    category.setFont (juce::FontOptions (11.0f));
    category.setJustificationType (juce::Justification::right);
    category.setColour (juce::Label::textColourId, textDim);
    addAndMakeVisible (category);

    for (auto& k : knobs) addChildComponent (k);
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
    title.setText ("SLOT " + juce::String (slot + 1), juce::dontSendNotification);
    addButton.setColour (juce::TextButton::buttonColourId, bandColour (band).withAlpha (0.25f));
    shownType = -1;
    refreshFromParameter();
    repaint();
}

void SlotPanel::refreshFromParameter()
{
    const int type = juce::roundToInt (proc.apvts.getRawParameterValue (ids::slot (bandIndex, slotIndex, "type"))->load());
    if (type == shownType) return;
    shownType = type;

    const auto& reg = dbank::getEffectRegistry();
    const auto& info = reg[(size_t) juce::jlimit (0, (int) reg.size() - 1, type)];
    const bool empty = type <= 0;

    addButton.setVisible (empty);
    for (auto* b : { &nameButton, &prevButton, &nextButton, &clearButton })
        b->setVisible (! empty);
    for (auto& k : knobs) k.setVisible (! empty);

    nameButton.setButtonText (info.name);
    for (int i = 0; i < 3; ++i)
        knobs[(size_t) i].setLabel (info.labels[(size_t) i]);
    category.setText (empty ? juce::String() : juce::String (dbank::categoryName (info.category)), juce::dontSendNotification);
    repaint();
}

void SlotPanel::step (int direction)
{
    const auto& order = browserOrder();
    if (order.empty()) return;
    const auto it = std::find (order.begin(), order.end(), shownType);
    int pos = it == order.end() ? (direction > 0 ? -1 : 0) : (int) std::distance (order.begin(), it);
    pos = (pos + direction + (int) order.size()) % (int) order.size();
    setSlotType (order[(size_t) pos]);
}

void SlotPanel::setSlotType (int type)
{
    auto* typeParam = proc.apvts.getParameter (ids::slot (bandIndex, slotIndex, "type"));
    if (typeParam == nullptr || type == shownType) return;

    typeParam->beginChangeGesture();
    typeParam->setValueNotifyingHost (typeParam->convertTo0to1 ((float) type));
    typeParam->endChangeGesture();

    if (type > 0)
    {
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
        setParam ("tone", 0.0f);
        setParam ("mix", info.defaultMix);
    }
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

    addButton.setBounds (r.reduced (10, 40));

    auto nameRow = r.removeFromTop (30);
    prevButton.setBounds (nameRow.removeFromLeft (30));
    clearButton.setBounds (nameRow.removeFromRight (30));
    nameRow.removeFromRight (4);
    nextButton.setBounds (nameRow.removeFromRight (30));
    nameRow.removeFromLeft (4);
    nameRow.removeFromRight (4);
    nameButton.setBounds (nameRow);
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

    // Frequenzweiche
    splitLabel.setText ("Frequenzweiche", juce::dontSendNotification);
    splitLabel.setColour (juce::Label::textColourId, ui::textDim);
    splitLabel.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    addAndMakeVisible (splitLabel);
    const juce::String baender = juce::String::fromUTF8 (" B\xc3\xa4nder");
    for (int i = 0; i < dbank::kMaxBands; ++i)
    {
        auto& b = splitButtons[(size_t) i];
        b.setButtonText (i == 0 ? juce::String ("Aus") : juce::String (i + 1) + baender);
        b.setTooltip (i == 0 ? juce::String ("Volles Signal ohne Frequenzweiche") : juce::String (i + 1) + baender);
        b.onClick = [this, i] { setNumBands (i + 1); };
        addAndMakeVisible (b);
    }

    crossoverView.onBandSelected = [this] (int b) { selectBand (b); };
    addAndMakeVisible (crossoverView);

    for (int i = 0; i < dbank::kMaxBands; ++i)
    {
        bandTabs[(size_t) i].onClick = [this, i] { selectBand (i); };
        addChildComponent (bandTabs[(size_t) i]);
    }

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
        sp->onBrowse = [this] (ui::SlotPanel& panel)
        {
            browser.open (panel.getBand(), panel.getSlot(), panel.getShownType(),
                          [safe = juce::Component::SafePointer<ui::SlotPanel> (&panel)] (int type)
                          {
                              if (safe != nullptr) safe->setSlotType (type);
                          });
        };
        addAndMakeVisible (*sp);
    }

    addChildComponent (browser);

    selectBand (0);
    setResizable (true, true);
    setResizeLimits (960, 620, 1700, 1050);
    setSize (1040, 680);
    startTimerHz (20);
}

DistortionBankEditor::~DistortionBankEditor()
{
    setLookAndFeel (nullptr);
}

void DistortionBankEditor::setNumBands (int n)
{
    if (auto* p = proc.apvts.getParameter (ids::numBands))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) n));
        p->endChangeGesture();
    }
    refreshBandButtons();
}

void DistortionBankEditor::refreshBandButtons()
{
    const int nb = juce::jlimit (1, dbank::kMaxBands, juce::roundToInt (proc.apvts.getRawParameterValue (ids::numBands)->load()));
    if (band >= nb)
    {
        selectBand (nb - 1);
        return; // selectBand ruft uns erneut auf
    }

    for (int i = 0; i < dbank::kMaxBands; ++i)
    {
        auto& b = splitButtons[(size_t) i];
        const bool on = i + 1 == nb;
        b.setColour (juce::TextButton::buttonColourId, on ? ui::accent : ui::panelLight);
        b.setColour (juce::TextButton::textColourOffId, on ? juce::Colours::black : ui::text);

        auto& t = bandTabs[(size_t) i];
        t.setVisible (i < nb);
        t.setButtonText (nb == 1 ? juce::String ("Volles Signal") : "Band " + juce::String (i + 1));
        const bool sel = i == band;
        t.setColour (juce::TextButton::buttonColourId, sel ? ui::bandColour (i) : ui::panelLight);
        t.setColour (juce::TextButton::textColourOffId, sel ? juce::Colours::black : ui::bandColour (i));
    }
    if (nb != shownNumBands)
    {
        shownNumBands = nb;
        resized();
    }
}

void DistortionBankEditor::selectBand (int b)
{
    band = b;
    crossoverView.selectedBand = b;
    const auto col = ui::bandColour (b);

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
    refreshBandButtons();
    crossoverView.repaint();
    repaint();
}

void DistortionBankEditor::timerCallback()
{
    for (auto& sp : slotPanels)
        sp->refreshFromParameter();
    refreshBandButtons();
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
    browser.setBounds (getLocalBounds());

    auto r = getLocalBounds().reduced (16);

    auto header = r.removeFromTop (64);
    header.removeFromLeft (190);
    const int knobW = 72;
    for (auto* k : { &input, &wet, &dryThru, &output })
        k->setBounds (header.removeFromLeft (knobW));
    header.removeFromLeft (12);
    autoGain.setBounds (header.removeFromLeft (92).withSizeKeepingCentre (92, 28));
    header.removeFromLeft (12);
    auto osCol = header.removeFromLeft (96);
    osLabel.setBounds (osCol.removeFromTop (22));
    oversampling.setBounds (osCol.removeFromTop (28));
    header.removeFromLeft (12);
    auto splitCol = header;
    splitLabel.setBounds (splitCol.removeFromTop (22));
    auto splitRow = splitCol.removeFromTop (28);
    const int sw = splitRow.getWidth() / dbank::kMaxBands;
    for (auto& b : splitButtons)
        b.setBounds (splitRow.removeFromLeft (sw).reduced (2, 0));

    r.removeFromTop (12);
    crossoverView.setBounds (r.removeFromTop (juce::jmax (130, getHeight() / 4)));
    r.removeFromTop (12);

    auto bandRow = r.removeFromTop (74);
    const int nb = juce::jmax (1, shownNumBands);
    auto tabs = bandRow.removeFromLeft (nb == 1 ? 140 : 92 * nb);
    for (int i = 0; i < dbank::kMaxBands; ++i)
        if (i < nb)
            bandTabs[(size_t) i].setBounds (tabs.removeFromLeft (nb == 1 ? 140 : 92).withSizeKeepingCentre (nb == 1 ? 132 : 84, 32));
    bandRow.removeFromLeft (16);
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
