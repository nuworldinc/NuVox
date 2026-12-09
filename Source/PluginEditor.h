#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "SpectrumAnalyzer.h"

//==============================================================================
// v1.1.0 FACE MATCH v2 (Victor): the face is composited from rendered image
// assets (BinaryData): a photographic black/gold background panel and a
// brushed-gold knob image rotated in code. See Victor-Build-Notes.md.
class NuVoxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void setKnobImage (juce::Image img) { knobImage = img; }
    void setKnobLargeImage (juce::Image img) { knobLargeImage = img; } // Pass 3: large-knob art (diameter >= 68)
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPosProportional, float rotaryStartAngle,
                           float rotaryEndAngle, juce::Slider& slider) override;
    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                               const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted,
                               bool shouldDrawButtonAsDown) override;
    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override;
    juce::Font getTextButtonFont (juce::TextButton& button, int buttonHeight) override;
private:
    juce::Image knobImage;
    juce::Image knobLargeImage;
};

// Pass 2: NOISE/ROOM sliding toggle (photo) -- gold knob on a dark track.
struct ModeToggle : public juce::Component
{
    bool room = false;
    std::function<void (bool)> onChange;
    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xfff0cd82)); g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
        g.drawText ("NOISE", 0, (int) b.getCentreY() - 8, 36, 16, juce::Justification::centredRight);
        g.drawText ("ROOM", getWidth() - 38, (int) b.getCentreY() - 8, 38, 16, juce::Justification::centredLeft);
        auto track = juce::Rectangle<float> (42.0f, b.getCentreY() - 13.0f, getWidth() - 84.0f, 26.0f);
        g.setColour (juce::Colour (0x90000000)); g.fillRoundedRectangle (track.translated (0.0f, 2.0f), 13.0f);
        juce::ColourGradient tg (juce::Colour (0xff05060a), track.getX(), track.getY(), juce::Colour (0xff1c1f24), track.getX(), track.getBottom(), false);
        g.setGradientFill (tg); g.fillRoundedRectangle (track, 13.0f);
        g.setColour (juce::Colour (0xffa8823c)); g.drawRoundedRectangle (track.reduced (0.5f), 13.0f, 1.2f);
        float kx = room ? track.getRight() - 13.0f : track.getX() + 13.0f;
        auto kc = juce::Point<float> (kx, track.getCentreY());
        g.setColour (juce::Colour (0xffe3bc66).withAlpha (0.35f)); g.fillEllipse (kc.x - 17.0f, kc.y - 17.0f, 34.0f, 34.0f);
        g.setColour (juce::Colour (0xa0000000)); g.fillEllipse (kc.x - 11.0f, kc.y - 9.0f, 22.0f, 22.0f);
        juce::ColourGradient kg (juce::Colour (0xffffe9b0), kc.x - 8.0f, kc.y - 10.0f, juce::Colour (0xffb8860b), kc.x + 6.0f, kc.y + 11.0f, false);
        g.setGradientFill (kg); g.fillEllipse (kc.x - 11.0f, kc.y - 11.0f, 22.0f, 22.0f);
        g.setColour (juce::Colour (0xfffff6cf).withAlpha (0.8f)); g.fillEllipse (kc.x - 6.0f, kc.y - 8.5f, 9.0f, 5.0f);
    }
    void mouseUp (const juce::MouseEvent&) override { room = ! room; if (onChange) onChange (room); repaint(); }
};

//==============================================================================
// v1.2 FLAVOR selector pill (Victor): a ComboBox with the face's existing
// combo treatment (NuVoxLookAndFeel::drawComboBox) whose CLOSED text is
// painted in the approved placement-mockup style --
//   "FLAVOR  <Name>  [DEFAULT]"  with the arrow at the right.
// The decoration is PAINT-ONLY: the box's label text is never touched, so
// getSelectedItemIndex()/the ComboBoxAttachment keep working exactly as
// stock (JUCE returns -1 from getSelectedItemIndex if the label text does
// not equal the item text -- decorating via setText() would break the
// attachment). Menu items are the plain flavor names, exactly as approved.
struct FlavorComboBox : public juce::ComboBox
{
    FlavorComboBox()
    {
        // The stock ComboBox renders its selection through an internal
        // Label child, which would double-draw under this custom paint.
        // Hide the label component (its TEXT is untouched -- the
        // attachment and getSelectedItemIndex() read the text, not the
        // visibility).
        hideInternalLabel();
    }
    void hideInternalLabel()
    {
        for (auto* child : getChildren())
            if (dynamic_cast<juce::Label*> (child) != nullptr)
                child->setVisible (false);
    }
    void paint (juce::Graphics& g) override
    {
        hideInternalLabel();
        auto bounds = getLocalBounds();
        getLookAndFeel().drawComboBox (g, bounds.getWidth(), bounds.getHeight(), false,
                                       bounds.getWidth() - 24, 0, 24, bounds.getHeight(), *this);
        const int idx = getSelectedItemIndex();
        const juce::String name = idx >= 0 ? getItemText (idx) : juce::String();
        g.setColour (juce::Colour (0xff9a7a30));
        g.setFont (juce::Font (juce::FontOptions (10.0f, juce::Font::bold)));
        g.drawText ("FLAVOR", 14, 0, 52, bounds.getHeight(), juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xfff6d786));
        g.setFont (juce::Font (juce::FontOptions (13.5f, juce::Font::bold)));
        g.drawText (name, 66, 0, juce::jmax (0, bounds.getWidth() - 66 - 96), bounds.getHeight(), juce::Justification::centredLeft);
        if (idx == 0)
        {
            auto tag = juce::Rectangle<float> ((float) bounds.getWidth() - 24.0f - 64.0f,
                                               (float) bounds.getHeight() * 0.5f - 8.0f, 58.0f, 16.0f);
            g.setColour (juce::Colour (0xff9a7a30));
            g.drawRoundedRectangle (tag, 8.0f, 1.0f);
            g.setColour (juce::Colour (0xffe3bc66));
            g.setFont (juce::Font (juce::FontOptions (8.5f, juce::Font::bold)));
            g.drawText ("DEFAULT", tag.toNearestInt(), juce::Justification::centred);
        }
    }
};

class NuVoxEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit NuVoxEditor (NuVoxProcessor& p);
    ~NuVoxEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
private:
    void timerCallback() override;
    void refreshGateDepthAttachment (bool force = false);
    void syncPillButtons();
    NuVoxProcessor& processor;
    NuVoxLookAndFeel nuVoxLnf;
    juce::Image bgImage;
    struct Knob { juce::Slider slider; juce::Label label; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att; juce::Rectangle<int> pillRect; };
    Knob* makeKnob(const juce::String& param, const juce::String& name);
    void placeKnob (Knob* k, int x, int y, int w, int sliderH, int labelH = 16);
    std::vector<std::unique_ptr<Knob>> knobs;
    Knob* attKnob=nullptr; Knob* ambKnob=nullptr;
    Knob* gateThr=nullptr; Knob* gateDepth=nullptr; Knob* gateAtk=nullptr; Knob* gateHold=nullptr; Knob* gateRel=nullptr;
    int lastGateMode = -1; // Fix Item 6a: mode seen by the editor on the last tick
    Knob* compThr=nullptr; Knob* compRatio=nullptr; Knob* compAtk=nullptr; Knob* compRel=nullptr; Knob* compMake=nullptr;
    Knob* outKnob=nullptr; Knob* ceilKnob=nullptr;
    juce::TextButton limiterOnBtn{"Limiter On"}; std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> limiterOnAtt;
    juce::Label limLabel;
    struct EqBandUI { Knob* gain=nullptr; Knob* freq=nullptr; Knob* q=nullptr; juce::TextButton onBtn; std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> onAtt; };
    std::array<EqBandUI,5> eqUI;
    juce::Label titleLabel, byLabel, versionLabel, humLabel, humHelp, warnComp, warnEq, footerLabel;
    juce::Label nrReadoutLabel;   // ReSpec Item 6: live "NR -x.x dB" readout (paint-only, not a parameter)
    juce::Label modeLabel;        // "NOISE / ROOM" caption above the mode toggle
    ModeToggle modeToggle;        // Pass 2: sliding toggle replacing the Noise/Room pill pair
    juce::TextButton noiseButton{"Noise"}, roomButton{"Room"}, bypassButton{"Bypass"}, gateOnBtn{"Gate On"}, compOnBtn{"Comp On"}, eqOnBtn{"EQ On"};
    // v1.1.0 per-section bypass pills (Victor): one small pill per section,
    // same pill styling as the global BYPASS; gold only while engaged.
    // bypassOutBtn bypasses the OUTPUT GAIN only -- the limiter keeps its
    // own Limiter On switch (its tooltip says so).
    juce::TextButton bypassNRBtn{"BYPASS"}, bypassGateBtn{"BYPASS"}, bypassCompBtn{"BYPASS"}, bypassEQBtn{"BYPASS"}, bypassOutBtn{"BYPASS"};
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassNRAtt, bypassGateAtt, bypassCompAtt, bypassEQAtt, bypassOutAtt;
    // v2 segmented pill selectors (mockup style; they write the same choice
    // parameters the hidden combo boxes below are attached to)
    std::array<juce::TextButton,4> humPills;
    juce::TextButton gatePill{"Gate"}, expPill{"Expander"};
    juce::ComboBox humBox, gateModeBox;
    // v1.2 flavor selector pills (visible controls; same ComboBox +
    // attachment pattern as humBox/gateModeBox above)
    FlavorComboBox compFlavorBox, eqFlavorBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> compFlavorAtt, eqFlavorAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt, gateOnAtt, compOnAtt, eqOnAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> humAtt, gateModeAtt;
    juce::Rectangle<int> eqRect;
    // Live Analyzer (Dec 8): editor-thread spectrum engine + the NR curve
    // snapshot the paint() reads (same data the numeric readout averages).
    SpectrumAnalyzer analyzer;
    std::array<float, NoiseReducer::numBins> noiseFloorDb {};
    bool noiseFloorValid = false;
    // Meter geometry, set in resized() and consumed by paint()
    juce::Rectangle<int> grMeterRect, actMeterRect, outMeterRect;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NuVoxEditor)
};
