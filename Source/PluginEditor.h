#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

enum class StudioKnobStyle : int
{
    VintageBrass  = 0,
    CompGraphite  = 1,
    ChamberCopper = 2,
    EqInnerBrass  = 3
};

enum class EditorViewMode : int
{
    Rack   = 0,
    Studio = 1,
    Stage  = 2
};

//==============================================================================
// Cache compartido de imagenes, perillas 2x por zona, caratulas VU, fondo y salas 2x
// (1 sola copia para todas las instancias; se libera 100% al cerrar editores)
//==============================================================================
struct SharedStudioAssets
{
    SharedStudioAssets();

    const juce::Image& getOrCreateKnobCapCache (int diameterPx, StudioKnobStyle style = StudioKnobStyle::VintageBrass);
    const juce::Image& getOrCreateVuFaceplate (int width, int height, bool showGR);
    const juce::Image& getOrCreateEditorBg (int width, int height, EditorViewMode viewMode);
    const juce::Image& getOrCreateStageRoomBg (int roomIdx, int wallsLive, int width, int height);

    // Carga bajo demanda (Lazy Loading): decodifica cada fuente/sala solo cuando se usa (~70% menos RAM UI!)
    const juce::Image& getSourceImage (int idx);
    const juce::Image& getFrfrGuitarImage();
    const juce::Image& getFrfrBassImage();
    const juce::Image& getLineDirectImage();

    juce::Image logoImage;
    juce::Image neonTitleImg;
    std::array<juce::Image, 4> micImgs;
    std::array<juce::Image, 2> farMicImgs;

private:
    juce::Image loadRoomRawTemp (int visualSlot) const;
    juce::Image loadChassisTemp() const;
    static juce::Image loadBinaryResourceImage (int resIdx);

    int chassisResIdx = -1;
    std::array<int, 4> roomResIdx { -1, -1, -1, -1 }; // 0: Shangri-La, 1: Canyon, 2: Volcano Closed, 3: Volcano Open
    std::array<int, 7> sourceResIdx { -1, -1, -1, -1, -1, -1, -1 };
    int frfrGuitarResIdx = -1, frfrBassResIdx = -1, lineDirectResIdx = -1;
    std::array<juce::Image, 7> sourceImgs;
    juce::Image frfrGuitarImg, frfrBassImg, lineDirectImg;
    std::map<std::pair<int, int>, juce::Image> knobCapCache;

    juce::Image vuFaceOut, vuFaceGr;
    int vuOutW = 0, vuOutH = 0;
    int vuGrW  = 0, vuGrH  = 0;

    juce::Image bgNormal, bgExpanded, bgRack;
    int bgNormW = 0, bgNormH = 0;
    int bgExpW  = 0, bgExpH  = 0;
    int bgRackW = 0, bgRackH = 0;

    // 4 estados visuales de sala (Studio A, Studio B, Volcano Closed, Volcano Open)
    // x 2 tamanos (Normal y Expand Stage) para cero thrashing si hay 2 ventanas distintas abiertas
    std::array<juce::Image, 8> stageRoomCache;
    std::array<int, 8> stageRoomW { 0, 0, 0, 0, 0, 0, 0, 0 };
    std::array<int, 8> stageRoomH { 0, 0, 0, 0, 0, 0, 0, 0 };
};

//==============================================================================
// RusticStudioLookAndFeel (Perillas Vintage por Zona en RAM Retina 2x:
// Bronce en Preamp/Stage/Master, Grafito en Compresor, Cobre en Chambers)
//==============================================================================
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

private:
    juce::SharedResourcePointer<SharedStudioAssets> assets;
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

//==============================================================================
// AnalogHpfKnob (Perilla hardware HPF con serigrafia de frecuencias y peso tactil)
//==============================================================================
//==============================================================================
// StudioEqSlotButton (Tecla vintage de canal EQ con micro-LED propio por mic)
//==============================================================================
class StudioEqSlotButton : public juce::Button
{
public:
    StudioEqSlotButton (const juce::String& name, juce::Colour accentCol)
        : juce::Button (name), accent (accentCol)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setSelected (bool sel)     { if (selected != sel)     { selected = sel; repaint(); } }
    void setModuleActive (bool act) { if (moduleActive != act) { moduleActive = act; repaint(); } }

