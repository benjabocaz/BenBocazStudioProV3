#include "PluginProcessor.h"
#include "PluginEditor.h"

BenBocazStudioProProcessor::BenBocazStudioProProcessor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undoManager, "Parameters", createParameterLayout())
{
    pMode            = apvts.getRawParameterValue ("mode");
    pChainOrder      = apvts.getRawParameterValue ("chainOrder");
    pPhaseAlign      = apvts.getRawParameterValue ("phaseAlign");
    pPhaseInvert     = apvts.getRawParameterValue ("phaseInvert");
    pHqMode          = apvts.getRawParameterValue ("hqMode");

    pVocalModOn      = apvts.getRawParameterValue ("vocalModOn");
    pVocalSrcMic     = apvts.getRawParameterValue ("vocalSrcMic");
    pVocalTgtMic     = apvts.getRawParameterValue ("vocalTgtMic");
    pVocalInGain     = apvts.getRawParameterValue ("vocalInGain");
    pVocalOutGain    = apvts.getRawParameterValue ("vocalOutGain");

    pRoomOn          = apvts.getRawParameterValue ("roomOn");
    pRoomDeMud       = apvts.getRawParameterValue ("roomDeMud");
    pMainStereo      = apvts.getRawParameterValue ("mainStereo");
    pPairSpread      = apvts.getRawParameterValue ("pairSpread");
    pRoomAttack      = apvts.getRawParameterValue ("roomAttack");
    pRoomAirTail     = apvts.getRawParameterValue ("roomAirTail");
    pFanSpeed        = apvts.getRawParameterValue ("fanSpeed");
    pFanTarget       = apvts.getRawParameterValue ("fanTarget");
    pFanReverse      = apvts.getRawParameterValue ("fanReverse");
    pFanDepth        = apvts.getRawParameterValue ("fanDepth");

    pSource          = apvts.getRawParameterValue ("source");
    pMonitorType     = apvts.getRawParameterValue ("monitorType");
    pRoom            = apvts.getRawParameterValue ("room");
    pWalls           = apvts.getRawParameterValue ("walls");
    pEqTubeModel     = apvts.getRawParameterValue ("eqTubeModel");
    pConsoleDrive    = apvts.getRawParameterValue ("consoleDrive");

    for (size_t i = 0; i < 4; ++i)
    {
        const juce::String pfx = "mic" + juce::String (static_cast<int> (i) + 1);
        pMicX[i]    = apvts.getRawParameterValue (pfx + "X");
        pMicY[i]    = apvts.getRawParameterValue (pfx + "Y");
        pMicGain[i] = apvts.getRawParameterValue (pfx + "Gain");
    }

    pChamberOn       = apvts.getRawParameterValue ("chamberOn");
    pChamberType     = apvts.getRawParameterValue ("chamberType");
    pChamberMix      = apvts.getRawParameterValue ("chamberMix");
    pChamberDecay    = apvts.getRawParameterValue ("chamberDecay");
    pChamberPreDelay = apvts.getRawParameterValue ("chamberPreDelay");
    pChamberWidth    = apvts.getRawParameterValue ("chamberWidth");

    pEqOn            = apvts.getRawParameterValue ("eqOn");
    pEqType          = apvts.getRawParameterValue ("eqType");
    pEqHpf           = apvts.getRawParameterValue ("eqHpf");
    pEqLowFreq       = apvts.getRawParameterValue ("eqLowFreq");
    pEqLow           = apvts.getRawParameterValue ("eqLow");
    pEqMidFreq       = apvts.getRawParameterValue ("eqMidFreq");
    pEqMid           = apvts.getRawParameterValue ("eqMid");
    pEqHighFreq      = apvts.getRawParameterValue ("eqHighFreq");
    pEqHigh          = apvts.getRawParameterValue ("eqHigh");

    for (size_t m = 0; m < 3; ++m)
    {
        const juce::String pfx = "eqMic" + juce::String (static_cast<int> (m) + 2);
        pMicEqOn[m]       = apvts.getRawParameterValue (pfx + "On");
        pMicEqType[m]     = apvts.getRawParameterValue (pfx + "Type");
        pMicEqHpf[m]      = apvts.getRawParameterValue (pfx + "Hpf");
        pMicEqLowFreq[m]  = apvts.getRawParameterValue (pfx + "LowFreq");
        pMicEqLow[m]      = apvts.getRawParameterValue (pfx + "Low");
        pMicEqMidFreq[m]  = apvts.getRawParameterValue (pfx + "MidFreq");
        pMicEqMid[m]      = apvts.getRawParameterValue (pfx + "Mid");
        pMicEqHighFreq[m] = apvts.getRawParameterValue (pfx + "HighFreq");
        pMicEqHigh[m]     = apvts.getRawParameterValue (pfx + "High");
    }

    pCompOn          = apvts.getRawParameterValue ("compOn");
    pCompType        = apvts.getRawParameterValue ("compType");
    pCompThresh      = apvts.getRawParameterValue ("compThresh");
    pCompMix         = apvts.getRawParameterValue ("compMix");
    pCompScLink      = apvts.getRawParameterValue ("compScLink");
    pCompScFilter    = apvts.getRawParameterValue ("compScFilter");

    pParCompOn       = apvts.getRawParameterValue ("parCompOn");
    pParCompAmt      = apvts.getRawParameterValue ("parCompAmt");
    pParCompRoute    = apvts.getRawParameterValue ("parCompRoute");

    pOutputGain      = apvts.getRawParameterValue ("outputGain");
    pInputGain       = apvts.getRawParameterValue ("inputGain");
}

