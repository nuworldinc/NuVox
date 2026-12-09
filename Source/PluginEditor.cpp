#include "PluginEditor.h"
#include "BinaryData.h"

//==============================================================================
// v1.1.0 FACE MATCH v2 (Victor) -- REDO after Sonny rejected the v1 render
// ("It doesn't look the design"). The flat-vector look is gone: the face is
// composited from rendered image assets --
//   * background.png (2480x1600): deep-black textured panel, gold hairlines
//     with diamond ornaments, inset gate sub-panel, inset EQ panel.
//   * knob.png (768x768): photographic brushed-gold knob (radial machining,
//     knurled rim, specular highlight, baked pointer), rotated in code.
// Value readouts are dark pills drawn in paint() above each knob, exactly
// like the approved mockup (photo: 1000022399_3_c01f.jpg). FACE ONLY: no DSP
// file, parameter ID, range or processor behaviour changed. Mockup drawing
// errors corrected per brief: exactly FIVE EQ band knobs (Low / Low Mid /
// Mid / High Mid / High) with NO Freq/Q mini-knobs on the face, HUM is the
// Off/Auto/50Hz/60Hz selector, footer v1.1.0, limiter visible in Output,
// compressor keeps BOTH the GR meter and the thin ACTIVITY meter.

static const juce::Colour kBg     (0xff0a0b0d);
static const juce::Colour kGold   (0xffe3bc66);
static const juce::Colour kGoldHi (0xfff6d786);
static const juce::Colour kGoldDim(0xff9a7a30);
static const juce::Colour kMuted  (0xff8b93a3);
static const juce::Colour kBoxBg  (0xff050607);

//==============================================================================
void NuVoxLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                         float sliderPos, float rotaryStartAngle,
                                         float rotaryEndAngle, juce::Slider&)
{
    auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();
    float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    // Pass 3: large knobs (NR / EQ / Output / Ceiling, diameter >= 64) use the
    // new evenly-lit knurled large-knob art; the small Gate/Comp knobs
    // (diameter 55-56) keep the pass-2 photographic art, which already read
    // fine at their size.
    const juce::Image& knobImg = (diameter >= 64.0f && knobLargeImage.isValid()) ? knobLargeImage : knobImage;
    if (diameter <= 4.0f || knobImg.isNull()) return;
    auto disc = juce::Rectangle<float> (diameter, diameter).withCentre (bounds.getCentre());
    float radius = diameter * 0.5f;
    float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    auto centre = disc.getCentre();

    // (knob glow lives in the background art -- a halo drawn here would be
    // clipped square by the slider's own bounds)
    // layered soft drop shadow, drawn separately (unrotated) so it stays put.
    // Pass 4: deepened -- pass 3's shadow read faint enlarged and the knob
    // sat flat on the panel; a tight dark contact crescent plus wider soft
    // layers now lift the (large) knob body off the panel. Small knobs keep
    // the pass-3 weighting that already passed at their size.
    const bool largeKnob = diameter >= 64.0f;
    g.setColour (juce::Colour (largeKnob ? 0x66000000 : 0x55000000));
    g.fillEllipse (disc.translated (0.0f, diameter * 0.030f).reduced (diameter * 0.015f));
    g.setColour (juce::Colour (largeKnob ? 0x99000000 : 0x80000000));
    g.fillEllipse (disc.translated (0.0f, diameter * 0.055f).reduced (diameter * 0.035f));
    g.setColour (juce::Colour (largeKnob ? 0x70000000 : 0x50000000));
    g.fillEllipse (disc.translated (0.0f, diameter * 0.085f).reduced (diameter * 0.010f));
    if (largeKnob)
    {
        g.setColour (juce::Colour (0x8c000000));
        g.fillEllipse (disc.translated (0.0f, diameter * 0.045f).reduced (diameter * 0.030f));
    }

    // tiny gold tick marks around the disc (mockup)
    g.setColour (kGoldDim.withAlpha (0.9f));
    for (int i = 0; i <= 10; ++i)
    {
        float a = rotaryStartAngle + (rotaryEndAngle - rotaryStartAngle) * (float) i / 10.0f;
        auto dir = juce::Point<float> (std::sin (a), -std::cos (a));
        auto p1 = centre + dir * (radius + 3.0f);
        auto p2 = centre + dir * (radius + (i % 5 == 0 ? 7.0f : 4.5f));
        g.drawLine (p1.x, p1.y, p2.x, p2.y, 1.2f);
    }

    // PASS 2: the photographic knob is drawn UNROTATED so its machined top
    // highlight stays at the top like the photo; the pointer is drawn in
    // code at the value angle.
    float scale = diameter / (float) knobImg.getWidth();
    auto place = juce::AffineTransform::scale (scale).translated (disc.getX(), disc.getY());
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImageTransformed (knobImg, place, false);

    auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
    auto pIn  = centre + dir * (radius * 0.16f);
    auto pOut = centre + dir * (radius * 0.80f);
    g.setColour (juce::Colour (0xff2a1c04));
    g.drawLine (pIn.x, pIn.y, pOut.x, pOut.y, juce::jmax (2.0f, diameter * 0.030f));
    g.setColour (juce::Colour (0xffffedb5).withAlpha (0.55f));
    g.drawLine (pIn.x + 1.2f, pIn.y, pOut.x + 1.2f, pOut.y, 1.0f);
    g.setColour (juce::Colour (0xff3a2806));
    g.fillEllipse (centre.x - diameter * 0.035f, centre.y - diameter * 0.035f, diameter * 0.07f, diameter * 0.07f);
}

void NuVoxLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                             const juce::Colour& /*backgroundColour*/,
                                             bool shouldDrawButtonAsHighlighted,
                                             bool shouldDrawButtonAsDown)
{
    auto bounds = button.getLocalBounds().toFloat().reduced (0.5f, 0.5f);
    // BYPASS is gold in the mockup in both states (glowing pill, top-right).
    // v1.1.0: that always-gold rule now applies ONLY to the global bypass
    // pill (component ID "globalBypass"); the new per-section bypass pills
    // use the plain toggle state, so gold = that section is bypassed.
    bool on = button.getToggleState() || button.getComponentID() == "globalBypass";
    float corner = juce::jmin (bounds.getHeight() * 0.5f, 12.0f);
    // soft shadow
    g.setColour (juce::Colour (0x70000000));
    g.fillRoundedRectangle (bounds.translated (0.0f, 2.0f), corner);
    if (on || shouldDrawButtonAsDown)
    {
        // glow halo behind a lit gold pill (photo: pills visibly radiate)
        g.setColour (kGold.withAlpha (0.16f));
        g.fillRoundedRectangle (bounds.expanded (9.0f, 8.0f), corner + 8.0f);
        g.setColour (kGold.withAlpha (0.22f));
        g.fillRoundedRectangle (bounds.expanded (5.0f, 5.0f), corner + 5.0f);
        g.setColour (kGold.withAlpha (0.28f));
        g.fillRoundedRectangle (bounds.expanded (2.5f, 2.5f), corner + 2.5f);
        juce::ColourGradient grad (juce::Colour (0xffffedb8), bounds.getX(), bounds.getY(),
                                   juce::Colour (0xffc07f16), bounds.getX(), bounds.getBottom(), false);
        grad.addColour (0.38, juce::Colour (0xfff6d786));
        grad.addColour (0.72, juce::Colour (0xffe9bd58));
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, corner);
        g.setColour (juce::Colour (0xfffff9d8).withAlpha (0.85f));
        g.drawLine (bounds.getX() + corner * 0.6f, bounds.getY() + 1.4f, bounds.getRight() - corner * 0.6f, bounds.getY() + 1.4f, 1.6f);
        g.setColour (juce::Colour (0xfffff3c4).withAlpha (0.35f));
        g.fillRoundedRectangle (bounds.reduced (3.0f, 2.0f).withHeight (bounds.getHeight() * 0.42f), corner * 0.7f);
        g.setColour (juce::Colour (0xff6e4d0c));
        g.drawRoundedRectangle (bounds, corner, 1.0f);
    }
    else
    {
        juce::ColourGradient grad (juce::Colour (0xff232529), bounds.getX(), bounds.getY(),
                                   juce::Colour (0xff0c0d10), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, corner);
        g.setColour (shouldDrawButtonAsHighlighted ? kGold : kGoldDim);
        g.drawRoundedRectangle (bounds, corner, 1.0f);
    }
}

