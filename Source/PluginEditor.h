#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <array>

class RusticStudioLookAndFeel : public juce::LookAndFeel_V4
{
public:
    RusticStudioLookAndFeel();

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                         float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                         juce::Slider& slider) override;

    void drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH,
                       juce::ComboBox& box) override;

    void drawButtonBackground (juce::Graphics& g, juce::Button& button,
                             const juce::Colour& backgroundColour,
                             bool isHighlighted, bool isDown) override;

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                           bool isHighlighted, bool isDown) override;
};

class UserComboBox : public juce::ComboBox
{
public:
    std::function<void()> onUserPopupOpened;

    void showPopup() override
    {
        if (onUserPopupOpened) onUserPopupOpened();
        juce::ComboBox::showPopup();
    }
};

class AnalogVuMeter : public juce::Component, private juce::Timer
{
public:
    explicit AnalogVuMeter (BenBocazStudioProProcessor& proc);
    void setShowGainReduction (bool gr) { showGR = gr; lastPaintedNeedle = -1.0f; repaint(); }
    bool isShowingGainReduction() const { return showGR; }

    void paint (juce::Graphics& g) override;

private:
    void timerCallback() override;
    BenBocazStudioProProcessor& processor;
    float smoothedNeedle = 0.0f;
    float lastPaintedNeedle = -1.0f;
    bool showGR = false;
};

class Studio4MicStagePad : public juce::Component, private juce::Timer
{
public:
    explicit Studio4MicStagePad (BenBocazStudioProProcessor& proc);
    ~Studio4MicStagePad() override;

    void setShangriLaImage (const juce::Image& img) { shangriLaImg = img; repaint(); }
    void setCanyonImage (const juce::Image& img)    { canyonImg = img; repaint(); }
    void setVolcanoOpenImage (const juce::Image& img)   { volcanoOpenImg = img; repaint(); }
    void setVolcanoClosedImage (const juce::Image& img) { volcanoClosedImg = img; repaint(); }
    void setSourceImage (int idx, const juce::Image& img);
    void setMicImage (int idx, const juce::Image& img);
    void setFarMicImage (int idx, const juce::Image& img);

    void setSnapToCenter (bool snap) { snapToCenter = snap; }
    void setLinkAirDecca (bool link) { linkAirDecca = link; repaint(); }
    bool isAirDeccaLinked() const { return linkAirDecca; }
    void setShowTipsOverlay (bool show) { showTipsOverlay = show; repaint(); }
    void setSelectedStand (int idx);
    int getSelectedStand() const { return selectedStand; }
    void centerStand (int idx);

    std::function<void (int)> onSelectedStandChanged;

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;

private:
    struct VisualSnapshot
    {
        bool roomOn = true, phaseSafe = true, mainStereo = false;
        int modeIdx = 1, roomIdx = 0, wallsLive = 1, sourceIdx = 0, monitorIdx = 0, soloIdx = -1;
        float pairSpread = 1.0f;
        std::array<float, 4> x {}, y {}, g {};

        bool differsFrom (const VisualSnapshot& o) const noexcept
        {
            if (roomOn != o.roomOn || phaseSafe != o.phaseSafe || mainStereo != o.mainStereo
                || modeIdx != o.modeIdx || roomIdx != o.roomIdx || wallsLive != o.wallsLive
                || sourceIdx != o.sourceIdx || monitorIdx != o.monitorIdx || soloIdx != o.soloIdx
                || std::abs (pairSpread - o.pairSpread) > 0.001f)
                return true;

            for (size_t i = 0; i < 4; ++i)
            {
                if (std::abs (x[i] - o.x[i]) > 0.0005f
                    || std::abs (y[i] - o.y[i]) > 0.0005f
                    || std::abs (g[i] - o.g[i]) > 0.001f)
                    return true;
            }
            return false;
        }
    };

    void timerCallback() override;
    VisualSnapshot captureSnapshot() const;
    void beginDragGesture (int standIdx);
    void endDragGesture();
    juce::Point<float> getStandBasePos (int idx, juce::Rectangle<float> area) const;
    float getStandScale (int idx) const;
    float getStandVisualHeight (int idx, float scale) const;
    juce::Rectangle<float> getStandTagRect (int idx, juce::Rectangle<float> area) const;
    int findTargetStand (juce::Point<float> pt, juce::Rectangle<float> area, float& outMinDist, bool preferSelected) const;
    void updateStandFromBasePoint (int idx, juce::Point<float> targetBase, juce::Rectangle<float> area);
    void drawAmpFallback (juce::Graphics& g, float cx, float floorY, int sourceIdx, float scale, float alpha) const;
    void drawTipsOverlay (juce::Graphics& g, juce::Rectangle<float> area, int sourceIdx) const;

    BenBocazStudioProProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;

    juce::Image shangriLaImg, canyonImg, volcanoOpenImg, volcanoClosedImg;
    std::array<juce::Image, 7> sourceImgs;
    std::array<juce::Image, 4> micImgs;
    std::array<juce::Image, 2> farMicImgs;

    VisualSnapshot lastSnapshot;
    bool snapshotInitialized = false;
    bool snapToCenter = true;
    bool linkAirDecca = true;
    bool showTipsOverlay = false;
    bool isDragging = false;
    bool dragGestureActive = false;
    int dragGestureStand = -1;
    bool dragGestureLinked = false;
    int selectedStand = 0;
    int hoveredStand = -1;
    juce::Point<float> dragOffset { 0.0f, 0.0f };
};

class BloomButton : public juce::Button
{
public:
    BloomButton() : juce::Button ("Bloom") {}

    void setBloomState (int newState)
    {
        newState = std::clamp (newState, 0, 2);
        if (state != newState)
        {
            state = newState;
            repaint();
        }
    }

    int getBloomState() const noexcept { return state; }

    void paintButton (juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool /*isDown*/) override
    {
        auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        const float corner = 6.0f;

        juce::Colour bgTop, bgBot, borderCol, textCol;
        juce::String labelText;
        const juce::String dot = juce::String::charToString (0x00b7);

        if (state == 0)
        {
            bgTop     = juce::Colour (0xff26282c);
            bgBot     = juce::Colour (0xff191b1e);
            borderCol = shouldDrawButtonAsHighlighted ? juce::Colour (0xff7a808a) : juce::Colour (0xff454a52);
            textCol   = juce::Colour (0xffa8b0bc);
            labelText = "Bloom";
        }
        else if (state == 1)
        {
            bgTop     = juce::Colour (0xff4d361c);
            bgBot     = juce::Colour (0xff2c1f10);
            borderCol = juce::Colour (0xffd89b44);
            textCol   = juce::Colour (0xfff6cf88);
            labelText = "Bloom " + dot + " Subtle";
        }
        else
        {
            bgTop     = juce::Colour (0xff8a561e);
            bgBot     = juce::Colour (0xff52310f);
            borderCol = juce::Colour (0xffffc66d);
            textCol   = juce::Colour (0xfffff2d6);
            labelText = "Bloom " + dot + " Deep";
        }

        juce::ColourGradient grad (bgTop, bounds.getX(), bounds.getY(),
                                   bgBot, bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bounds, corner);

        if (state > 0)
        {
            g.setColour (borderCol.withAlpha (state == 2 ? 0.30f : 0.15f));
            g.drawRoundedRectangle (bounds.expanded (0.5f), corner, 2.5f);
        }

        g.setColour (borderCol);
        g.drawRoundedRectangle (bounds, corner, 1.25f);

        g.setColour (textCol);
        g.setFont (juce::Font (juce::FontOptions (15.0f).withName ("Georgia").withStyle ("Bold Italic")));
        g.drawFittedText (labelText, bounds.toNearestInt().reduced (6, 0), juce::Justification::centred, 1);
    }

private:
    int state = 0;
};