juce::AudioProcessorValueTreeState::ParameterLayout BenBocazStudioProProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "mode", "Mode", juce::StringArray { "Reverb", "Re-Mic" }, 1));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "chainOrder", "Routing", juce::StringArray {
            "EQ-Comp -> Room/Ch",
            "Comp-EQ -> Room/Ch",
            "Room -> EQ-Comp-Ch",
            "Room -> Comp-EQ-Ch",
            "Room/Ch -> Comp-EQ"
        }, 0));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("phaseAlign", "Phase Safe Auto-Align", true));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("phaseInvert", "Polarity Invert", false));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("hqMode", "Mixing 2x HQ (OFF = Tracking 0ms)", true));

    // Emulador de Microfonos Vocales con Input y Output independientes
    p.push_back (std::make_unique<juce::AudioParameterBool> ("vocalModOn", "Vocal Mic Mod ON", false));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "vocalSrcMic", "Input Mic", juce::StringArray { "Shure SM27", "Shure SM57", "Shure SM7B", "Generic LDC" }, 2));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "vocalTgtMic", "Target Mic", juce::StringArray { "Sony C-800G", "Neumann TLM 103", "Aston Origin" }, 0));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("vocalInGain",  "Mic Mod Input (dB)",  -18.0f, 18.0f, 0.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("vocalOutGain", "Mic Mod Output (dB)", -18.0f, 18.0f, 0.0f));

    // Sala Rustica independiente, 9 Fuentes, Estereo, DE-MUD (solo Sala), AIR / TAIL y Ventilador de Techo
    p.push_back (std::make_unique<juce::AudioParameterBool> ("roomOn", "Room Stage Power", true));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("roomDeMud", "Room De-Mud", false));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("mainStereo", "Main Mic Stereo", false));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("pairSpread", "Room Pair Width", 0.0f, 1.5f, 1.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("roomAttack", "Room Attack (Mics 2-4)", 0.0f, 1.0f, 0.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("roomAirTail", "Room Air / Tail", 0.0f, 1.0f, 0.35f));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "fanSpeed", "Ceiling Fan", juce::StringArray { "OFF", "SLOW", "MED", "FAST", "DRIFT" }, 0));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "fanTarget", "Ceiling Fan Target", juce::StringArray { "ROOM", "MAIN", "ALL" }, 0));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("fanReverse", "Ceiling Fan Reverse", false));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("fanDepth", "Ceiling Fan Depth", 0.0f, 1.0f, 0.50f));

    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "source", "Source", juce::StringArray {
            "Vocals", "Drums", "Ensemble", "Monitors (Swedien)",
            "Guitar Cab (Mono)", "Guitar Cab (Stereo)", "Bass Amp (Low End)",
            "Line / Direct", "FRFR Cab"
        }, 0));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "monitorType", "Monitor", juce::StringArray { "Altec Main", "NS-10 Nearfield", "JBL PA Wedge" }, 0));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "room", "Studio Room", juce::StringArray { "Studio A (Shangri-La)", "Studio B (Canyon)", "Volcano" }, 0));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "walls", "Room Walls", juce::StringArray { "Tight / Damped", "Live / Cedar Wood" }, 1));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "eqTubeModel", "Tube Circuit", juce::StringArray {
            "El British 73 (Class-A)", "El Gringo NY (Tube)", "El Gringo 55 (Punch)", "El Pulcro (Clean)"
        }, 0));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("consoleDrive", "Tube / Tape Drive", 0.0f, 1.0f, 0.00f));

    // 4 Atriles: Default Blank Canvas (1:MAIN activo + 3:FAR L / 4:FAR R sutiles para aire natural)
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic1X", "Main Stand X", -1.0f, 1.0f,  0.00f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic1Y", "Main Stand Y",  0.0f, 1.0f,  0.16f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic1Gain", "Main Level", 0.0f, 1.5f,  1.00f));

    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic2X", "Room Pair X",  -1.0f, 1.0f, -0.32f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic2Y", "Room Pair Y",   0.0f, 1.0f,  0.54f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic2Gain", "Room Pair Level", 0.0f, 1.5f, 0.00f));

    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic3X", "Far L Stand X", -1.0f, 1.0f, -0.58f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic3Y", "Far L Stand Y",  0.0f, 1.0f,  0.76f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic3Gain", "Far L Level", 0.0f, 1.5f,  0.18f));

    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic4X", "Far R Stand X", -1.0f, 1.0f,  0.58f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic4Y", "Far R Stand Y",  0.0f, 1.0f,  0.76f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("mic4Gain", "Far R Level", 0.0f, 1.5f,  0.18f));

    // Camaras Subterraneas con ON/OFF (sin DE-MUD)
    p.push_back (std::make_unique<juce::AudioParameterBool> ("chamberOn", "Chamber Power", false));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "chamberType", "Chamber", juce::StringArray {
            "Chamber 1 (Bright)", "Chamber 3 (Classic)", "Chamber 5 (Deep)", "Chamber 8 (Dense)", "Custom WAV IR"
        }, 1));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("chamberMix", "Chamber Send", 0.0f, 1.0f, 0.20f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("chamberDecay", "Chamber Decay", 0.15f, 1.0f, 0.72f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("chamberPreDelay", "Pre-Delay (ms)", 0.0f, 150.0f, 22.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("chamberWidth", "Chamber Width", 0.0f, 1.5f, 1.0f));

    // Ecualizador de Consola con Frecuencias Reales
    p.push_back (std::make_unique<juce::AudioParameterBool> ("eqOn", "EQ Power", true));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "eqType", "EQ Model", juce::StringArray {
            "El British 73 (Warm)", "El Gringo NY (Tube)", "El Gringo 55 (Punch)", "El Pulcro (Clean)"
        }, 0));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("eqHpf", "HPF (Hz)", 20.0f, 300.0f, 20.0f));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "eqLowFreq", "Low Freq", juce::StringArray { "Pos 1 (Sub)", "Pos 2 (Low)", "Pos 3 (Warm)", "Pos 4 (Upper)", "Pos 5 (Body)" }, 2));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("eqLow", "Low (dB)", -12.0f, 12.0f, 0.0f));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "eqMidFreq", "Mid Freq", juce::StringArray { "Pos 1 (Low-Mid)", "Pos 2 (Warm-Mid)", "Pos 3 (Core)", "Pos 4 (Presence)", "Pos 5 (Bite)" }, 2));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("eqMid", "Mid (dB)", -12.0f, 12.0f, 0.0f));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "eqHighFreq", "High Freq", juce::StringArray { "Pos 1 (Presence)", "Pos 2 (Sheen)", "Pos 3 (Classic)", "Pos 4 (Air)", "Pos 5 (Ultra)" }, 2));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("eqHigh", "High (dB)", -12.0f, 12.0f, 0.0f));

    // EQ independiente por microfono ambiental (Mic 2: Room Pair, Mic 3: Far L, Mic 4: Far R — OFF = 0.0% CPU!)
    for (int m = 2; m <= 4; ++m)
    {
        const juce::String pfx = "eqMic" + juce::String (m);
        const juce::String lbl = "Mic " + juce::String (m) + " EQ ";
        p.push_back (std::make_unique<juce::AudioParameterBool> (pfx + "On", lbl + "Power", false));
        p.push_back (std::make_unique<juce::AudioParameterChoice> (
            pfx + "Type", lbl + "Model", juce::StringArray {
                "El British 73 (Warm)", "El Gringo NY (Tube)", "El Gringo 55 (Punch)", "El Pulcro (Clean)"
            }, 0));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (pfx + "Hpf", lbl + "HPF (Hz)", 20.0f, 300.0f, 20.0f));
        p.push_back (std::make_unique<juce::AudioParameterChoice> (
            pfx + "LowFreq", lbl + "Low Freq", juce::StringArray { "Pos 1 (Sub)", "Pos 2 (Low)", "Pos 3 (Warm)", "Pos 4 (Upper)", "Pos 5 (Body)" }, 2));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (pfx + "Low", lbl + "Low (dB)", -12.0f, 12.0f, 0.0f));
        p.push_back (std::make_unique<juce::AudioParameterChoice> (
            pfx + "MidFreq", lbl + "Mid Freq", juce::StringArray { "Pos 1 (Low-Mid)", "Pos 2 (Warm-Mid)", "Pos 3 (Core)", "Pos 4 (Presence)", "Pos 5 (Bite)" }, 2));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (pfx + "Mid", lbl + "Mid (dB)", -12.0f, 12.0f, 0.0f));
        p.push_back (std::make_unique<juce::AudioParameterChoice> (
            pfx + "HighFreq", lbl + "High Freq", juce::StringArray { "Pos 1 (Presence)", "Pos 2 (Sheen)", "Pos 3 (Classic)", "Pos 4 (Air)", "Pos 5 (Ultra)" }, 2));
        p.push_back (std::make_unique<juce::AudioParameterFloat> (pfx + "High", lbl + "High (dB)", -12.0f, 12.0f, 0.0f));
    }

    // Compresor Principal + Compresor Paralelo Dedicado
    p.push_back (std::make_unique<juce::AudioParameterBool> ("compOn", "Compressor Power", true));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "compType", "Comp Model", juce::StringArray {
            "El Rayo 76 (FET)", "Pasadena 2A (Opto)", "Mastering Tube"
        }, 0));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("compThresh", "Threshold (dB)", -40.0f, 0.0f, 0.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("compMix", "Comp Mix", 0.0f, 1.0f, 1.0f));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("compScLink", "SC Stereo Link", true));
    p.push_back (std::make_unique<juce::AudioParameterBool> ("compScFilter", "SC HPF Filter", false));

    p.push_back (std::make_unique<juce::AudioParameterBool> ("parCompOn", "Parallel Comp ON", false));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("parCompAmt", "Parallel Blend", 0.0f, 1.0f, 0.35f));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (
        "parCompRoute", "Parallel Target", juce::StringArray { "All Bus", "Room Mics", "Chamber", "Main Mic" }, 1));

    // Master Output & Input
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("outputGain", "Output (dB)", -18.0f, 12.0f, 0.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> ("inputGain",  "Input (dB)",  -18.0f, 18.0f, 0.0f));

    return { p.begin(), p.end() };
}

