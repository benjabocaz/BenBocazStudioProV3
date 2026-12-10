#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/AnalogModules.h"
#include "DSP/VocalMicModeler.h"
#include "DSP/AcousticEngine.h"
#include <array>
#include <cstdint>

class BenBocazStudioProProcessor : public juce::AudioProcessor
{
public:
    BenBocazStudioProProcessor();
    ~BenBocazStudioProProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    void loadCustomIR (const juce::File& file);
    juce::String getLoadedIRName() const { return acousticEngine.getLoadedIRName(); }

    float getOutputVuDb() const { return outputVuDb.load (std::memory_order_relaxed); }
    float getCompGrDb() const { return consoleChain.getMainCompGrDb(); }

    // Telemetria lock-free del ventilador de techo (velocidad real con signo e inercia DRIFT)
    float getFanVisualHz() const noexcept           { return acousticEngine.getFanVisualHz(); }
    std::uint32_t getFanHeartbeat() const noexcept  { return acousticEngine.getFanHeartbeat(); }
    bool isHostPlaying() const noexcept             { return hostPlayingAtomic.load (std::memory_order_relaxed); }
    std::uint32_t getStateRevision() const noexcept { return stateRevision.load (std::memory_order_relaxed); }

    // Mascara de 4 bits para Solo Multiple (bit 0 = mic 1 .. bit 3 = mic 4; 0 = sin solo)
    void setSoloMask (std::uint8_t mask) { soloMask.store (mask & 0x0Fu, std::memory_order_relaxed); }
    std::uint8_t getSoloMask() const { return soloMask.load (std::memory_order_relaxed); }

    // Monitoreo MONO rapido en Master + bloqueo opcional de IN/OUT al cambiar presets
    void setMonoCheck (bool mono) noexcept { monoCheckAtomic.store (mono, std::memory_order_relaxed); }
    bool isMonoCheck() const noexcept      { return monoCheckAtomic.load (std::memory_order_relaxed); }

    // Undo / Redo interno
    bool canUndo() const noexcept { return undoManager.canUndo(); }
    bool canRedo() const noexcept { return undoManager.canRedo(); }
    void performUndo();
    void performRedo();
    void beginUndoTransaction (const juce::String& name = {}) { undoManager.beginNewTransaction (name); }

    // Comparador A / B en memoria (0% CPU, sobrevive al cerrar/reabrir ventana)
    int  getActiveAbSlot() const noexcept { return activeAbSlot; }
    void selectAbSlot (int slotIdx);
    void copyActiveAbToOther();

    // Gestor de Presets y Packs (.shpreset en ~/Library/Audio/Presets/Ben Bocaz Audio/Shangrila Studios)
    static juce::File getPresetsRootFolder();
    bool savePresetToFile (const juce::File& file);
    bool loadPresetFromFile (const juce::File& file, bool keepIoGains);

    // undoManager DEBE declararse antes que apvts para orden de construccion/destruccion seguro
    juce::UndoManager undoManager;
    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    inline float loadParam (const std::atomic<float>* ptr) const noexcept
    {
        return ptr != nullptr ? ptr->load (std::memory_order_relaxed) : 0.0f;
    }

    void updateFiltersAndChain (bool force = false);
    void processSourceVoicingStage (juce::AudioBuffer<float>& buffer, bool roomOn);
    void processRoomStage (juce::AudioBuffer<float>& buffer, int modeIdx, bool roomOn, juce::AudioBuffer<float>* mainTapOut = nullptr);
    void processConsoleStage (juce::AudioBuffer<float>& buffer, bool hqMode);
    void processChamberStage (const juce::AudioBuffer<float>& feedBuffer,
                              juce::AudioBuffer<float>& outputBuffer,
                              float extraPreDelayMs);

    double currentSampleRate = 44100.0;

    MonitorVoicingStage monitorVoicing;
    CabinetVoicingStage cabVoicing;

    VocalMicModeler vocalMicModeler;
    OversampledConsoleChain consoleChain;
    AcousticEngine acousticEngine;

    juce::AudioBuffer<float> chamberScratch;
    juce::AudioBuffer<float> dryTapBuffer;
    juce::SmoothedValue<float> smoothedOutGain { 1.0f };
    juce::SmoothedValue<float> smoothedInGain  { 1.0f };

    std::atomic<float> outputVuDb { -60.0f };
    std::atomic<std::uint8_t> soloMask { 0 };
    std::atomic<bool> hostPlayingAtomic { false };
    std::atomic<bool> monoCheckAtomic { false };
    std::atomic<std::uint32_t> stateRevision { 0 };
    std::atomic<bool> needsFilterRefresh { false };

    std::array<juce::ValueTree, 2> abSlots;
    int  activeAbSlot = 0;
    bool abInitialized = false;