    void paintButton (juce::Graphics& g, bool isMouseOverButton, bool) override;

private:
    juce::Colour accent;
    bool selected = false;
    bool moduleActive = false;
};

class AnalogHpfKnob : public juce::Component
{
public:
    explicit AnalogHpfKnob (juce::AudioProcessorValueTreeState& apvtsRef);
    void rebindParameter (juce::AudioProcessorValueTreeState& apvtsRef, const juce::String& paramId);
    std::function<void (float)> onUserValueChanged;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;

private:
    float valueToAngle (float hz) const noexcept;

    juce::SharedResourcePointer<SharedStudioAssets> assets;
    std::unique_ptr<juce::ParameterAttachment> hpfAtt;
    float currentHz = 20.0f;
    float dragStartHz = 20.0f;
    float dragStartY = 0.0f;
    bool isDragging = false;
    bool isHovered = false;
};

//==============================================================================
// DualConcentricEqKnob (Perilla Concentrica Doble estilo Neve 1073 — 0 Menus!)
// - Anillo exterior estriado: selector discreto de frecuencia con serigrafia
// - Centro de bronce cepillado: ganancia (-12..+12 dB) con peso tactil (420 px)
//==============================================================================
class DualConcentricEqKnob : public juce::Component
{
public:
    DualConcentricEqKnob (juce::AudioProcessorValueTreeState& apvtsRef,
                          const juce::String& titleText,
                          const juce::String& unitText,
                          const juce::String& gainParamId,
                          const juce::String& freqParamId,
                          const juce::StringArray& freqLabelsList);

    void setFreqLabels (const juce::StringArray& newLabels);
    void rebindParameters (juce::AudioProcessorValueTreeState& apvtsRef,
                           const juce::String& gainParamId,
                           const juce::String& freqParamId);
    std::function<void (float)> onUserGainChanged;
    std::function<void (int)>   onUserFreqChanged;

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    enum class DragTarget { None, InnerGain, OuterFreq };

    juce::Point<float> getDialCentre() const noexcept;
    float getOuterRadius() const noexcept;
    float getInnerRadius() const noexcept;
    float freqIndexToAngle (int idx) const noexcept;
    int findClickedFreqLabel (juce::Point<float> pt) const noexcept;

    juce::SharedResourcePointer<SharedStudioAssets> assets;
    juce::String title, unitLabel;
    juce::StringArray freqLabels;

    std::unique_ptr<juce::ParameterAttachment> gainAtt;
    std::unique_ptr<juce::ParameterAttachment> freqAtt;

    float gainDb = 0.0f;
    int freqIdx = 0;

    DragTarget dragTarget = DragTarget::None;
    DragTarget hoverTarget = DragTarget::None;
    float dragStartY = 0.0f;
    float dragStartX = 0.0f;
    float dragStartGain = 0.0f;
    int dragStartFreq = 0;
};

//==============================================================================
// MiniIconButton (Botones vectoriales nitidos para <, >, Undo y Redo en barra)
//==============================================================================
class MiniIconButton : public juce::Button
{
public:
    enum class IconType { Prev, Next, Undo, Redo };

    MiniIconButton (const juce::String& name, IconType type)
        : juce::Button (name), iconType (type)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paintButton (juce::Graphics& g, bool isOver, bool isDown) override;

private:
    IconType iconType;
};

//==============================================================================
// FanDirButton (Mini boton hardware de sentido de giro CW / CCW en flecha vector)
//==============================================================================
class FanDirButton : public juce::Button
{
public:
    FanDirButton() : juce::Button ("FanDir")
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void setFanState (bool rev, bool active)
    {
        if (reversed != rev || fanActive != active)
        {
            reversed  = rev;
            fanActive = active;
            repaint();
        }
    }

    void paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown) override;

private:
    bool reversed  = false;
    bool fanActive = false;
};