class BenBocazStudioProEditor : public juce::AudioProcessorEditor,
                                private juce::Timer
{
public:
    explicit BenBocazStudioProEditor (BenBocazStudioProProcessor&);
    ~BenBocazStudioProEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void loadEmbeddedImages();
    void openIRFileChooser();
    void applyFactoryPreset (int idx);
    void updateSoloButtonsUI();
    void updateSelectedStandButtonsUI (int selIdx);
    void updateHqModeButtonText();
    void updateModeVisuals (int modeIdx);
    void endLinkedFarGesture();
    void setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text);
    void setupStandKnob (juce::Slider& slider, juce::TextButton& selectBtn, const juce::String& text, int standIdx);
    void setupCombo (juce::ComboBox& box, const juce::StringArray& items, juce::Label& label, const juce::String& text);

    BenBocazStudioProProcessor& audioProcessor;
    RusticStudioLookAndFeel rusticLAF;
    AnalogVuMeter vuMeter;
    Studio4MicStagePad roomPad;

    juce::Image chassisImage;
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool stageExpanded = false;
    bool syncingFarGains = false;
    bool isApplyingPreset = false;
    bool sourcePopupWasActive = false;
    int sourceGraceTicks = 0;
    int linkedFarPartnerIdx = -1;
    int lastModeIdx = -1;
    bool lastHqBtnState = true;
    juce::String lastIrName;

    juce::Label presetLbl;
    juce::ComboBox presetBox;
    juce::ToggleButton snapCenterBtn { "SNAP CENTER" };
    juce::ToggleButton link34Btn     { "LINK 3+4" };
    juce::TextButton centerSelBtn   { "CENTER MIC" };
    juce::ToggleButton hqModeBtn     { "MIXING 4x HQ" };
    BloomButton bloomBtn;
    juce::TextButton expandStageBtn { "EXPAND STAGE" };

    juce::TextButton solo1Btn { "S" }, solo2Btn { "S" }, solo3Btn { "S" }, solo4Btn { "S" };
    juce::TextButton mic1SelBtn, mic2SelBtn, mic3SelBtn, mic4SelBtn;

    juce::ToggleButton phaseAlignBtn { "PHASE SAFE" };
    juce::ToggleButton phaseInvBtn   { "POLARITY INV" };
    juce::ToggleButton vocalModBtn   { "VOCAL MIC MOD" };
    juce::ToggleButton roomDeMudBtn  { "DE-MUD" };
    juce::ToggleButton mainStereoBtn { "MAIN STEREO" };
    juce::ToggleButton roomOnBtn     { "ROOM ON" };
    juce::ToggleButton chamberOnBtn  { "ON" };
    juce::ToggleButton eqOnBtn       { "EQ ON" };
    juce::ToggleButton compOnBtn     { "COMP ON" };
    juce::ToggleButton compScLinkBtn { "SC LINK" };
    juce::ToggleButton compScFiltBtn { "SC FILTER" };
    juce::ToggleButton parCompOnBtn  { "PAR CRUSH" };
    juce::TextButton vuModeBtn       { "VU: OUT" };
    juce::TextButton loadIRBtn       { "LOAD IR (.WAV)" };
    juce::Label irNameLbl;

    UserComboBox sourceBox;
    juce::ComboBox modeBox, chainBox, vocalSrcBox, vocalTgtBox, monitorBox, roomBox, wallsBox, eqTubeBox, chamberBox;
    juce::ComboBox eqTypeBox, eqLowFreqBox, eqMidFreqBox, eqHighFreqBox, compBox, parRouteBox;
    juce::Label modeLbl, chainLbl, vocalSrcLbl, vocalTgtLbl, sourceLbl, monitorLbl, roomLbl, wallsLbl, eqTubeLbl, chamberLbl;
    juce::Label eqTypeLbl, compLbl, parRouteLbl;

    juce::Slider vocalInSlider, vocalOutSlider, driveSlider;
    juce::Slider mic1GainSlider, mic2GainSlider, mic3GainSlider, mic4GainSlider;
    juce::Slider pairWidthSlider, deccaWidthSlider;
    juce::Slider chMixSlider, chDecaySlider, chPreSlider, chWidthSlider;
    juce::Slider eqHpfSlider, eqLowSlider, eqMidSlider, eqHighSlider;
    juce::Slider compThreshSlider, compMixSlider, parAmtSlider, outGainSlider;

    juce::Label vocalInLbl, vocalOutLbl, driveLbl;
    juce::Label pairWidthLbl, deccaWidthLbl;
    juce::Label chMixLbl, chDecayLbl, chPreLbl, chWidthLbl;
    juce::Label eqHpfLbl, eqLowLbl, eqMidLbl, eqHighLbl;
    juce::Label compThreshLbl, compMixLbl, parAmtLbl, outGainLbl;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> phaseAlignAtt, phaseInvAtt, hqModeAtt, vocalModAtt, roomDeMudAtt, mainStereoAtt, roomOnAtt, chamberOnAtt;
    std::unique_ptr<ButtonAtt> eqOnAtt, compOnAtt, compScLinkAtt, compScFiltAtt, parCompOnAtt;
    std::unique_ptr<ComboAtt>  modeAtt, chainAtt, vocalSrcAtt, vocalTgtAtt, sourceAtt, monitorAtt, roomAtt, wallsAtt, eqTubeAtt, chamberAtt;
    std::unique_ptr<ComboAtt>  eqTypeAtt, eqLowFreqAtt, eqMidFreqAtt, eqHighFreqAtt, compAtt, parRouteAtt;
    std::unique_ptr<SliderAtt> vocalInAtt, vocalOutAtt, driveAtt;
    std::unique_ptr<SliderAtt> mic1GainAtt, mic2GainAtt, mic3GainAtt, mic4GainAtt;
    std::unique_ptr<SliderAtt> pairWidthAtt, deccaWidthAtt;
    std::unique_ptr<SliderAtt> chMixAtt, chDecayAtt, chPreAtt, chWidthAtt;
    std::unique_ptr<SliderAtt> eqHpfAtt, eqLowAtt, eqMidAtt, eqHighAtt;
    std::unique_ptr<SliderAtt> compThreshAtt, compMixAtt, parAmtAtt, outGainAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BenBocazStudioProEditor)
};