    // Punteros cacheados de APVTS (cero busquedas de strings en el hilo de audio)
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pChainOrder = nullptr;
    std::atomic<float>* pPhaseAlign = nullptr;
    std::atomic<float>* pPhaseInvert = nullptr;
    std::atomic<float>* pHqMode = nullptr;

    std::atomic<float>* pVocalModOn = nullptr;
    std::atomic<float>* pVocalSrcMic = nullptr;
    std::atomic<float>* pVocalTgtMic = nullptr;
    std::atomic<float>* pVocalInGain = nullptr;
    std::atomic<float>* pVocalOutGain = nullptr;

    std::atomic<float>* pRoomOn = nullptr;
    std::atomic<float>* pRoomDeMud = nullptr;
    std::atomic<float>* pMainStereo = nullptr;
    std::atomic<float>* pPairSpread = nullptr;
    std::atomic<float>* pRoomAttack = nullptr;
    std::atomic<float>* pRoomAirTail = nullptr;
    std::atomic<float>* pFanSpeed = nullptr;
    std::atomic<float>* pFanTarget = nullptr;
    std::atomic<float>* pFanReverse = nullptr;
    std::atomic<float>* pFanDepth = nullptr;

    std::atomic<float>* pSource = nullptr;
    std::atomic<float>* pMonitorType = nullptr;
    std::atomic<float>* pRoom = nullptr;
    std::atomic<float>* pWalls = nullptr;
    std::atomic<float>* pEqTubeModel = nullptr;
    std::atomic<float>* pConsoleDrive = nullptr;

    std::array<std::atomic<float>*, 4> pMicX {};
    std::array<std::atomic<float>*, 4> pMicY {};
    std::array<std::atomic<float>*, 4> pMicGain {};

    std::atomic<float>* pChamberOn = nullptr;
    std::atomic<float>* pChamberType = nullptr;
    std::atomic<float>* pChamberMix = nullptr;
    std::atomic<float>* pChamberDecay = nullptr;
    std::atomic<float>* pChamberPreDelay = nullptr;
    std::atomic<float>* pChamberWidth = nullptr;

    std::atomic<float>* pEqOn = nullptr;
    std::atomic<float>* pEqType = nullptr;
    std::atomic<float>* pEqHpf = nullptr;
    std::atomic<float>* pEqLowFreq = nullptr;
    std::atomic<float>* pEqLow = nullptr;
    std::atomic<float>* pEqMidFreq = nullptr;
    std::atomic<float>* pEqMid = nullptr;
    std::atomic<float>* pEqHighFreq = nullptr;
    std::atomic<float>* pEqHigh = nullptr;

    // EQ independiente por microfono ambiental (indices 0..2 = Mic 2:Room Pair, Mic 3:Far L, Mic 4:Far R)
    std::array<std::atomic<float>*, 3> pMicEqOn {}, pMicEqType {}, pMicEqHpf {};
    std::array<std::atomic<float>*, 3> pMicEqLowFreq {}, pMicEqLow {}, pMicEqMidFreq {}, pMicEqMid {}, pMicEqHighFreq {}, pMicEqHigh {};

    std::atomic<float>* pCompOn = nullptr;
    std::atomic<float>* pCompType = nullptr;
    std::atomic<float>* pCompThresh = nullptr;
    std::atomic<float>* pCompMix = nullptr;
    std::atomic<float>* pCompScLink = nullptr;
    std::atomic<float>* pCompScFilter = nullptr;

    std::atomic<float>* pParCompOn = nullptr;
    std::atomic<float>* pParCompAmt = nullptr;
    std::atomic<float>* pParCompRoute = nullptr;

    std::atomic<float>* pOutputGain = nullptr;
    std::atomic<float>* pInputGain = nullptr;

    // Cache para evitar recalcular coeficientes cuando no se mueven perillas
    int lastVSrc = -1, lastVTgt = -1;
    int lastSrcIdx = -1, lastMonIdx = -1;
    float lastDrvAmt = -1.0f;
    float lastOffAxis = -1.0f;
    bool lastMainStereo = false;
    int lastEqType = -1, lastLowF = -1, lastMidF = -1, lastHighF = -1;
    float lastHpf = -1.0f, lastLow = -99.0f, lastMid = -99.0f, lastHigh = -99.0f;
    struct MicEqCache
    {
        bool on = false;
        int type = -1, lowF = -1, midF = -1, highF = -1;
        float hpf = -1.0f, low = -99.0f, mid = -99.0f, high = -99.0f;
    };
    std::array<MicEqCache, 3> lastMicEq {};
    int lastCompType = -1;
    float lastThresh = -99.0f;
    bool lastScLink = false, lastScFilter = false;
    bool lastHqMode = true;

    // Smart Auto-Sleep en silencios (0.0% CPU en pistas en reposo; jamas corta colas de reverb!)
    int  silentSamplesCount = 0;
    bool isSleeping = false;
    bool wasHostTransportRunning = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BenBocazStudioProProcessor)
};