void BenBocazStudioProProcessor::loadCustomIR (const juce::File& file)
{
    if (! file.existsAsFile()) return;
    acousticEngine.loadCustomImpulseResponse (file);
    apvts.state.setProperty ("customIRPath", file.getFullPathName(), nullptr);
}

void BenBocazStudioProProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    monitorVoicing.prepare (sampleRate);
    cabVoicing.prepare (sampleRate);

    vocalMicModeler.prepare (sampleRate);
    consoleChain.prepare (sampleRate, samplesPerBlock);
    acousticEngine.prepare (sampleRate, samplesPerBlock);

    // Pre-asignacion holgada para evitar realocaciones en el hilo de audio ante bloques variables de Logic
    const int safeScratchSamples = std::max (4096, samplesPerBlock * 2);
    chamberScratch.setSize (2, safeScratchSamples, false, false, true);
    dryTapBuffer.setSize   (2, safeScratchSamples, false, false, true);

    smoothedInGain.reset (sampleRate, 0.020);
    smoothedInGain.setCurrentAndTargetValue (AnalogDspFast::fastDbToGain (loadParam (pInputGain)));
    smoothedOutGain.reset (sampleRate, 0.020);
    smoothedOutGain.setCurrentAndTargetValue (AnalogDspFast::fastDbToGain (loadParam (pOutputGain)));

    const bool hqMode = loadParam (pHqMode) >= 0.5f;
    lastHqMode = hqMode;
    setLatencySamples (hqMode ? consoleChain.getOversampledLatencySamples() : 0);

    silentSamplesCount = 0;
    isSleeping = false;

    updateFiltersAndChain (true);
}