juce::Font NuVoxLookAndFeel::getTextButtonFont (juce::TextButton& button, int buttonHeight)
{
    // Design S1: section bypass pills (component IDs "sectionBypass*")
    // use the face's 11.5pt bold knob-label size so "BYPASS" sits inside
    // 68px with clear padding. All other buttons keep the stock font.
    if (button.getComponentID().startsWith ("sectionBypass"))
        return juce::Font (juce::FontOptions (11.5f, juce::Font::bold));
    return juce::LookAndFeel_V4::getTextButtonFont (button, buttonHeight);
}

void NuVoxLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                                     int buttonX, int buttonY, int buttonW, int buttonH,
                                     juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat();
    g.setColour (kBoxBg);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (kGoldDim);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
    auto btn = juce::Rectangle<float> ((float) buttonX, (float) buttonY, (float) buttonW, (float) buttonH);
    juce::Path p;
    float cx = btn.getCentreX(), cy = btn.getCentreY();
    p.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
    g.setColour (box.isEnabled() ? kGold : kMuted);
    g.fillPath (p);
}

//==============================================================================
NuVoxEditor::Knob* NuVoxEditor::makeKnob(const juce::String& param, const juce::String& name){
    auto k=std::make_unique<Knob>();
    k->slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle(juce::Slider::NoTextBox,false,0,0); // value pill is drawn in paint()
    k->slider.setLookAndFeel(&nuVoxLnf);
    addAndMakeVisible(k->slider);
    k->label.setText(name,juce::dontSendNotification); k->label.setJustificationType(juce::Justification::centred); k->label.setColour(juce::Label::textColourId,kGold); k->label.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold))); addAndMakeVisible(k->label);
    k->att.reset(new juce::AudioProcessorValueTreeState::SliderAttachment(processor.parameters,param,k->slider));
    knobs.push_back(std::move(k)); return knobs.back().get();
}

void NuVoxEditor::placeKnob (Knob* k, int x, int y, int w, int sliderH, int labelH)
{
    if (k == nullptr) return;
    // pill floats above the knob disc (mockup), disc below it
    int pillW = juce::jmin (76, w + 16);
    k->pillRect = juce::Rectangle<int> (x + (w - pillW) / 2, y, pillW, 17);
    k->slider.setBounds (x, y + 21, w, sliderH - 21);
    k->label.setBounds (x - 6, y + sliderH + 1, w + 12, labelH);
}

