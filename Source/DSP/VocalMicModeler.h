#pragma once
#include "AnalogModules.h"

class VocalMicModeler
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate > 0.0 ? sampleRate : 44100.0;
        const float fs = static_cast<float> (sr);

        invLow.prepare (sr);  invMid1.prepare (sr);  invMid2.prepare (sr);  invHigh.prepare (sr);
        tgtLow.prepare (sr);  tgtMid1.prepare (sr);  tgtMid2.prepare (sr);  tgtHigh.prepare (sr);

        // Banda 1: Detector dinámico de aspereza en medios-altos (2.6 kHz - 5.6 kHz)
        harshHp.prepare (sr);
        harshHp.setHighPass (2600.0f, 0.7071f);
        harshLp.prepare (sr);
        harshLp.setLowPass  (5600.0f, 0.7071f);

        // Banda 2: Detector dinámico de sibilancias (6.2 kHz+)
        sibDetectHp.prepare (sr);
        sibDetectHp.setHighPass (6200.0f, 0.7071f);

        envAtkCoeff   = 1.0f - std::exp (-1.0f / (0.0020f * fs));
        envRelCoeff   = 1.0f - std::exp (-1.0f / (0.0450f * fs));
        harshAtkCoeff = 1.0f - std::exp (-1.0f / (0.0025f * fs));
        harshRelCoeff = 1.0f - std::exp (-1.0f / (0.0400f * fs));
        sibAtkCoeff   = 1.0f - std::exp (-1.0f / (0.0012f * fs));
        sibRelCoeff   = 1.0f - std::exp (-1.0f / (0.0260f * fs));

        smInGain.reset (sr, 0.015);
        smOutGain.reset (sr, 0.015);

        reset();
    }

    void reset()
    {
        invLow.reset(); invMid1.reset(); invMid2.reset(); invHigh.reset();
        tgtLow.reset(); tgtMid1.reset(); tgtMid2.reset(); tgtHigh.reset();
        harshHp.reset(); harshLp.reset();
        sibDetectHp.reset();

        capEnv.fill (0.0f);
        harshEnv.fill (0.0f);
        sibEnv.fill (0.0f);
        dcIn.fill (0.0f);
        dcOut.fill (0.0f);
    }

    void updateCurves (int sourceMicIdx, int targetMicIdx)
    {
        // 1. DE-VOICING FIDEDIGNO DEL MICRÓFONO DE ENTRADA (4 bandas TPT-SVF)
        switch (sourceMicIdx)
        {
            case 0: // Shure SM27 (Condensador plano con leve presencia en 7-9 kHz)
                invLow.setLowShelf   (150.0f,  0.6f, 0.72f);
                invMid1.setBell      (420.0f, -0.6f, 1.20f);
                invMid2.setBell      (7800.0f,-2.2f, 1.35f);
                invHigh.setHighShelf (13500.0f,-0.5f, 0.70f);
                break;

            case 1: // Shure SM57 (Caída en graves, pico fuerte 4.5-6 kHz, caída >11 kHz)
                invLow.setLowShelf   (145.0f,  3.5f, 0.70f);
                invMid1.setBell      (265.0f, -1.5f, 1.15f);
                invMid2.setBell      (5200.0f,-4.8f, 1.05f);
                invHigh.setHighShelf (11500.0f, 4.2f, 0.68f);
                break;

            case 2: // Shure SM7B (Cuerpo en 180-220 Hz, oscuro sobre 6-9 kHz)
                invLow.setBell       (205.0f, -2.5f, 0.90f);
                invMid1.setBell      (1100.0f, 0.4f, 1.10f);
                invMid2.setBell      (3500.0f, 2.3f, 1.00f);
                invHigh.setHighShelf (9500.0f, 4.0f, 0.65f);
                break;

            default: // Generic LDC (Típica cápsula K67 económica: pico en 8.6 kHz)
                invLow.setBell       (300.0f, -1.6f, 1.25f);
                invMid1.setBell      (2400.0f,-0.7f, 1.30f);
                invMid2.setBell      (8600.0f,-3.2f, 1.80f);
                invHigh.setHighShelf (13500.0f,-0.8f, 0.72f);
                break;
        }

        // 2. CURVA DE CÁPSULA DEL MICRÓFONO DESTINO
        targetIdx = std::clamp (targetMicIdx, 0, 2);
        switch (targetIdx)
        {
            case 0: // Sony C-800G (Brillo hi-fi sedoso + presencia limpia + sub firme)
                tgtLow.setLowShelf   (90.0f,  -1.1f, 0.68f);
                tgtMid1.setBell      (3200.0f, 1.5f, 1.10f);
                tgtMid2.setBell      (6800.0f,-0.8f, 1.80f);
                tgtHigh.setHighShelf (10800.0f, 4.2f, 0.62f);
                break;

            case 1: // Neumann TLM 103 (Cuerpo K87/K103 + lift clásico sobre 5 kHz)
                tgtLow.setLowShelf   (135.0f,  1.5f, 0.70f);
                tgtMid1.setBell      (5600.0f, 2.8f, 0.92f);
                tgtMid2.setBell      (2800.0f, 0.6f, 1.20f);
                tgtHigh.setHighShelf (11800.0f, 2.1f, 0.68f);
                break;

            default: // Aston Origin (Cálido británico en medios-bajos, agudos controlados)
                tgtLow.setBell       (235.0f,  2.0f, 0.88f);
                tgtMid1.setBell      (2150.0f, 1.5f, 1.08f);
                tgtMid2.setBell      (7800.0f,-1.4f, 1.65f);
                tgtHigh.setHighShelf (12800.0f,-0.9f, 0.70f);
                break;
        }
    }

    void process (juce::AudioBuffer<float>& buffer, bool enabled, float inputDb, float outputDb)
    {
        if (! enabled) return;

        smInGain.setTargetValue  (juce::Decibels::decibelsToGain (inputDb));
        smOutGain.setTargetValue (juce::Decibels::decibelsToGain (outputDb));

        const int numCh = std::min (2, buffer.getNumChannels());
        const int numSamples = buffer.getNumSamples();

        // Sensibilidad del guardián de aspereza/sibilancia según el micrófono destino
        const float harshMaxDuck = (targetIdx == 1) ? 0.32f : 0.24f; // TLM 103 tiene más empuje en 5 kHz
        const float sibMaxDuck   = (targetIdx == 0) ? 0.42f : 0.34f; // C-800G tiene más aire sobre 10 kHz

        for (int i = 0; i < numSamples; ++i)
        {
            const float inG  = smInGain.getNextValue();
            const float outG = smOutGain.getNextValue();

            for (int ch = 0; ch < numCh; ++ch)
            {
                const auto c = static_cast<size_t> (ch);
                float x = buffer.getSample (ch, i) * inG;

                // 1. De-voicing del micrófono real + cápsula destino
                x = invLow.processSample  (ch, x);
                x = invMid1.processSample (ch, x);
                x = invMid2.processSample (ch, x);
                x = invHigh.processSample (ch, x);

                x = tgtLow.processSample  (ch, x);
                x = tgtMid1.processSample (ch, x);
                x = tgtMid2.processSample (ch, x);
                x = tgtHigh.processSample (ch, x);

                // 2. Envolvente general de la voz + micro-dinámica natural de diafragma
                const float absX = std::abs (x);
                const float cCoeff = (absX > capEnv[c]) ? envAtkCoeff : envRelCoeff;
                capEnv[c] += cCoeff * (absX - capEnv[c]);
                const float capComp = 1.0f / (1.0f + capEnv[c] * (targetIdx == 1 ? 0.14f : 0.22f));
                x *= capComp;

                // 3A. Control dinámico relativo de aspereza (2.6 - 5.6 kHz, estilo Soothe)
                const float harshBand = harshLp.processSample (ch, harshHp.processSample (ch, x));
                const float absHarsh  = std::abs (harshBand);
                const float hCoeff    = (absHarsh > harshEnv[c]) ? harshAtkCoeff : harshRelCoeff;
                harshEnv[c] += hCoeff * (absHarsh - harshEnv[c]);

                const float harshThresh = 0.035f + capEnv[c] * 0.28f;
                const float harshOver   = std::max (0.0f, harshEnv[c] - harshThresh);
                const float harshDuck   = std::clamp (harshOver * 2.2f, 0.0f, harshMaxDuck);
                x -= harshBand * harshDuck;

                // 3B. Control dinámico relativo de sibilancias (6.2 kHz+)
                const float sibBand = sibDetectHp.processSample (ch, x);
                const float absSib  = std::abs (sibBand);
                const float sCoeff  = (absSib > sibEnv[c]) ? sibAtkCoeff : sibRelCoeff;
                sibEnv[c] += sCoeff * (absSib - sibEnv[c]);

                const float sibThresh = 0.025f + capEnv[c] * 0.22f;
                const float sibOver   = std::max (0.0f, sibEnv[c] - sibThresh);
                const float sibDuck   = std::clamp (sibOver * 2.6f, 0.0f, sibMaxDuck);
                x -= sibBand * sibDuck;

                // 4. Etapa electrónica real del micrófono destino
                float y = x;
                if (targetIdx == 0) // Sony C-800G: Válvula 6AU6 con Dynamic Cathode Bias y Sag
                {
                    const float sag = 1.0f / (1.0f + capEnv[c] * 0.26f);
                    const float bias = 0.050f + 0.040f * capEnv[c];
                    const float driven = x * (1.34f * sag) + bias;
                    y = (std::tanh (driven) - std::tanh (bias)) * 0.82f;
                }
                else if (targetIdx == 1) // Neumann TLM 103: FET sin transformador (ultralimpio y rápido)
                {
                    const float driven = x * 1.06f;
                    y = (driven / std::sqrt (1.0f + 0.12f * driven * driven)) * 0.95f;
                }
                else // Aston Origin: Clase A discreto con calidez sutil
                {
                    const float bias = 0.028f;
                    const float driven = x * 1.22f + bias;
                    y = (std::tanh (driven) - std::tanh (bias)) * 0.87f;
                }

                // DC Blocker transparente
                const float dc = y - dcIn[c] + 0.9985f * dcOut[c];
                dcIn[c] = y;
                dcOut[c] = dc;

                buffer.setSample (ch, i, dc * outG);
            }
        }
    }

private:
    double sr = 44100.0;
    int targetIdx = 0;

    TptSvfStereo invLow, invMid1, invMid2, invHigh;
    TptSvfStereo tgtLow, tgtMid1, tgtMid2, tgtHigh;
    StereoBiquad harshHp, harshLp, sibDetectHp;

    juce::SmoothedValue<float> smInGain { 1.0f }, smOutGain { 1.0f };
    float envAtkCoeff = 0.01f, envRelCoeff = 0.0005f;
    float harshAtkCoeff = 0.01f, harshRelCoeff = 0.0008f;
    float sibAtkCoeff = 0.02f, sibRelCoeff = 0.001f;

    std::array<float, 2> capEnv   { 0.0f, 0.0f };
    std::array<float, 2> harshEnv { 0.0f, 0.0f };
    std::array<float, 2> sibEnv   { 0.0f, 0.0f };
    std::array<float, 2> dcIn     { 0.0f, 0.0f };
    std::array<float, 2> dcOut    { 0.0f, 0.0f };
};