void BenBocazStudioProProcessor::releaseResources()
{
    acousticEngine.reset();
    consoleChain.reset();
    vocalMicModeler.reset();
    monitorVoicing.reset();
    cabVoicing.reset();
    silentSamplesCount = 0;
    isSleeping = false;
}

bool BenBocazStudioProProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    const auto inSet = layouts.getMainInputChannelSet();
    return inSet == juce::AudioChannelSet::stereo() || inSet == juce::AudioChannelSet::mono();
}

void BenBocazStudioProProcessor::updateFiltersAndChain (bool force)
{
    const int vSrc = static_cast<int> (loadParam (pVocalSrcMic));
    const int vTgt = static_cast<int> (loadParam (pVocalTgtMic));
    if (force || vSrc != lastVSrc || vTgt != lastVTgt)
    {
        vocalMicModeler.updateCurves (vSrc, vTgt);
        lastVSrc = vSrc;
        lastVTgt = vTgt;
    }

    const int srcIdx     = static_cast<int> (loadParam (pSource));
    const int monIdx     = static_cast<int> (loadParam (pMonitorType));
    const float drvAmt   = loadParam (pConsoleDrive);
    const bool mainSt    = loadParam (pMainStereo) >= 0.5f;

    const float mic1X = loadParam (pMicX[0]);
    const float mic1Y = loadParam (pMicY[0]);
    const float offAxisAngle = std::atan2 (std::abs (mic1X), 0.25f + mic1Y);
    const float offAxisNorm  = std::clamp (offAxisAngle / (juce::MathConstants<float>::pi * 0.42f), 0.0f, 1.0f);

    const bool fullVoicingChanged = force || srcIdx != lastSrcIdx || monIdx != lastMonIdx
                                 || mainSt != lastMainStereo || std::abs (drvAmt - lastDrvAmt) > 0.002f;
    if (fullVoicingChanged)
    {
        monitorVoicing.configure (srcIdx == 3, monIdx, drvAmt, offAxisNorm);
        cabVoicing.configure (srcIdx, monIdx, drvAmt, offAxisNorm, mainSt);
        lastSrcIdx     = srcIdx;
        lastMonIdx     = monIdx;
        lastDrvAmt     = drvAmt;
        lastOffAxis    = offAxisNorm;
        lastMainStereo = mainSt;
    }
    else if (std::abs (offAxisNorm - lastOffAxis) > 0.015f)
    {
        monitorVoicing.updateOffAxisOnly (offAxisNorm);
        cabVoicing.updateOffAxisOnly (offAxisNorm);
        lastOffAxis = offAxisNorm;
    }

    const int eqType      = static_cast<int> (loadParam (pEqType));
    const float hpf       = loadParam (pEqHpf);
    const int lowFreqIdx  = static_cast<int> (loadParam (pEqLowFreq));
    const float low       = loadParam (pEqLow);
    const int midFreqIdx  = static_cast<int> (loadParam (pEqMidFreq));
    const float mid       = loadParam (pEqMid);
    const int highFreqIdx = static_cast<int> (loadParam (pEqHighFreq));
    const float high      = loadParam (pEqHigh);

    if (force || eqType != lastEqType
        || lowFreqIdx != lastLowF || midFreqIdx != lastMidF || highFreqIdx != lastHighF
        || std::abs (hpf - lastHpf) > 0.05f || std::abs (low - lastLow) > 0.01f
        || std::abs (mid - lastMid) > 0.01f || std::abs (high - lastHigh) > 0.01f)
    {
        consoleChain.updateEq (eqType, hpf, lowFreqIdx, low, midFreqIdx, mid, highFreqIdx, high);
        lastEqType = eqType;
        lastLowF = lowFreqIdx; lastMidF = midFreqIdx; lastHighF = highFreqIdx;
        lastHpf = hpf; lastLow = low; lastMid = mid; lastHigh = high;
    }

    for (size_t m = 0; m < 3; ++m)
    {
        const bool  mOn    = loadParam (pMicEqOn[m]) >= 0.5f;
        const int   mType  = static_cast<int> (loadParam (pMicEqType[m]));
        const float mHpf   = loadParam (pMicEqHpf[m]);
        const int   mLowF  = static_cast<int> (loadParam (pMicEqLowFreq[m]));
        const float mLow   = loadParam (pMicEqLow[m]);
        const int   mMidF  = static_cast<int> (loadParam (pMicEqMidFreq[m]));
        const float mMid   = loadParam (pMicEqMid[m]);
        const int   mHighF = static_cast<int> (loadParam (pMicEqHighFreq[m]));
        const float mHigh  = loadParam (pMicEqHigh[m]);
        auto& c = lastMicEq[m];

        if (force || mOn != c.on
            || (mOn && (mType != c.type || mLowF != c.lowF || mMidF != c.midF || mHighF != c.highF
                     || std::abs (mHpf - c.hpf) > 0.05f || std::abs (mLow - c.low) > 0.01f
                     || std::abs (mMid - c.mid) > 0.01f || std::abs (mHigh - c.high) > 0.01f)))
        {
            acousticEngine.updateMicEq (static_cast<int> (m) + 2, mOn, mType, mHpf, mLowF, mLow, mMidF, mMid, mHighF, mHigh);
            c.on = mOn; c.type = mType; c.lowF = mLowF; c.midF = mMidF; c.highF = mHighF;
            c.hpf = mHpf; c.low = mLow; c.mid = mMid; c.high = mHigh;
        }
    }

    const int compType  = static_cast<int> (loadParam (pCompType));
    const float thresh  = loadParam (pCompThresh);
    const bool scLink   = loadParam (pCompScLink) >= 0.5f;
    const bool scFilter = loadParam (pCompScFilter) >= 0.5f;

    if (force || compType != lastCompType || std::abs (thresh - lastThresh) > 0.02f
        || scLink != lastScLink || scFilter != lastScFilter)
    {
        consoleChain.configureComps (compType, thresh, scFilter, scLink);
        lastCompType = compType; lastThresh = thresh;
        lastScLink = scLink; lastScFilter = scFilter;
    }
}