//==============================================================================
// FanControlPill (Un solo cuadro hardware: [• FAN: SLOW | 50%])
// - Izquierda: clic cicla OFF -> SLOW -> MED -> FAST -> DRIFT
// - Derecha (dentro del mismo marco): arrastre vertical/horizontal o rueda
//   ajusta FAN DEPTH (0..100%); doble clic vuelve a 50%
//==============================================================================
class FanControlPill : public juce::Component
{
public:
    explicit FanControlPill (juce::AudioProcessorValueTreeState& apvtsRef);

    void setSpeedIndex (int idx);
    int  getSpeedIndex() const noexcept { return speedIdx; }

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

private:
    float getSplitX() const noexcept { return static_cast<float> (getWidth()) - 40.0f; }

    juce::AudioProcessorValueTreeState& apvts;
    std::unique_ptr<juce::ParameterAttachment> depthAtt;

    int   speedIdx = 0;
    int   lastActiveSpeedIdx = 1;
    float fanDepth = 0.50f;
    float dragStartDepth = 0.50f;
    float dragStartX = 0.0f;
    float dragStartY = 0.0f;
    bool  isDraggingDepth = false;
    int   hoverZone = 0; // 0: none, 1: left speed toggle, 2: right depth slider
};

//==============================================================================
// CeilingFanOverlay (Ventilador de Techo en Proyeccion 3D Eliptica Real)
// - Sincronizado 1:1 con el motor DSP (frena, pausa e invierte en modo DRIFT!)
// - Clic izq: cicla OFF -> SLOW -> MED -> FAST -> DRIFT | Clic der: invierte giro
//==============================================================================
class CeilingFanOverlay : public juce::Component, private juce::Timer
{
public:
    explicit CeilingFanOverlay (BenBocazStudioProProcessor& proc);

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    void timerCallback() override;

    BenBocazStudioProProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;
    std::atomic<float>* pFanSpeed = nullptr;
    std::atomic<float>* pFanReverse = nullptr;
    std::atomic<float>* pRoomOn = nullptr;

    float bladeAngle = 0.45f;
    float visualHz = 0.0f;
    float idleDriftPhase = 0.0f;
    std::uint32_t lastHeartbeat = 0;
    int audioIdleTicks = 10;
    bool hovered = false;
};

//==============================================================================
// AnalogVuMeter (Caratula 2x pre-renderizada compartida + pausa si esta oculto)
// Solo dibuja la linea de la aguja en cada cuadro — minimo costo GPU
//==============================================================================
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
    juce::SharedResourcePointer<SharedStudioAssets> assets;
    float smoothedNeedle = 0.0f;
    float lastPaintedNeedle = -1.0f;
    bool showGR = false;
};

//==============================================================================
// Studio4MicStagePad (Opaco + Punteros cacheados + 15 Hz + pausa isShowing()
// + Fondos de sala 2x compartidos + Ventilador de techo 3D interactivo)
//==============================================================================
class Studio4MicStagePad : public juce::Component, private juce::Timer
{
public:
    explicit Studio4MicStagePad (BenBocazStudioProProcessor& proc);
    ~Studio4MicStagePad() override;

    void setSnapToCenter (bool snap) { snapToCenter = snap; }
    void setLinkAirDecca (bool link) { linkAirDecca = link; stageStaticDirty = true; repaint(); }
    bool isAirDeccaLinked() const { return linkAirDecca; }
    void setShowTipsOverlay (bool show) { showTipsOverlay = show; stageStaticDirty = true; repaint(); }
    void invalidateStage() { stageStaticDirty = true; repaint(); }
    void setSelectedStand (int idx);
    int getSelectedStand() const { return selectedStand; }
    void centerStand (int idx);

    std::function<void (int)> onSelectedStandChanged;

    void paint (juce::Graphics& g) override;
    void resized() override;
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
        int modeIdx = 1, roomIdx = 0, wallsLive = 1, sourceIdx = 0, monitorIdx = 0;
        std::uint8_t soloMask = 0;
        float pairSpread = 1.0f;
        std::array<float, 4> x {}, y {}, g {};