NuVoxEditor::NuVoxEditor(NuVoxProcessor& p): AudioProcessorEditor(&p), processor(p){
    setLookAndFeel (&nuVoxLnf);
    setSize(1240,800);
    bgImage = juce::ImageCache::getFromMemory (BinaryData::background_png, BinaryData::background_pngSize);
    nuVoxLnf.setKnobImage (juce::ImageCache::getFromMemory (BinaryData::knob_png, BinaryData::knob_pngSize));
    nuVoxLnf.setKnobLargeImage (juce::ImageCache::getFromMemory (BinaryData::knob_large_png, BinaryData::knob_large_pngSize));
    auto styleButton = [this] (juce::TextButton& b, bool goldTextWhenOff = true) {
        b.setLookAndFeel (&nuVoxLnf);
        b.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff14161a));
        b.setColour (juce::TextButton::buttonOnColourId, kGold);
        b.setColour (juce::TextButton::textColourOffId, goldTextWhenOff ? kGold : kMuted);
        b.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff241703));
    };
    titleLabel.setText("NuVox",juce::dontSendNotification);
    titleLabel.setFont(juce::Font(juce::FontOptions("Noto Serif Display",54.0f,juce::Font::plain)));
    titleLabel.setColour(juce::Label::textColourId,juce::Colour(0xfff0cd82)); titleLabel.setJustificationType(juce::Justification::centred); addAndMakeVisible(titleLabel);
    byLabel.setText("by Nu Legacy",juce::dontSendNotification); byLabel.setFont(13.0f); byLabel.setColour(juce::Label::textColourId,juce::Colour(0xffcfa14f)); byLabel.setJustificationType(juce::Justification::centred); addAndMakeVisible(byLabel);
    versionLabel.setText(juce::String::fromUTF8("v1.2.0  \xe2\x80\xa2  LATENCY 1024/1072 samples @ 48 kHz"),juce::dontSendNotification); versionLabel.setColour(juce::Label::textColourId,kGold); versionLabel.setFont(11.0f); versionLabel.setJustificationType(juce::Justification::centredRight); addAndMakeVisible(versionLabel);
    footerLabel.setText(juce::String::fromUTF8("SAMPLE RATE 48kHz  \xe2\x80\xa2  32-bit  \xe2\x80\xa2  STEREO"),juce::dontSendNotification); footerLabel.setColour(juce::Label::textColourId,kGold); footerLabel.setFont(11.0f); addAndMakeVisible(footerLabel);
    attKnob=makeKnob("attenuation","ATTENUATION"); ambKnob=makeKnob("ambience","AMBIENCE");
    // Pass 2: photo-style value pills carry proper values + units
    auto fmt = [] (juce::Slider* s, std::function<juce::String (double)> f) { if (s) { s->textFromValueFunction = f; s->updateText(); } };
    fmt (&attKnob->slider, [] (double v) { return juce::String (v, 1) + "%"; });
    fmt (&ambKnob->slider, [] (double v) { return "+" + juce::String (v, 0) + "%"; });
    gateThr=makeKnob("gateThreshold","THRESHOLD"); gateDepth=makeKnob("gateDepthGate","RANGE"); gateAtk=makeKnob("gateAttack","ATTACK"); gateHold=makeKnob("gateHold","HOLD"); gateRel=makeKnob("gateRelease","RELEASE");
    refreshGateDepthAttachment (true); // Fix Item 6a: one Depth knob, attachment follows gateMode
    compThr=makeKnob("compThreshold","THRESHOLD"); compRatio=makeKnob("compRatio","RATIO"); compAtk=makeKnob("compAttack","ATTACK"); compRel=makeKnob("compRelease","RELEASE"); compMake=makeKnob("compMakeup","MAKEUP");
    outKnob=makeKnob("outputGain","OUTPUT GAIN"); ceilKnob=makeKnob("limiterCeiling","CEILING");
    { auto fmt2 = [] (juce::Slider* s, std::function<juce::String (double)> f) { if (s) { s->textFromValueFunction = f; s->updateText(); } };
      fmt2 (&gateThr->slider, [] (double v) { return juce::String (v, 1) + " dB"; });
      fmt2 (&gateAtk->slider, [] (double v) { return juce::String (v, 2) + " ms"; });
      fmt2 (&gateHold->slider, [] (double v) { return juce::String ((int) v) + " ms"; });
      fmt2 (&gateRel->slider, [] (double v) { return juce::String ((int) v) + " ms"; });
      fmt2 (&compThr->slider, [] (double v) { return juce::String (v, 1) + " dB"; });
      fmt2 (&compRatio->slider, [] (double v) { return (v == (double) (int) v ? juce::String ((int) v) : juce::String (v, 1)) + ":1"; });
      fmt2 (&compAtk->slider, [] (double v) { return juce::String (v, 1) + " ms"; });
      fmt2 (&compRel->slider, [] (double v) { return juce::String ((int) v) + " ms"; });
      fmt2 (&compMake->slider, [] (double v) { return "+" + juce::String (v, 1) + " dB"; });
      fmt2 (&outKnob->slider, [] (double v) { return juce::String (v, 1) + " dB"; });
      fmt2 (&ceilKnob->slider, [] (double v) { return juce::String (v, 1) + " dB"; }); }
    styleButton (limiterOnBtn);
    limiterOnBtn.setClickingTogglesState(true); addAndMakeVisible(limiterOnBtn); limiterOnAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"limiterOn",limiterOnBtn));
    limLabel.setText("LIM",juce::dontSendNotification); limLabel.setColour(juce::Label::textColourId,kMuted); limLabel.setFont(10.0f); limLabel.setJustificationType(juce::Justification::centred); addAndMakeVisible(limLabel);
    const char* bandNames[5]={"Low","Low Mid","Mid","High Mid","High"};
    for(int i=0;i<5;++i){ auto s=juce::String(i+1); eqUI[(size_t)i].gain=makeKnob("eqBand"+s+"Gain",bandNames[i]); eqUI[(size_t)i].gain->label.setFont(juce::Font(juce::FontOptions(12.5f, juce::Font::bold)));
        eqUI[(size_t)i].gain->slider.textFromValueFunction = [] (double v) { return (v >= 0 ? "+" : "") + juce::String (v, 1) + " dB"; }; eqUI[(size_t)i].gain->slider.updateText();
        eqUI[(size_t)i].freq=makeKnob("eqBand"+s+"Freq","Freq"); eqUI[(size_t)i].freq->label.setFont(9.0f);
        if(i>=1&&i<=3) { eqUI[(size_t)i].q=makeKnob("eqBand"+s+"Q","Q"); eqUI[(size_t)i].q->label.setFont(9.0f); }
        eqUI[(size_t)i].onBtn.setButtonText("On"); styleButton (eqUI[(size_t)i].onBtn); eqUI[(size_t)i].onBtn.setClickingTogglesState(true); addAndMakeVisible(eqUI[(size_t)i].onBtn); eqUI[(size_t)i].onAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"eqBand"+s+"On",eqUI[(size_t)i].onBtn));
        // v2 face: Freq/Q mini-knobs and per-band On pills are NOT on the
        // approved face -- components stay attached (parameters unchanged)
        // but hidden, so the visible control set matches the mockup.
        eqUI[(size_t)i].freq->slider.setVisible(false); eqUI[(size_t)i].freq->label.setVisible(false);
        if (eqUI[(size_t)i].q) { eqUI[(size_t)i].q->slider.setVisible(false); eqUI[(size_t)i].q->label.setVisible(false); }
        eqUI[(size_t)i].onBtn.setVisible(false); }
    nrReadoutLabel.setText(juce::String::fromUTF8("NR \xe2\x88\x92""0.0 dB"),juce::dontSendNotification); nrReadoutLabel.setFont(12.0f); nrReadoutLabel.setColour(juce::Label::textColourId,kGoldHi); nrReadoutLabel.setColour(juce::Label::backgroundColourId,kBoxBg); nrReadoutLabel.setJustificationType(juce::Justification::centred); addAndMakeVisible(nrReadoutLabel);
    modeLabel.setText("NOISE / ROOM",juce::dontSendNotification); modeLabel.setColour(juce::Label::textColourId,kGold); modeLabel.setFont(juce::Font(juce::FontOptions(14.0f, juce::Font::bold))); modeLabel.setJustificationType(juce::Justification::centred); addAndMakeVisible(modeLabel);
    humLabel.setText("HUM",juce::dontSendNotification); humLabel.setColour(juce::Label::textColourId,kGold); humLabel.setFont(juce::Font(juce::FontOptions(16.0f, juce::Font::bold))); humLabel.setJustificationType(juce::Justification::centred); addAndMakeVisible(humLabel);
    humHelp.setText(juce::String::fromUTF8("US mains = 60 Hz \xc2\xb7 Auto is fine."),juce::dontSendNotification); humHelp.setColour(juce::Label::textColourId,kMuted); humHelp.setFont(10.0f); humHelp.setJustificationType(juce::Justification::centred); addAndMakeVisible(humHelp);
    humBox.addItemList(juce::StringArray{"Off","Auto","60 Hz","50 Hz"},1); humBox.setLookAndFeel(&nuVoxLnf);
    humBox.setColour(juce::ComboBox::backgroundColourId,kBoxBg); humBox.setColour(juce::ComboBox::textColourId,kGoldHi); humBox.setColour(juce::ComboBox::outlineColourId,kGoldDim); humBox.setColour(juce::ComboBox::arrowColourId,kGold);
    addAndMakeVisible(humBox); humAtt.reset(new juce::AudioProcessorValueTreeState::ComboBoxAttachment(processor.parameters,"humMode",humBox));
    humBox.setVisible(false); // v2: the pill selector below is the visible control
    gateModeBox.addItemList(juce::StringArray{"Expander","Gate"},1); gateModeBox.setLookAndFeel(&nuVoxLnf);
    gateModeBox.setColour(juce::ComboBox::backgroundColourId,kBoxBg); gateModeBox.setColour(juce::ComboBox::textColourId,kGoldHi); gateModeBox.setColour(juce::ComboBox::outlineColourId,kGoldDim); gateModeBox.setColour(juce::ComboBox::arrowColourId,kGold);
    addAndMakeVisible(gateModeBox); gateModeAtt.reset(new juce::AudioProcessorValueTreeState::ComboBoxAttachment(processor.parameters,"gateMode",gateModeBox));
    gateModeBox.setVisible(false); // v2: GATE / EXPANDER pills are the visible control
    // v1.2 FLAVOR selector pills (Victor): the two visible ComboBoxes of
    // this build, styled with the same combo treatment as humBox above.
    // Menu items are exactly the approved names -- descriptive only, no
    // third-party brand names anywhere.
    compFlavorBox.addItemList(juce::StringArray{"Studio Tube","Optical Smooth","Fast Punch","Gentle Level"},1); compFlavorBox.setLookAndFeel(&nuVoxLnf);
    compFlavorBox.setColour(juce::ComboBox::backgroundColourId,kBoxBg); compFlavorBox.setColour(juce::ComboBox::textColourId,kGoldHi); compFlavorBox.setColour(juce::ComboBox::outlineColourId,kGoldDim); compFlavorBox.setColour(juce::ComboBox::arrowColourId,kGold);
    addAndMakeVisible(compFlavorBox); compFlavorAtt.reset(new juce::AudioProcessorValueTreeState::ComboBoxAttachment(processor.parameters,"flavorComp",compFlavorBox));
    eqFlavorBox.addItemList(juce::StringArray{"Clean","Vintage Shelf","Proportional-Q","Wide Musical"},1); eqFlavorBox.setLookAndFeel(&nuVoxLnf);
    eqFlavorBox.setColour(juce::ComboBox::backgroundColourId,kBoxBg); eqFlavorBox.setColour(juce::ComboBox::textColourId,kGoldHi); eqFlavorBox.setColour(juce::ComboBox::outlineColourId,kGoldDim); eqFlavorBox.setColour(juce::ComboBox::arrowColourId,kGold);
    addAndMakeVisible(eqFlavorBox); eqFlavorAtt.reset(new juce::AudioProcessorValueTreeState::ComboBoxAttachment(processor.parameters,"flavorEQ",eqFlavorBox));
    // HUM segmented pills: labels Off / Auto / 50Hz / 60Hz -> humMode choice
    // indices 0=Off, 1=Auto, 2="60", 3="50" (parameter's own choice order)
    const char* humNames[4] = {"Off","Auto","50Hz","60Hz"};
    const int humIndex[4] = {0, 1, 3, 2};
    for (int i=0;i<4;++i){ auto& b = humPills[(size_t)i]; b.setButtonText(humNames[i]); styleButton(b); b.setClickingTogglesState(true); b.setRadioGroupId(11); addAndMakeVisible(b);
        int idx = humIndex[i]; b.onClick = [this, idx]{ if (processor.humModeParam) processor.humModeParam->store((float) idx); }; }
    for(auto* b:{&gatePill,&expPill}){ styleButton (*b); b->setClickingTogglesState(true); b->setRadioGroupId(12); addAndMakeVisible(*b); }
    expPill.onClick=[this]{ if(processor.gateModeParam) processor.gateModeParam->store(0.0f); };
    gatePill.onClick=[this]{ if(processor.gateModeParam) processor.gateModeParam->store(1.0f); };
    for(auto* b:{&noiseButton,&roomButton,&bypassButton,&gateOnBtn,&compOnBtn,&eqOnBtn}){ styleButton (*b); b->setClickingTogglesState(true); addAndMakeVisible(*b); }
    // section on/off buttons stay attached + functional via state, but are
    // not separate visible controls on the approved face
    gateOnBtn.setVisible(false); compOnBtn.setVisible(false); eqOnBtn.setVisible(false);
    bypassButton.setButtonText("BYPASS");
    bypassButton.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff241703));
    bypassButton.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff241703));
    noiseButton.setRadioGroupId(7); roomButton.setRadioGroupId(7); noiseButton.setToggleState(true,juce::dontSendNotification);
    // Pass 2: the photo's NOISE/ROOM control is a sliding toggle, not pills --
    // the pill pair stays wired (syncPillButtons) but hidden; the toggle is
    // the visible control and writes the same mode parameter.
    noiseButton.setVisible(false); roomButton.setVisible(false);
    modeToggle.onChange = [this] (bool room) { if (processor.modeParam) processor.modeParam->store (room ? 1.0f : 0.0f); };
    addAndMakeVisible (modeToggle);
    noiseButton.onClick=[this]{ if(noiseButton.getToggleState()&&processor.modeParam) processor.modeParam->store(0.0f); };
    roomButton.onClick=[this]{ if(roomButton.getToggleState()&&processor.modeParam) processor.modeParam->store(1.0f); };
    bypassAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"bypass",bypassButton));
    // v1.1.0 per-section bypass pills (Victor): same styling path as every
    // other pill (styleButton + NuVoxLookAndFeel); the global pill keeps
    // its always-gold mockup look via its component ID (see
    // drawButtonBackground), the section pills light gold only while
    // their section is bypassed.
    bypassButton.setComponentID ("globalBypass");
    for (auto* b : { &bypassNRBtn, &bypassGateBtn, &bypassCompBtn, &bypassEQBtn, &bypassOutBtn })
    {
        styleButton (*b); // off = dark pill + gold text; on = gold pill + dark text
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    // Design S1: the section pills' label is 11.5pt bold (the face's
    // knob-label size), NOT the TextButton default size. The scoped
    // component IDs let NuVoxLookAndFeel::getTextButtonFont apply that
    // size to these five buttons only -- every approved pill keeps the
    // stock font path untouched.
    bypassNRBtn.setComponentID ("sectionBypassNR");
    bypassGateBtn.setComponentID ("sectionBypassGate");
    bypassCompBtn.setComponentID ("sectionBypassComp");
    bypassEQBtn.setComponentID ("sectionBypassEQ");
    bypassOutBtn.setComponentID ("sectionBypassOut");
    bypassNRBtn.setTooltip ("Bypass Noise Reduction + Hum");
    bypassGateBtn.setTooltip ("Bypass Gate / Expander");
    bypassCompBtn.setTooltip ("Bypass Compressor");
    bypassEQBtn.setTooltip ("Bypass EQ (all 5 bands)");
    bypassOutBtn.setTooltip ("Bypass OUTPUT GAIN only -- the limiter is NOT bypassed; it keeps its own Limiter On switch");
    bypassNRAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"bypassNR",bypassNRBtn));
    bypassGateAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"bypassGate",bypassGateBtn));
    bypassCompAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"bypassComp",bypassCompBtn));
    bypassEQAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"bypassEQ",bypassEQBtn));
    bypassOutAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"bypassOut",bypassOutBtn));
    gateOnAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"gateOn",gateOnBtn));
    compOnAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"compOn",compOnBtn));
    eqOnAtt.reset(new juce::AudioProcessorValueTreeState::ButtonAttachment(processor.parameters,"eqOn",eqOnBtn));
    warnComp.setText(juce::String::fromUTF8("Makeup raises leftover noise too \xe2\x80\x94 raise Attenuation before Makeup if hiss returns."),juce::dontSendNotification); warnComp.setColour(juce::Label::textColourId,kGold); warnComp.setFont(10.0f); addAndMakeVisible(warnComp);
    warnEq.setText(juce::String::fromUTF8("Boosting the top brings leftover hiss back \xe2\x80\x94 raise Attenuation if it fizzes."),juce::dontSendNotification); warnEq.setColour(juce::Label::textColourId,kGold); warnEq.setFont(10.0f); warnEq.setJustificationType(juce::Justification::centredRight); addAndMakeVisible(warnEq);
    syncPillButtons();
    // STANDALONE FIX (Dec 9): setSize(1240,800) at the top of this constructor
    // fired resized() BEFORE the knobs existed -- they are created by
    // makeKnob() during this constructor and only ever receive bounds inside
    // placeKnob(), which runs from resized(). A host that then opens the
    // editor at exactly 1240x800 (the JUCE standalone holder does exactly
    // that) never changes the size, so resized() never fired again and every
    // knob slider + label kept its default 0x0 bounds -- the standalone
    // opened with NO knobs at all, only the EQ graph and the buttons that
    // are direct members. VST hosts that resize on open (PatchWork) masked
    // it, and the FaceShot harness masked it by calling resized() manually.
    // Fix: lay out explicitly now that every component exists, and pin the
    // resize limits so no host can shrink the face below its designed size
    // and clip the absolute layout.
    setResizable (true, true);
    setResizeLimits (1240, 800, 8192, 8192);
    resized();
    startTimerHz(24);
}
NuVoxEditor::~NuVoxEditor(){ setLookAndFeel (nullptr); }