void BenBocazStudioProProcessor::processSourceVoicingStage (juce::AudioBuffer<float>& buffer, bool roomOn)
{
    if (! roomOn) return;
    monitorVoicing.processBuffer (buffer);
    cabVoicing.processBuffer (buffer);
}

void BenBocazStudioProProcessor::processRoomStage (juce::AudioBuffer<float>& buffer, int modeIdx, bool roomOn, juce::AudioBuffer<float>* mainTapOut)
{
    if (! roomOn)
    {
        acousticEngine.notifyRoomBypassed();
        if (modeIdx == 0)
            buffer.clear();
        return;
    }

    const bool parOn   = loadParam (pParCompOn) >= 0.5f;
    const int parRoute = static_cast<int> (loadParam (pParCompRoute));

    MultiMicRoomConfig cfg;
    cfg.modeIdx           = modeIdx;
    cfg.sourceIdx         = static_cast<int> (loadParam (pSource));
    cfg.roomIdx           = static_cast<int> (loadParam (pRoom));
    cfg.wallsLive         = static_cast<int> (loadParam (pWalls));
    cfg.phaseSafe         = loadParam (pPhaseAlign) >= 0.5f;
    cfg.phaseInvert       = loadParam (pPhaseInvert) >= 0.5f;
    cfg.mainStereo        = loadParam (pMainStereo) >= 0.5f;
    cfg.deMudOn           = loadParam (pRoomDeMud) >= 0.5f;
    cfg.soloMask          = soloMask.load (std::memory_order_relaxed);
    cfg.pairSpread        = loadParam (pPairSpread);
    cfg.roomAttack        = loadParam (pRoomAttack);
    cfg.roomAirTail       = loadParam (pRoomAirTail);
    cfg.fanSpeed          = hostPlayingAtomic.load (std::memory_order_relaxed)
                              ? static_cast<int> (loadParam (pFanSpeed))
                              : 0;
    cfg.fanTarget         = static_cast<int> (loadParam (pFanTarget));
    cfg.fanReverse        = loadParam (pFanReverse) >= 0.5f;
    cfg.fanDepth          = loadParam (pFanDepth);
    cfg.roomParallelCrush = parOn && (parRoute == 1);
    cfg.mainParallelCrush = parOn && (parRoute == 3);
    cfg.roomParallelAmt   = loadParam (pParCompAmt);

    cfg.micX    = { loadParam (pMicX[0]), loadParam (pMicX[1]), loadParam (pMicX[2]), loadParam (pMicX[3]) };
    cfg.micY    = { loadParam (pMicY[0]), loadParam (pMicY[1]), loadParam (pMicY[2]), loadParam (pMicY[3]) };
    cfg.micGain = { loadParam (pMicGain[0]), loadParam (pMicGain[1]), loadParam (pMicGain[2]), loadParam (pMicGain[3]) };

    acousticEngine.processMultiMicRoom (buffer, cfg, mainTapOut);
}

void BenBocazStudioProProcessor::processConsoleStage (juce::AudioBuffer<float>& buffer, bool hqMode)
{
    const int order    = static_cast<int> (loadParam (pChainOrder));
    const bool parOn   = loadParam (pParCompOn) >= 0.5f;
    const int parRoute = static_cast<int> (loadParam (pParCompRoute));

    OversampledConsoleChain::ChainSettings s;
    s.hqOversampling = hqMode;
    s.routingOrder   = (order == 1 || order == 3 || order == 4) ? 1 : 0;
    s.eqOn           = loadParam (pEqOn) >= 0.5f;
    s.compOn         = loadParam (pCompOn) >= 0.5f;
    s.compMix        = loadParam (pCompMix);
    s.parallelOn     = parOn && (parRoute == 0);
    s.parallelAmount = loadParam (pParCompAmt);
    s.tubeCircuit    = static_cast<int> (loadParam (pEqTubeModel));
    s.tubeDrive      = loadParam (pConsoleDrive);

    consoleChain.processBlock (buffer, s);
}