        bool differsFrom (const VisualSnapshot& o) const noexcept
        {
            if (roomOn != o.roomOn || phaseSafe != o.phaseSafe || mainStereo != o.mainStereo
                || modeIdx != o.modeIdx || roomIdx != o.roomIdx || wallsLive != o.wallsLive
                || sourceIdx != o.sourceIdx || monitorIdx != o.monitorIdx || soloMask != o.soloMask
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

    inline float loadP (const std::atomic<float>* ptr) const noexcept
    {
        return ptr != nullptr ? ptr->load (std::memory_order_relaxed) : 0.0f;
    }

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
    void drawAmpFallback (juce::Graphics& g, float cx, float floorY, int sourceIdx, int monitorIdx, bool mainStereo, float scale, float alpha) const;
    void drawTipsOverlay (juce::Graphics& g, juce::Rectangle<float> area, int sourceIdx) const;
    void renderStageScene (juce::Graphics& g, int cw, int ch);
    void rebuildStageStaticCache (int w, int h);

    BenBocazStudioProProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;
    juce::SharedResourcePointer<SharedStudioAssets> assets;
    CeilingFanOverlay fanOverlay;

    // Punteros cacheados (cero busquedas de strings en timerCallback/paint)
    std::atomic<float>* pRoomOn = nullptr;
    std::atomic<float>* pPhaseAlign = nullptr;
    std::atomic<float>* pMainStereo = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pRoom = nullptr;
    std::atomic<float>* pWalls = nullptr;
    std::atomic<float>* pSource = nullptr;
    std::atomic<float>* pMonitorType = nullptr;
    std::atomic<float>* pPairSpread = nullptr;
    std::array<std::atomic<float>*, 4> pMicX {}, pMicY {}, pMicGain {};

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
    juce::Point<float> dragStartBase { 0.0f, 0.0f };
    int dragAxisLock = 0; // 0: libre, 1: eje X, 2: eje Y (Shift + arrastre)

    // Capa estatica pre-horneada 2x: cuando el ventilador gira a 20 Hz, solo hace 1 blit recortado (~90% menos GPU!)
    juce::Image stageStaticCache;
    int stageStaticW = 0, stageStaticH = 0;
    bool stageStaticDirty = true;
};

//==============================================================================
// ScaledCanvasRoot (Contenedor logico 1260x790 escalable suavemente tipo Safari)
//==============================================================================
class ScaledCanvasRoot : public juce::Component
{
public:
    ScaledCanvasRoot() { setOpaque (true); }
    std::function<void (juce::Graphics&)> onPaint;
    void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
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
    void layoutControls();
    void openIRFileChooser();
    void applyFactoryPreset (int idx);
    void rebuildPresetMenu (const juce::String& selectPathOrEmpty = {}, int selectFactoryIdx = -1);
    void syncPresetBoxSelectionOnly (const juce::String& selectPathOrEmpty, int selectFactoryIdx);
    void selectPresetByMenuId (int menuId);
    void stepPreset (int delta);
    void showPresetPackMenu();
    void openSavePresetDialog();
    void openImportPackDialog();
    void updateAbButtonsUI();
    void updateUndoRedoButtonsUI();
    void updateChamberDecayFormatting (int chamberIdx);
    void updateSoloButtonsUI();
    void syncUiPrefsFromState();
    void updateSelectedStandButtonsUI (int selIdx);
    void updateHqModeButtonText();
    void updateFanButtonUI (int fanSpeedIdx);
    void updateFanTargetUI (int fanTargetIdx, int fanSpeedIdx);
    void updateFanReverseUI (bool reversed, int fanSpeedIdx);
    void updateEqFreqLabelsForModel (int eqModelIdx);
    void setActiveEqSlot (int slotIdx);
    void updateEqSlotHeaderUI();
    void mirrorEqParamIfLinked (const juce::String& paramSuffix, float plainVal);
    void updateMonitorBoxForSource (int sourceIdx);
    void updateModeVisuals (int modeIdx);
    void setViewMode (EditorViewMode nextMode);
    void updateViewModeButtonsUI();
    void updateRackRoomStatusUI();
    void endLinkedFarGesture();
    void setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text,
                    StudioKnobStyle style = StudioKnobStyle::VintageBrass, int dragSensitivityPx = 260);
    void setupStandKnob (juce::Slider& slider, juce::TextButton& selectBtn, const juce::String& text, int standIdx);
    void setupCombo (juce::ComboBox& box, const juce::StringArray& items, juce::Label& label, const juce::String& text);

    BenBocazStudioProProcessor& audioProcessor;
    juce::SharedResourcePointer<SharedStudioAssets> assets;
    RusticStudioLookAndFeel rusticLAF;
    ScaledCanvasRoot canvasRoot;
    AnalogVuMeter vuMeter;
    Studio4MicStagePad roomPad;

    // Punteros cacheados en editor (cero busquedas de strings en timerCallback)
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pSource = nullptr;
    std::atomic<float>* pRoom = nullptr;
    std::atomic<float>* pRoomOn = nullptr;
    std::atomic<float>* pVocalModOn = nullptr;
    std::atomic<float>* pFanSpeed = nullptr;
    std::atomic<float>* pFanTarget = nullptr;
    std::atomic<float>* pFanReverse = nullptr;
    std::atomic<float>* pChamberType = nullptr;
    std::array<std::atomic<float>*, 4> pEqSlotOn {};
    std::array<std::atomic<float>*, 4> pEqSlotType {};

    std::unique_ptr<juce::FileChooser> fileChooser;
    EditorViewMode viewMode = EditorViewMode::Studio;
    float lastSavedUiScale = 1.0f;
    float pendingUiScale = 1.0f;
    bool  uiScaleDirty = false;
    bool  isSwitchingViewMode = false;
    bool lastRoomOnUi = true;
    int lastRoomIdxUi = -1;
    bool lastVocalModOnUi = false;
    int activeEqSlot = 0;  // 0: MAIN, 1: MIC 2 (PAIR), 2: MIC 3 (FAR L), 3: MIC 4 (FAR R)
    bool isSwitchingEqSlot = false;
    bool syncingFarGains = false;
    bool isApplyingPreset = false;
    bool sourcePopupWasActive = false;
    int sourceGraceTicks = 0;
    int linkedFarPartnerIdx = -1;
    int lastModeIdx = -1;
    int lastFanSpeedIdx = -1;
    int lastFanTargetIdx = -1;
    int lastFanRevState = -1;
    int lastEqModelIdx = -1;
    int lastSourceForMonIdx = -1;
    int lastChamberTypeIdx = -1;
    bool lastCanUndo = false;
    bool lastCanRedo = false;
    int lastAbSlotUi = -1;

    struct PresetEntry
    {
        int menuId = 1;
        bool isFactory = true;
        int factoryIdx = 0;
        juce::String bankName;
        juce::String displayName;
        juce::File file;
    };
    std::vector<PresetEntry> presetEntries;
    int activePresetMenuId = 1;
    bool lastHqBtnState = true;
    std::uint32_t lastStateRevision = 0;
    juce::String lastIrName;

    juce::Label presetLbl;
    MiniIconButton prevPresetBtn { "PrevPreset", MiniIconButton::IconType::Prev };
    juce::ComboBox presetBox;
    MiniIconButton nextPresetBtn { "NextPreset", MiniIconButton::IconType::Next };
    juce::TextButton presetMenuBtn { "PACK" };
    juce::TextButton abABtn    { "A" };
    juce::TextButton abBBtn    { "B" };
    juce::TextButton abCopyBtn { "A>B" };
    MiniIconButton undoBtn { "Undo", MiniIconButton::IconType::Undo };
    MiniIconButton redoBtn { "Redo", MiniIconButton::IconType::Redo };
    juce::ToggleButton monoCheckBtn { "MONO" };
    juce::ToggleButton ioLockBtn    { "IN/OUT LOCK" };
    juce::ToggleButton snapCenterBtn { "SNAP CENTER" };
    juce::ToggleButton link34Btn     { "LINK 3+4" };
    juce::TextButton centerSelBtn    { "CENTER MIC" };
    juce::ToggleButton hqModeBtn     { "MIXING 2x HQ" };
    juce::TextButton tipsBtn         { "i TIPS" };
    juce::TextButton viewRackBtn     { "RACK" };
    juce::TextButton viewStudioBtn   { "STUDIO" };
    juce::TextButton viewStageBtn    { "STAGE" };
    juce::ToggleButton rackRoomBtn   { "ROOM: STUDIO A" };

    juce::TextButton solo1Btn { "S" }, solo2Btn { "S" }, solo3Btn { "S" }, solo4Btn { "S" };
    juce::TextButton mic1SelBtn, mic2SelBtn, mic3SelBtn, mic4SelBtn;

    juce::ToggleButton phaseAlignBtn { "PHASE SAFE" };
    juce::ToggleButton phaseInvBtn   { "POLARITY INV" };
    juce::ToggleButton vocalModBtn   { "VOCAL MIC MOD" };
    FanDirButton       fanRevBtn;
    juce::TextButton   fanTargetBtn  { "ROOM" };
    FanControlPill     fanControlPill;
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
    juce::ComboBox eqTypeBox, compBox, parRouteBox;
    juce::Label modeLbl, chainLbl, vocalSrcLbl, vocalTgtLbl, sourceLbl, monitorLbl, roomLbl, wallsLbl, eqTubeLbl, chamberLbl;
    juce::Label eqTypeLbl, compLbl, parRouteLbl;

    // Selector de canal EQ por microfono (MAIN | 2:PAIR | 3:FAR L | 4:FAR R) con micro-LED independiente
    StudioEqSlotButton eqSlotMainBtn { "MAIN",    juce::Colour (0xffe5a94c) };
    StudioEqSlotButton eqSlotMic2Btn { "2:PAIR",  juce::Colour (0xffd9a04a) };
    StudioEqSlotButton eqSlotMic3Btn { "3:FAR L", juce::Colour (0xff8ce08e) };
    StudioEqSlotButton eqSlotMic4Btn { "4:FAR R", juce::Colour (0xfff2e4c8) };
    juce::Label        eqSlotInfoLbl;

    // Hardware Analog EQ Controls (HPF + 3 Perillas Concentricas Dobles Neve 1073 — 0 Menus!)
    AnalogHpfKnob eqHpfKnob;
    DualConcentricEqKnob eqLowDualKnob;
    DualConcentricEqKnob eqMidDualKnob;
    DualConcentricEqKnob eqHighDualKnob;

    juce::Slider vocalInSlider, vocalOutSlider, inGainSlider, driveSlider;
    juce::Slider mic1GainSlider, mic2GainSlider, mic3GainSlider, mic4GainSlider;
    juce::Slider pairWidthSlider, roomAttackSlider, deccaWidthSlider;
    juce::Slider chMixSlider, chDecaySlider, chPreSlider, chWidthSlider;
    juce::Slider compThreshSlider, compMixSlider, parAmtSlider, outGainSlider;

    juce::Label vocalInLbl, vocalOutLbl, inGainLbl, driveLbl;
    juce::Label pairWidthLbl, roomAttackLbl, deccaWidthLbl;
    juce::Label chMixLbl, chDecayLbl, chPreLbl, chWidthLbl;
    juce::Label compThreshLbl, compMixLbl, parAmtLbl, outGainLbl;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> phaseAlignAtt, phaseInvAtt, hqModeAtt, vocalModAtt, roomDeMudAtt, mainStereoAtt, roomOnAtt, chamberOnAtt;
    std::unique_ptr<ButtonAtt> eqOnAtt, compOnAtt, compScLinkAtt, compScFiltAtt, parCompOnAtt;
    std::unique_ptr<ComboAtt>  modeAtt, chainAtt, vocalSrcAtt, vocalTgtAtt, sourceAtt, monitorAtt, roomAtt, wallsAtt, eqTubeAtt, chamberAtt;
    std::unique_ptr<ComboAtt>  eqTypeAtt, compAtt, parRouteAtt;
    std::unique_ptr<SliderAtt> vocalInAtt, vocalOutAtt, inGainAtt, driveAtt;
    std::unique_ptr<SliderAtt> mic1GainAtt, mic2GainAtt, mic3GainAtt, mic4GainAtt;
    std::unique_ptr<SliderAtt> pairWidthAtt, roomAttackAtt, deccaWidthAtt;
    std::unique_ptr<SliderAtt> chMixAtt, chDecayAtt, chPreAtt, chWidthAtt;
    std::unique_ptr<SliderAtt> compThreshAtt, compMixAtt, parAmtAtt, outGainAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BenBocazStudioProEditor)
};