void NuVoxEditor::syncPillButtons()
{
    if (processor.modeParam) { bool room = processor.modeParam->load() > 0.5f; noiseButton.setToggleState(!room, juce::dontSendNotification); roomButton.setToggleState(room, juce::dontSendNotification); if (modeToggle.room != room) { modeToggle.room = room; modeToggle.repaint(); } }
    if (processor.humModeParam) { int hm = (int) std::round (processor.humModeParam->load()); const int humIndex[4] = {0, 1, 3, 2}; for (int i=0;i<4;++i) humPills[(size_t)i].setToggleState (humIndex[i] == hm, juce::dontSendNotification); }
    if (processor.gateModeParam) { bool gate = processor.gateModeParam->load() > 0.5f; gatePill.setToggleState(gate, juce::dontSendNotification); expPill.setToggleState(!gate, juce::dontSendNotification); }
}

void NuVoxEditor::resized(){
    // ---- top bar / footer -------------------------------------------------
    titleLabel.setBounds(getWidth()/2-200, 0, 400, 58);
    byLabel.setBounds(getWidth()/2-200, 58, 400, 18);
    bypassButton.setBounds(getWidth()-142, 22, 118, 40);
    // v1.1.0 per-section bypass pills -- FIX ROUND (Dec 8, Nia FAIL on
    // Item 1): all five pills now sit at the EXACT Design-Notes S3 bounds,
    // 68x24 each, in the section header row (y=103, centred on the title
    // row y=102-128); EQ at its S3.4 left corner (316,363); Output at
    // S3.5 (1093,132) LEFT-aligned with the Output Gain knob / Limiter
    // pill. No approved control moved to make room (Design S3 measured
    // every slot as empty; re-verified in code: NR title ends ~x=222,
    // gate inset well starts y=148, warnEq bounds start x=560, Output
    // Gain value pill starts y=158 -- 2px clear of the pill's bottom).
    bypassNRBtn.setBounds(234, 103, 68, 24);
    bypassGateBtn.setBounds(566, 103, 68, 24);
    bypassCompBtn.setBounds(988, 103, 68, 24);
    bypassEQBtn.setBounds(316, 363, 68, 24);
    bypassOutBtn.setBounds(1093, 132, 68, 24);
    footerLabel.setBounds(18, getHeight()-30, 420, 18);
    versionLabel.setBounds(getWidth()-440, getHeight()-30, 422, 18);

    // ---- LEFT: noise reduction (x 16..300) -- Pass 2 denser layout --------
    placeKnob (attKnob, 34, 158, 110, 132);
    placeKnob (ambKnob, 166, 158, 110, 132);
    nrReadoutLabel.setBounds(36, 318, 106, 22);
    modeLabel.setBounds(16, 384, 284, 20);
    modeToggle.setBounds(88, 412, 140, 34);
    humLabel.setBounds(16, 540, 284, 22);
    for (int i=0;i<4;++i) humPills[(size_t)i].setBounds(24 + i*68, 576, 62, 30);
    humHelp.setBounds(16, 616, 284, 16);

    // ---- MIDDLE TOP: gate / expander inset well (x 322..642, y 148..348) --
    {
        Knob* gk[5]={gateThr,gateDepth,gateAtk,gateHold,gateRel};
        for(int i=0;i<5;++i) placeKnob (gk[i], 330 + i*62, 160, 56, 100, 14);
    }
    gatePill.setBounds(352, 302, 88, 26);   // Pass 2: GATE left, EXPANDER right (photo order)
    expPill.setBounds(448, 302, 88, 26);

    // ---- MIDDLE TOP: compressor (x 660..1056) ------------------------------
    {
        Knob* ck[5]={compThr,compRatio,compAtk,compRel,compMake};
        for(int i=0;i<5;++i) placeKnob (ck[i], 662 + i*59, 160, 55, 100, 14);
    }
    warnComp.setBounds(664, 300, 276, 28);
    // v1.2: compressor FLAVOR pill at the foot of the Compressor section,
    // under the knob row, clear of the GR/ACTIVITY meters (x>=956) --
    // exactly the approved placement mockup.
    compFlavorBox.setBounds(662, 296, 290, 30);
    grMeterRect  = juce::Rectangle<int> (956, 190, 34, 148);
    actMeterRect = juce::Rectangle<int> (1024, 190, 12, 148);

    // ---- MIDDLE BOTTOM: EQ (graph y 398..548, knobs below) -----------------
    warnEq.setBounds(560, 366, 496, 18);
    eqRect = juce::Rectangle<int> (316, 398, 740, 150);
    for(int i=0;i<5;++i){
        int cellX = 316 + i*148;
        auto& band = eqUI[(size_t)i];
        placeKnob (band.gain, cellX+30, 562, 88, 110, 16);
    }
    // v1.2: EQ FLAVOR pill centred at the foot of the EQ section, under
    // the five band knobs -- exactly the approved placement mockup.
    eqFlavorBox.setBounds(470, 704, 320, 32);

    // ---- RIGHT: output (x 1072..1224) ---------------------------------------
    placeKnob (outKnob, 1093, 158, 110, 132);
    limiterOnBtn.setBounds(1093, 322, 110, 28);
    placeKnob (ceilKnob, 1112, 358, 72, 88);
    limLabel.setBounds(1148, 470, 32, 14);   // dot drawn in paint at x 1133
    outMeterRect = juce::Rectangle<int> (1098, 520, 104, 196); // Pass 3: taller ladders, photo proportions
}