void BenBocazStudioProProcessor::processChamberStage (const juce::AudioBuffer<float>& feedBuffer,
                                                      juce::AudioBuffer<float>& outputBuffer,
                                                      float extraPreDelayMs)
{
    const bool enabled  = loadParam (pChamberOn) >= 0.5f;
    const int chType    = static_cast<int> (loadParam (pChamberType));
    const float chMix   = loadParam (pChamberMix);
    const float chDec   = loadParam (pChamberDecay);
    const float chPre   = loadParam (pChamberPreDelay) + extraPreDelayMs;
    const float chWid   = loadParam (pChamberWidth);
    const bool parOn    = loadParam (pParCompOn) >= 0.5f;
    const int parRoute  = static_cast<int> (loadParam (pParCompRoute));
    const float parAmt  = loadParam (pParCompAmt);

    acousticEngine.processChamber (feedBuffer, outputBuffer, chamberScratch, enabled, chType, chMix, chDec, chPre, chWid,
                                   parOn && (parRoute == 2), parAmt);
}

void BenBocazStudioProProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    bool hostTransportRunning = true; // Respaldo solo si el host no provee transporte
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
            hostTransportRunning = pos->getIsPlaying() || pos->getIsRecording();

    if (hostTransportRunning && ! wasHostTransportRunning)
        acousticEngine.notifyTransportStarted();
    wasHostTransportRunning = hostTransportRunning;

    const bool hqMode = loadParam (pHqMode) >= 0.5f;
    if (hqMode != lastHqMode)
    {
        lastHqMode = hqMode;
        setLatencySamples (hqMode ? consoleChain.getOversampledLatencySamples() : 0);
        isSleeping = false;
        silentSamplesCount = 0;
    }

    // Detector liviano de entrada para Smart Auto-Sleep + Input Monitoring / MIDI sin Play (-100 dBFS = 1e-5)
    float maxInAbs = 0.0f;
    const int scanCh = std::min (2, buffer.getNumChannels());
    for (int ch = 0; ch < scanCh; ++ch)
    {
        const auto* rPtr = buffer.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
        {
            const float a = std::abs (rPtr[i]);
            if (a > maxInAbs) maxInAbs = a;
        }
    }

    if (maxInAbs > 1.0e-5f)
    {
        isSleeping = false;
        silentSamplesCount = 0;
    }

    // El Fan corre en Play/Record O cuando entra audio en Input Monitoring / teclado MIDI (Command+K o fisico);
    // cuando la pista esta detenida y dormida en silencio, se apaga a 0% GPU.
    const bool fanShouldRun = hostTransportRunning || (! isSleeping);
    hostPlayingAtomic.store (fanShouldRun, std::memory_order_relaxed);

    if (needsFilterRefresh.load (std::memory_order_acquire))
    {
        isSleeping = false;
        silentSamplesCount = 0;
    }

    if (maxInAbs <= 1.0e-5f && isSleeping)
    {
        buffer.clear();
        outputVuDb.store (-60.0f, std::memory_order_relaxed);
        consoleChain.clearGr();
        return;
    }

    if (getTotalNumInputChannels() == 1 && buffer.getNumChannels() >= 2)
        buffer.copyFrom (1, 0, buffer, 0, 0, numSamples);

    const float targetInGain = AnalogDspFast::fastDbToGain (loadParam (pInputGain));
    smoothedInGain.setTargetValue (targetInGain);
    if (smoothedInGain.isSmoothing() || std::abs (targetInGain - 1.0f) > 1.0e-5f)
        smoothedInGain.applyGain (buffer, numSamples);

    const bool forceRefresh = needsFilterRefresh.exchange (false, std::memory_order_acq_rel);
    updateFiltersAndChain (forceRefresh);

    const bool vocalModOn = loadParam (pVocalModOn) >= 0.5f;
    const float vocalIn   = loadParam (pVocalInGain);
    const float vocalOut  = loadParam (pVocalOutGain);
    vocalMicModeler.process (buffer, vocalModOn, vocalIn, vocalOut);

    if (buffer.getNumChannels() >= 2)
    {
        const int modeIdx       = static_cast<int> (loadParam (pMode));
        const int order         = static_cast<int> (loadParam (pChainOrder));
        const bool roomOn       = loadParam (pRoomOn) >= 0.5f;
        const bool phaseOk      = loadParam (pPhaseAlign) >= 0.5f;
        const std::uint8_t mask = soloMask.load (std::memory_order_relaxed);
        const bool chamberActive = (loadParam (pChamberOn) >= 0.5f)
                                   && (loadParam (pChamberMix) > 0.001f);

        if (chamberActive && (dryTapBuffer.getNumChannels() < 2 || dryTapBuffer.getNumSamples() < numSamples))
            dryTapBuffer.setSize (2, numSamples, false, false, true);

        (void) phaseOk;
        (void) mask;

        // En modo Re-Mic con ROOM ON, Echo Chambers se alimenta del tap limpio de 1:MAIN
        // (post-VocalMod/EQ/Comp/Drive + nivel/distancia/solo de 1:MAIN, sin barro de los atriles 2/3/4).
        // En modo Reverb (100% Wet) o con ROOM OFF, toma el tap directo post-EQ/Comp.
        const bool useMainTap = chamberActive && roomOn && (modeIdx == 1);

        if (order == 0 || order == 1)
        {
            processConsoleStage (buffer, hqMode);
            processSourceVoicingStage (buffer, roomOn);

            if (chamberActive && ! useMainTap)
            {
                dryTapBuffer.copyFrom (0, 0, buffer, 0, 0, numSamples);
                dryTapBuffer.copyFrom (1, 0, buffer, 1, 0, numSamples);
            }

            processRoomStage (buffer, modeIdx, roomOn, useMainTap ? &dryTapBuffer : nullptr);
            processChamberStage (dryTapBuffer, buffer, 0.0f);
        }
        else if (order == 2 || order == 3)
        {
            processSourceVoicingStage (buffer, roomOn);
            processRoomStage (buffer, modeIdx, roomOn, nullptr);
            processConsoleStage (buffer, hqMode);

            if (chamberActive)
            {
                dryTapBuffer.copyFrom (0, 0, buffer, 0, 0, numSamples);
                dryTapBuffer.copyFrom (1, 0, buffer, 1, 0, numSamples);
            }

            processChamberStage (dryTapBuffer, buffer, 0.0f);
        }
        else
        {
            processSourceVoicingStage (buffer, roomOn);

            if (chamberActive && ! useMainTap)
            {
                dryTapBuffer.copyFrom (0, 0, buffer, 0, 0, numSamples);
                dryTapBuffer.copyFrom (1, 0, buffer, 1, 0, numSamples);
            }

            processRoomStage (buffer, modeIdx, roomOn, useMainTap ? &dryTapBuffer : nullptr);
            processChamberStage (dryTapBuffer, buffer, 0.0f);
            processConsoleStage (buffer, hqMode);
        }
    }

    const float targetOutGain = AnalogDspFast::fastDbToGain (loadParam (pOutputGain));
    smoothedOutGain.setTargetValue (targetOutGain);
    if (smoothedOutGain.isSmoothing() || std::abs (targetOutGain - 1.0f) > 1.0e-5f)
        smoothedOutGain.applyGain (buffer, numSamples);

    // Techo de seguridad suave + medicion RMS fusionados en 1 sola pasada sobre la memoria
    constexpr float softThresh  = 0.89125f;
    constexpr float softCeiling = 0.96605f;
    constexpr float softHead    = softCeiling - softThresh;
    constexpr float invSoftHead = 1.0f / softHead;

    const int numCh = std::min (2, buffer.getNumChannels());
    float sumSqL = 0.0f;
    float sumSqR = 0.0f;
    float maxOutAbs = 0.0f;

    const bool doMonoCheck = monoCheckAtomic.load (std::memory_order_relaxed);

    if (numCh == 2)
    {
        auto* dataL = buffer.getWritePointer (0);
        auto* dataR = buffer.getWritePointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            float xL = dataL[i];
            const float axL = std::abs (xL);
            if (axL > softThresh)
            {
                const float sh = softThresh + softHead * AnalogDspFast::fastTanh ((axL - softThresh) * invSoftHead);
                xL = (xL >= 0.0f) ? sh : -sh;
            }

            float xR = dataR[i];
            const float axR = std::abs (xR);
            if (axR > softThresh)
            {
                const float sh = softThresh + softHead * AnalogDspFast::fastTanh ((axR - softThresh) * invSoftHead);
                xR = (xR >= 0.0f) ? sh : -sh;
            }

            if (doMonoCheck)
            {
                const float mono = 0.5f * (xL + xR);
                xL = mono;
                xR = mono;
            }

            dataL[i] = xL;
            dataR[i] = xR;

            const float oL = std::abs (xL);
            const float oR = std::abs (xR);
            if (oL > maxOutAbs) maxOutAbs = oL;
            if (oR > maxOutAbs) maxOutAbs = oR;
            sumSqL += xL * xL;
            sumSqR += xR * xR;
        }
    }
    else if (numCh == 1)
    {
        auto* dataL = buffer.getWritePointer (0);
        for (int i = 0; i < numSamples; ++i)
        {
            float xL = dataL[i];
            const float axL = std::abs (xL);
            if (axL > softThresh)
            {
                const float sh = softThresh + softHead * AnalogDspFast::fastTanh ((axL - softThresh) * invSoftHead);
                xL = (xL >= 0.0f) ? sh : -sh;
                dataL[i] = xL;
            }
            if (axL > maxOutAbs) maxOutAbs = axL;
            sumSqL += xL * xL;
        }
    }

    const float invN = 1.0f / static_cast<float> (numSamples);
    const float rms = 0.5f * (std::sqrt (sumSqL * invN) + std::sqrt (sumSqR * invN));
    outputVuDb.store (AnalogDspFast::fastGainToDb (rms + 1e-6f), std::memory_order_relaxed);

    // Entra a reposo (0.0% CPU) solo cuando ENTRADA y SALIDA llevan 1.2s bajo -96.5 dBFS (0 colas cortadas!)
    if (maxInAbs <= 1.0e-5f && maxOutAbs <= 1.5e-5f)
    {
        silentSamplesCount += numSamples;
        if (silentSamplesCount >= static_cast<int> (currentSampleRate * 1.2))
            isSleeping = true;
    }
    else
    {
        silentSamplesCount = 0;
    }
}

juce::AudioProcessorEditor* BenBocazStudioProProcessor::createEditor()
{
    return new BenBocazStudioProEditor (*this);
}

void BenBocazStudioProProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void BenBocazStudioProProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState && xmlState->hasTagName (apvts.state.getType()))
    {
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));

        const juce::String irPath = apvts.state.getProperty ("customIRPath").toString();
        if (irPath.isNotEmpty())
        {
            const juce::File irFile (irPath);
            if (irFile.existsAsFile())
                acousticEngine.loadCustomImpulseResponse (irFile);
        }

        monoCheckAtomic.store (static_cast<bool> (apvts.state.getProperty ("monoCheck", false)), std::memory_order_relaxed);
        abInitialized = false;
        undoManager.clearUndoHistory();

        silentSamplesCount = 0;
        isSleeping = false;
        stateRevision.fetch_add (1, std::memory_order_relaxed);
        needsFilterRefresh.store (true, std::memory_order_release);
    }
}


void BenBocazStudioProProcessor::performUndo()
{
    if (undoManager.undo())
    {
        silentSamplesCount = 0;
        isSleeping = false;
        stateRevision.fetch_add (1, std::memory_order_relaxed);
        needsFilterRefresh.store (true, std::memory_order_release);
    }
}

void BenBocazStudioProProcessor::performRedo()
{
    if (undoManager.redo())
    {
        silentSamplesCount = 0;
        isSleeping = false;
        stateRevision.fetch_add (1, std::memory_order_relaxed);
        needsFilterRefresh.store (true, std::memory_order_release);
    }
}