void NuVoxEditor::paint(juce::Graphics& g){
    // FINAL MERGE (Dec 8): v3 sharpening -- the background art is generated
    // at 3x and drawn down to the editor size; force high-quality
    // resampling for that draw so the panel hairlines, heartbeat ornaments
    // and inset edges stay razor clean in the host too, not just in the
    // proof render. (Carried from the face-match-v3 tree.)
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    // photographic background panel art (hairlines, heartbeat ornaments, insets baked in)
    if (bgImage.isValid())
        g.drawImage (bgImage, 0, 0, getWidth(), getHeight(), 0, 0, bgImage.getWidth(), bgImage.getHeight());
    else
        g.fillAll (kBg);

    // Design S2/S4 bypassed-state title treatment (colour only, geometry
    // untouched): a bypassed section's title switches 0xfff3d489 -> kMuted
    // and its header icon kGoldHi -> kGoldDim. OUTPUT is the S4 exception:
    // its title/icon NEVER grey (the Limiter stays live); only the gain
    // label + gain value-pill text dim (value pill below, label in
    // timerCallback). EQ has no icon; its title colour is its only cue.
    const bool bNR   = processor.bypassNRParam   != nullptr && processor.bypassNRParam->load()   > 0.5f;
    const bool bGate = processor.bypassGateParam != nullptr && processor.bypassGateParam->load() > 0.5f;
    const bool bComp = processor.bypassCompParam != nullptr && processor.bypassCompParam->load() > 0.5f;
    const bool bEQ   = processor.bypassEQParam   != nullptr && processor.bypassEQParam->load()   > 0.5f;
    const bool bOut  = processor.bypassOutParam  != nullptr && processor.bypassOutParam->load()  > 0.5f;
    const juce::Colour kTitleGold (0xfff3d489);
    auto drawTitle = [&] (int x, int y, const juce::String& t, bool bypassed) {
        g.setColour(bypassed ? kMuted : kTitleGold); g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
        g.drawText(t, x, y, 560, 26, juce::Justification::centredLeft);
    };
    // section icons as in the photo: NR = stacked waves, GATE = gate bars,
    // COMP = compressor knee graph, OUTPUT = speaker
    { g.setColour(bNR ? kGoldDim : kGoldHi); for (int row=0;row<3;++row){ juce::Path wave; for(int px=0;px<=26;++px){ float yy=110.0f+(float)row*7.0f+std::sin((float)px/26.0f*juce::MathConstants<float>::twoPi)*3.0f; if(px==0) wave.startNewSubPath(22.0f,yy); else wave.lineTo(22.0f+(float)px,yy);} g.strokePath(wave, juce::PathStrokeType(2.0f)); } }
    drawTitle(56, 102, "NOISE REDUCTION", bNR);
    { g.setColour(bGate ? kGoldDim : kGoldHi); const float hs[5]={10.0f,17.0f,22.0f,17.0f,10.0f}; for(int i=0;i<5;++i){ g.fillRect(330.0f+(float)i*6.5f, 124.0f-hs[i], 3.4f, hs[i]); } }
    drawTitle(372, 102, "GATE / EXPANDER", bGate);
    { g.setColour(bComp ? kGoldDim : kGoldHi); g.drawLine(668.0f,106.0f,668.0f,126.0f,1.8f); g.drawLine(668.0f,126.0f,694.0f,126.0f,1.8f);
      juce::Path knee; knee.startNewSubPath(670.0f,122.0f); knee.lineTo(680.0f,122.0f); knee.lineTo(686.0f,112.0f); knee.lineTo(693.0f,109.0f); g.strokePath(knee, juce::PathStrokeType(2.0f)); }
    drawTitle(702, 102, "COMPRESSOR", bComp);
    { g.setColour(kGoldHi); juce::Path spk; spk.startNewSubPath(1078.0f,112.0f); spk.lineTo(1083.0f,112.0f); spk.lineTo(1089.0f,106.0f); spk.lineTo(1089.0f,128.0f); spk.lineTo(1083.0f,122.0f); spk.lineTo(1078.0f,122.0f); spk.closeSubPath(); g.fillPath(spk);
      juce::Path arc1, arc2; arc1.addCentredArc(1091.0f,117.0f,6.0f,6.0f,0.0f,-0.9f,0.9f,true); arc2.addCentredArc(1091.0f,117.0f,11.0f,11.0f,0.0f,-0.9f,0.9f,true); g.strokePath(arc1, juce::PathStrokeType(1.8f)); g.strokePath(arc2, juce::PathStrokeType(1.8f)); }
    drawTitle(1108, 102, "OUTPUT", false); // S4: OUTPUT title stays gold in both Output-pill states
    { g.setColour(bEQ ? kMuted : kTitleGold); g.setFont(juce::Font(juce::FontOptions(22.0f, juce::Font::bold))); g.drawText("EQ", 668, 362, 60, 26, juce::Justification::centredLeft); }
    g.setColour(kMuted); g.setFont(9.0f); g.drawText("GATE / EXPANDER", 322, 282, 320, 12, juce::Justification::centred);

    // ---- value pills above every visible knob (mockup) ---------------------
    for (auto& kPtr : knobs)
    {
        auto& k = *kPtr;
        if (! k.slider.isVisible() || k.pillRect.isEmpty()) continue;
        auto r = k.pillRect.toFloat();
        g.setColour (juce::Colour (0x80000000));
        g.fillRoundedRectangle (r.translated (0.0f, 1.5f), 5.0f);
        g.setColour (kBoxBg);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colour (0xff7a5f1e));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        // Design S4: while Output is bypassed, ONLY the Output Gain value
        // pill's TEXT dims (kGoldHi -> kGoldDim); the pill itself, every
        // other value pill, and the CEILING pill stay at full brightness.
        g.setColour ((&k == outKnob && bOut) ? kGoldDim : kGoldHi);
        g.setFont (juce::Font (juce::FontOptions (11.5f, juce::Font::bold)));
        g.drawText (k.slider.getTextFromValue (k.slider.getValue()), k.pillRect, juce::Justification::centred);
    }

    // EQ curve display: fine grid + glowing gold curve over the baked panel
    { auto d=eqRect;
      g.setColour(juce::Colour(0xff1d2126).withAlpha(0.65f));
      for(int i=1;i<4;++i) g.drawHorizontalLine(d.getY()+i*d.getHeight()/4, (float)d.getX()+4, (float)d.getRight()-4);
      for(int i=1;i<40;++i){ float fx=(float)d.getX()+ (float)i*(float)d.getWidth()/40.0f; g.drawVerticalLine((int)fx, (float)d.getY()+4, (float)d.getBottom()-16); }
      juce::Path p; bool st=false; auto& eq=processor.getEQ(0);
      { g.setColour(juce::Colour(0xff2a2f36).withAlpha(0.8f));
        for(int i=1;i<4;++i) g.drawHorizontalLine(d.getY()+i*d.getHeight()/4, (float)d.getX()+4, (float)d.getRight()-4); }
      auto plot = d.reduced(4,4).withTrimmedBottom(14);
      // Live Analyzer (Dec 8, Rev 2): live voice spectrum BEHIND the EQ
      // curve -- a filled silhouette with a bright silver top edge (the
      // Pro-Q-style presentation Sonny approved as the behaviour model),
      // 0 dBFS at the top of the plot, -80 dBFS at the bottom. Bright
      // enough to EQ against while it plays; still quieter than the gold
      // curve and the white noise line.
      { juce::Path sp; bool sst=false;
        for(int px=0;px<plot.getWidth();++px){ double f=20.0*std::pow(1000.0, px/(double)plot.getWidth()); float db=analyzer.getDisplayDbAt(f); float x=(float)plot.getX()+(float)px; float y=(float)plot.getY()+ (float)((0.0-(double)db)/80.0)*(float)plot.getHeight(); y=juce::jlimit((float)plot.getY(),(float)plot.getBottom(),y); if(!sst){sp.startNewSubPath(x,y); sst=true;} else sp.lineTo(x,y); }
        juce::Path sarea = sp; sarea.lineTo((float) plot.getRight(), (float) plot.getBottom()); sarea.lineTo((float) plot.getX(), (float) plot.getBottom()); sarea.closeSubPath();
        g.setColour(juce::Colour(0xff9aa0a8).withAlpha(0.42f)); g.fillPath(sarea);
        g.setColour(juce::Colour(0xffc9ced6).withAlpha(0.75f)); g.strokePath(sp, juce::PathStrokeType(1.4f)); }
      // Live Analyzer Rev 2 (Dec 8, Sonny's direction): the WHITE line --
      // the residual noise floor per frequency (rdAvgOut in dBFS, the same
      // EMA family the numeric NR readout derives from), drawn on the SAME
      // dBFS scale as the voice spectrum so he can see where the room
      // noise sits against his voice, and watch it sink as the NR works.
      // Updates on confirmed pauses and holds between them, like the
      // readout. Drawn over the spectrum fill, under the gold EQ curve.
      if (noiseFloorValid)
      { juce::Path np; bool nst=false;
        const double srA = processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0;
        for(int px=0;px<plot.getWidth();++px){ double f=20.0*std::pow(1000.0, px/(double)plot.getWidth()); double binPos = f / (srA*0.5) * (double)(NoiseReducer::numBins-1); int b0=juce::jlimit(0,NoiseReducer::numBins-1,(int)std::floor(binPos)); int b1=juce::jlimit(0,NoiseReducer::numBins-1,b0+1); float fr=(float)(binPos-std::floor(binPos)); float dbv=noiseFloorDb[(size_t)b0]+fr*(noiseFloorDb[(size_t)b1]-noiseFloorDb[(size_t)b0]); float x=(float)plot.getX()+(float)px; float y=(float)plot.getY()+ (float)((0.0-(double)dbv)/80.0)*(float)plot.getHeight(); y=juce::jlimit((float)plot.getY(),(float)plot.getBottom(),y); if(!nst){np.startNewSubPath(x,y); nst=true;} else np.lineTo(x,y); }
        g.setColour(juce::Colours::white.withAlpha(0.18f)); g.strokePath(np, juce::PathStrokeType(4.5f));
        g.setColour(juce::Colours::white.withAlpha(0.95f)); g.strokePath(np, juce::PathStrokeType(1.8f)); }
      for(int px=0;px<plot.getWidth();++px){ double f=20.0*std::pow(1000.0, px/(double)plot.getWidth()); double db=eq.magnitudeDb(f); float x=(float)plot.getX()+(float)px; float y=(float)plot.getCentreY()-(float)(db/12.0)*(float)plot.getHeight()*0.5f; if(!st){p.startNewSubPath(x,y); st=true;} else p.lineTo(x,y); }
      // area fill under the curve, then glow passes and the bright core
      { juce::Path area = p; area.lineTo((float) plot.getRight(), (float) plot.getBottom()); area.lineTo((float) plot.getX(), (float) plot.getBottom()); area.closeSubPath();
        juce::ColourGradient ag (kGold.withAlpha(0.20f), 0.0f, (float) plot.getY(), kGold.withAlpha(0.0f), 0.0f, (float) plot.getBottom(), false);
        g.setGradientFill(ag); g.fillPath(area); }
      g.setColour(kGold.withAlpha(0.14f)); g.strokePath(p,juce::PathStrokeType(11.0f));
      g.setColour(kGold.withAlpha(0.28f)); g.strokePath(p,juce::PathStrokeType(5.5f));
      g.setColour(kGoldHi); g.strokePath(p,juce::PathStrokeType(2.6f));
      g.setColour(juce::Colour(0xfffff3c4)); g.strokePath(p,juce::PathStrokeType(1.1f));
      g.setColour(kMuted); g.setFont(9.0f);
      const char* fl[7]={"20Hz","100Hz","500Hz","1kHz","5kHz","10kHz","20kHz"};
      const float fv[7]={20,100,500,1000,5000,10000,20000};
      for(int i=0;i<7;++i){ float fx=(float)d.getX()+ std::log10(fv[i]/20.0f)/3.0f*(float)d.getWidth(); g.drawText(fl[i], (int)fx-18, d.getBottom()-13, 44, 11, juce::Justification::centred); }
      g.drawText("+6", d.getX()+4, d.getY()+3, 20, 10, juce::Justification::centredLeft);
      g.drawText("-6", d.getX()+4, d.getBottom()-26, 20, 10, juce::Justification::centredLeft);
      g.drawText("dB", d.getX()+4, d.getCentreY()-5, 20, 10, juce::Justification::centredLeft);
      // Live Analyzer legend (Dec 8, Rev 2): which line is which, top-right
      // inside the graph -- gold EQ curve, grey VOICE spectrum, white NOISE
      // floor line; the numeric NR readout follows, mirrored from the same
      // atomic as the under-knob readout (never a 2nd source).
      { const int ly = d.getY()+5; int lx = d.getRight()-262;
        auto swatch = [&] (juce::Colour c, const juce::String& t, int w) {
            g.setColour(c); g.fillRect((float) lx, (float) ly+4.0f, 16.0f, 2.6f);
            g.setColour(juce::Colour(0xffe8e4da)); g.setFont(9.5f);
            g.drawText(t, lx+20, ly, w, 11, juce::Justification::centredLeft);
            lx += 20 + w + 10; };
        swatch(kGoldHi, "EQ", 16);
        swatch(juce::Colour(0xffc9ced6), "VOICE", 34);
        swatch(juce::Colours::white, "NOISE", 36);
        g.setColour(kGoldHi); g.setFont(9.5f);
        g.drawText("NR " + juce::String::fromUTF8("\xe2\x88\x92") + juce::String(processor.getNrReductionDb(),1) + " dB", lx+2, ly, 62, 11, juce::Justification::centredLeft); }
    }

    // ---- Compressor meters: TWO side by side at the section's right edge ---
    {
        auto r = grMeterRect; float gr = processor.getCompGRDb();
        float frac = Compressor::activityMeterFraction(gr);
        g.setColour(kGold); g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText("GAIN", r.getCentreX()-56, r.getY()-30, 112, 12, juce::Justification::centred);
        g.drawText("REDUCTION", r.getCentreX()-56, r.getY()-18, 112, 12, juce::Justification::centred);
        g.setColour(kBoxBg); g.fillRect(r); g.setColour(juce::Colour(0xff3a3420)); g.drawRect(r);
        const int segs = 24; float segH = (float) r.getHeight() / (float) segs;
        int lit = (int) std::round (frac * (float) segs);
        for (int i=0;i<segs;++i){
            float yy = (float) r.getY() + (float) i * segH;
            if (i < lit) { float dbAt = -(float) i / (float) segs * 18.0f; auto c = dbAt > -3.0f ? juce::Colour(0xff37d67a) : (dbAt > -9.0f ? juce::Colour(0xffffa726) : kGold); g.setColour(c.withAlpha(0.25f)); g.fillRect((float) r.getX()-1.0f, yy, (float) r.getWidth()+2.0f, segH); g.setColour(c); }
            else g.setColour(juce::Colour(0xff262a31));
            g.fillRect((float) r.getX()+1.5f, yy + 1.0f, (float) r.getWidth()-3.0f, segH-2.0f);
        }
        g.setColour(kGold); g.setFont(8.5f);
        for (float db : { -3.0f, -6.0f, -9.0f, -12.0f, -18.0f }) { int yy = r.getY() + (int) ((-db/18.0f) * (float) r.getHeight()) - 4; g.drawText(juce::String((int) db), r.getRight()+2, yy, 24, 9, juce::Justification::centredLeft); }
        g.drawText("0", r.getRight()+2, r.getY()-4, 24, 9, juce::Justification::centredLeft);
    }
    {
        auto r = actMeterRect; float gr = processor.getCompGRDb();
        float frac = Compressor::activityMeterFraction(gr);
        g.setColour(kGold); g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
        g.drawText("ACTIVITY", r.getCentreX()-37, r.getY()-30, 74, 12, juce::Justification::centred);
        int h = r.getHeight();
        g.setColour(kBoxBg); g.fillRect(r); g.setColour(juce::Colour(0xff3a3420)); g.drawRect(r);
        const int segs = 24; float segH = (float) h / (float) segs;
        int lit = (int) std::round (frac * (float) segs);
        for (int i=0;i<segs;++i){
            int fromBottom = segs - 1 - i;
            float yy = (float) r.getY() + (float) i * segH;
            float segFracTop = (float) (fromBottom + 1) / (float) segs;
            bool above10 = segFracTop > (10.0f/18.0f);
            if (fromBottom < lit) g.setColour(above10 ? juce::Colour(0xffff3333) : kGold);
            else g.setColour(above10 ? juce::Colour(0xff2b1a1a) : juce::Colour(0xff1b1e24));
            g.fillRect((float) r.getX()+1.0f, yy + 1.0f, (float) r.getWidth()-2.0f, segH-2.0f);
        }
        int tickY = r.getY() + h - (int) ((10.0f/18.0f) * (float) h);
        g.setColour(kGoldHi); g.drawHorizontalLine(tickY, (float) r.getX()-2, (float) r.getRight()+2);
        g.setColour(kGold); g.setFont(8.5f); g.drawText("-10", r.getRight()+3, tickY-5, 24, 10, juce::Justification::centredLeft);
    }

    // ---- Output stereo LED meters -------------------------------------------
    { auto r = outMeterRect;
      g.setColour(kGold); g.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold))); g.drawText("OUTPUT LEVEL", 1072, r.getY()-24, 152, 14, juce::Justification::centred);
      bool clipOn = processor.getClip();
      if (clipOn) { g.setColour(juce::Colours::red.withAlpha(0.30f)); g.fillEllipse(1115.0f, (float) r.getY()-14, 15.0f, 15.0f); }
      g.setColour(clipOn ? juce::Colours::red : juce::Colour(0xff552222)); g.fillEllipse(1118.0f, (float) r.getY()-11, 9.0f, 9.0f);
      g.setColour(clipOn ? juce::Colours::red : kMuted); g.setFont(8.5f); g.drawText("CLIP", 1130, r.getY()-12, 30, 10, juce::Justification::centredLeft);
      for(int ch=0;ch<2;++ch){
          int mx = r.getX() + 12 + ch*38;
          float db = processor.getOutputLevelDb(ch); float frac = juce::jlimit(0.0f,1.0f,(db+30.0f)/33.0f);
          g.setColour(kBoxBg); g.fillRect(mx, r.getY(), 20, r.getHeight()); g.setColour(juce::Colour(0xff3a3420)); g.drawRect(mx, r.getY(), 20, r.getHeight());
          // Pass 3: ladders rebuilt to the GR meter's finish -- segmented
          // blocks with per-segment glow, full green -> yellow -> orange ->
          // red progression by segment dB, unlit segments dark slate.
          const int segs=32; float segH=(float) r.getHeight()/(float) segs; int lit=(int) std::round(frac*(float) segs);
          for(int i=0;i<segs;++i){ int fromBottom = i; float segDb = -30.0f + ((float) fromBottom + 0.5f) / (float) segs * 33.0f; float yy=(float) r.getBottom() - (float)(fromBottom+1)*segH;
              if (fromBottom < lit) { auto c = segDb > 0.0f ? juce::Colour(0xffff4444) : (segDb > -3.0f ? juce::Colour(0xffff8c1a) : (segDb > -12.0f ? juce::Colour(0xffffd54f) : juce::Colour(0xff37d67a))); g.setColour(c.withAlpha(0.32f)); g.fillRect((float) mx-2.0f, yy-0.5f, 24.0f, segH+1.0f); g.setColour(c); }
              else g.setColour(juce::Colour(0xff262a31)); // dark slate, same as the GR meter's unlit segments
              g.fillRect((float) mx+1.5f, yy+1.0f, 17.0f, segH-2.0f); }
          float pk = processor.getPeakHoldDb(ch); float pf = juce::jlimit(0.0f,1.0f,(pk+30.0f)/33.0f);
          g.setColour(juce::Colours::white); g.drawHorizontalLine(r.getY() + r.getHeight() - (int) (pf * (float) r.getHeight()), (float) mx, (float) mx+20);
          g.setColour(kGold); g.setFont(13.0f); g.drawText(ch==0 ? "L" : "R", mx, r.getBottom()+5, 20, 14, juce::Justification::centred);
      }
      g.setColour(juce::Colour(0xffb8a888)); g.setFont(9.5f);
      for (float db : { 0.0f, -3.0f, -6.0f, -12.0f, -18.0f }) { float f = (db+30.0f)/33.0f; int yy = r.getBottom() - (int) (f * (float) r.getHeight()) - 5; g.drawText(juce::String((int) db), r.getRight()-28, yy, 26, 10, juce::Justification::centredLeft); }
    }
    // ---- LIM indicator -------------------------------------------------------
    { float lgr = processor.getLimiterGRDb(); bool lit = lgr > 0.1f;
      if (lit) { g.setColour(kGoldHi.withAlpha(0.30f)); g.fillEllipse(1127.0f, 469.0f, 17.0f, 17.0f); }
      g.setColour(lit ? kGoldHi : juce::Colour(0xff3a3428)); g.fillEllipse(1130.0f, 472.0f, 11.0f, 11.0f);
      g.setColour(kMuted); g.setFont(8.5f); g.drawText("peak -" + juce::String(processor.getLimiterPeakGRDb(),1) + " dB", 1072, 736, 152, 11, juce::Justification::centred); }

    // warnings: visible only while their condition holds (unchanged logic)
    float makeup = processor.compMakeupParam ? processor.compMakeupParam->load() : 0;
    float att = processor.attenuationParam ? processor.attenuationParam->load() : 50;
    warnComp.setVisible (makeup > 0 && att < 30);
    float b5 = processor.eqGainParam[4] ? processor.eqGainParam[4]->load() : 0;
    float b4 = processor.eqGainParam[3] ? processor.eqGainParam[3]->load() : 0;
    warnEq.setVisible ((b5 > 3.0f || b4 > 6.0f) && att < 30);
}
//==============================================================================
void NuVoxEditor::timerCallback()
{
    refreshGateDepthAttachment();
    syncPillButtons();
    // Design S4: the OUTPUT GAIN knob label (a Label component, not
    // paint()-drawn) dims kGold -> kMuted while Output Gain is bypassed;
    // the OUTPUT title itself stays gold (see paint()).
    if (outKnob != nullptr)
    {
        const bool bOutNow = processor.bypassOutParam != nullptr && processor.bypassOutParam->load() > 0.5f;
        const auto want = bOutNow ? kMuted : kGold;
        if (outKnob->label.findColour (juce::Label::textColourId) != want)
            outKnob->label.setColour (juce::Label::textColourId, want);
    }
    nrReadoutLabel.setText (juce::String::fromUTF8("NR \xe2\x88\x92") + juce::String (processor.getNrReductionDb(), 1) + " dB", juce::dontSendNotification);
    // Live Analyzer (Dec 8): drain the post-EQ tap and run the FFT here, on
    // the message thread -- the audio thread only copied samples.
    {
        analyzer.setSampleRate (processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0);
        float buf[4096];
        int got;
        while ((got = processor.drainAnalyzerTap (buf, 4096)) > 0)
            analyzer.pushSamples (buf, got);
        analyzer.update();
        noiseFloorValid = processor.getNoiseFloorDb (noiseFloorDb);
    }
    repaint();
}
void NuVoxEditor::refreshGateDepthAttachment (bool force)
{
    if (gateDepth == nullptr || processor.gateModeParam == nullptr) return;
    int mode = (int) std::round (processor.gateModeParam->load()); // 0=Expander, 1=Gate
    if (! force && mode == lastGateMode) return;
    lastGateMode = mode;
    bool gateMode = (mode == 1);
    gateDepth->att.reset (new juce::AudioProcessorValueTreeState::SliderAttachment (
        processor.parameters, gateMode ? "gateDepthGate" : "gateDepthExp", gateDepth->slider));
    gateDepth->label.setText (gateMode ? "RANGE" : "RATIO", juce::dontSendNotification);
    if (gateMode)
    {
        gateDepth->slider.textFromValueFunction = [] (double v) { return "-" + juce::String (std::abs (v), 1) + " dB"; };
        gateDepth->slider.valueFromTextFunction = [] (const juce::String& t) { return std::abs (t.getDoubleValue()); };
    }
    else
    {
        gateDepth->slider.textFromValueFunction = [] (double v) { return juce::String (v, 1) + ":1"; };
        gateDepth->slider.valueFromTextFunction = [] (const juce::String& t) { return t.getDoubleValue(); };
    }
    gateDepth->slider.updateText();
}