void BenBocazStudioProProcessor::selectAbSlot (int slotIdx)
{
    const int target = (slotIdx == 1) ? 1 : 0;
    if (! abInitialized)
    {
        abSlots[0] = apvts.copyState();
        abSlots[1] = apvts.copyState();
        abInitialized = true;
    }

    if (target == activeAbSlot)
        return;

    const auto curScale = apvts.state.getProperty ("uiScale", 1.0);
    const auto curMono  = apvts.state.getProperty ("monoCheck", false);
    const auto curLock  = apvts.state.getProperty ("ioLock", false);

    abSlots[static_cast<size_t> (activeAbSlot)] = apvts.copyState();
    activeAbSlot = target;

    auto nextState = abSlots[static_cast<size_t> (activeAbSlot)].createCopy();
    if (nextState.isValid())
    {
        nextState.setProperty ("uiScale",   curScale, nullptr);
        nextState.setProperty ("monoCheck", curMono,  nullptr);
        nextState.setProperty ("ioLock",    curLock,  nullptr);
        apvts.replaceState (nextState);
        silentSamplesCount = 0;
        isSleeping = false;
        stateRevision.fetch_add (1, std::memory_order_relaxed);
        needsFilterRefresh.store (true, std::memory_order_release);
    }
}

void BenBocazStudioProProcessor::copyActiveAbToOther()
{
    if (! abInitialized)
    {
        abSlots[0] = apvts.copyState();
        abSlots[1] = apvts.copyState();
        abInitialized = true;
    }
    const int other = 1 - activeAbSlot;
    abSlots[static_cast<size_t> (other)] = apvts.copyState();
}

juce::File BenBocazStudioProProcessor::getPresetsRootFolder()
{
#if JUCE_MAC
    auto root = juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                    .getChildFile ("Library/Audio/Presets/Ben Bocaz Audio/Shangrila Studios");
#else
    auto root = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                    .getChildFile ("Ben Bocaz Audio/Shangrila Studios/Presets");
#endif
    return root;
}

bool BenBocazStudioProProcessor::savePresetToFile (const juce::File& file)
{
    auto state = apvts.copyState();
    state.removeProperty ("uiScale", nullptr);
    state.removeProperty ("monoCheck", nullptr);
    state.removeProperty ("ioLock", nullptr);
    state.removeProperty ("currentPreset", nullptr);
    state.removeProperty ("currentPresetPath", nullptr);
    state.setProperty ("pluginName", "Shangrila Studios", nullptr);
    state.setProperty ("presetFormatVersion", 1, nullptr);

    if (auto xml = state.createXml())
    {
        file.getParentDirectory().createDirectory();
        return xml->writeTo (file);
    }
    return false;
}

bool BenBocazStudioProProcessor::loadPresetFromFile (const juce::File& file, bool keepIoGains)
{
    if (! file.existsAsFile()) return false;
    auto xml = juce::XmlDocument::parse (file);
    if (! xml || ! xml->hasTagName (apvts.state.getType()))
        return false;

    const float savedIn  = loadParam (pInputGain);
    const float savedOut = loadParam (pOutputGain);
    const auto  curScale = apvts.state.getProperty ("uiScale", 1.0);
    const auto  curMono  = apvts.state.getProperty ("monoCheck", false);
    const auto  curLock  = apvts.state.getProperty ("ioLock", false);
    const auto  curSnap  = apvts.state.getProperty ("snapCenter", true);

    auto nextState = juce::ValueTree::fromXml (*xml);
    nextState.setProperty ("uiScale",   curScale, nullptr);
    nextState.setProperty ("monoCheck", curMono,  nullptr);
    nextState.setProperty ("ioLock",    curLock,  nullptr);
    if (! nextState.hasProperty ("snapCenter"))
        nextState.setProperty ("snapCenter", curSnap, nullptr);
    nextState.setProperty ("currentPresetPath", file.getFullPathName(), nullptr);

    undoManager.beginNewTransaction ("Load Preset");
    apvts.replaceState (nextState);

    if (keepIoGains)
    {
        if (auto* pIn = apvts.getParameter ("inputGain"))
            pIn->setValueNotifyingHost (pIn->convertTo0to1 (savedIn));
        if (auto* pOut = apvts.getParameter ("outputGain"))
            pOut->setValueNotifyingHost (pOut->convertTo0to1 (savedOut));
    }

    const juce::String irPath = apvts.state.getProperty ("customIRPath").toString();
    if (irPath.isNotEmpty())
    {
        const juce::File irFile (irPath);
        if (irFile.existsAsFile())
            acousticEngine.loadCustomImpulseResponse (irFile);
    }

    silentSamplesCount = 0;
    isSleeping = false;
    stateRevision.fetch_add (1, std::memory_order_relaxed);
    needsFilterRefresh.store (true, std::memory_order_release);
    return true;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BenBocazStudioProProcessor();
}
