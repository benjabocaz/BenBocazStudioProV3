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

        transDetectHp.prepare (sr);
        transDetectHp.setHighPass (800.0f, 0.7071f);

        harshBp.prepare (sr);
        harshBp.setBandPass (3800.0f, 1.15f);

        sibDetectHp.prepare (sr);
        sibDetectHp.setHighPass (6200.0f, 0.7071f);

        envAtkCoeff     = 1.0f - std::exp (-1.0f / (0.0020f * fs));
        envRelCoeff     = 1.0f - std::exp (-1.0f / (0.0450f * fs));
        transFastCoeff  = 1.0f - std::exp (-1.0f / (0.0008f * fs));
        transSlowCoeff  = 1.0f - std::exp (-1.0f / (0.0180f * fs));
        harshAtkCoeff   = 1.0f - std::exp (-1.0f / (0.0025f * fs));
        harshRelCoeff   = 1.0f - std::exp (-1.0f / (0.0400f * fs));
        sibAtkCoeff     = 1.0f - std::exp (-1.0f / (0.0012f * fs));
        sibRelCoeff     = 1.0f - std::exp (-1.0f / (0.0260f * fs));
        dcCoeff         = std::exp (-juce::MathConstants<float>::twoPi * 5.0f / fs);

        smInGain.reset (sr, 0.015);
        smOutGain.reset (sr, 0.015);
        wasEnabled = false;

        reset();
    }

    void reset()
    {
        invLow.reset(); invMid1.reset(); invMid2.reset(); invHigh.reset();
        tgtLow.reset(); tgtMid1.reset(); tgtMid2.reset(); tgtHigh.reset();
        transDetectHp.reset();
        harshBp.reset();
        sibDetectHp.reset();

        capEnv.fill (0.0f);
        transFastEnv.fill (0.0f);
        transSlowEnv.fill (0.0f);
        harshEnv.fill (0.0f);
        sibEnv.fill (0.0f);
        dcIn.fill (0.0f);
        dcOut.fill (0.0f);
    }

    void updateCurves (int sourceMicIdx, int targetMicIdx)
    {
        sourceIdx = std::clamp (sourceMicIdx, 0, 3);
        targetIdx = std::clamp (targetMicIdx, 0, 2);

        switch (sourceIdx)
        {
            case 0: // Shure SM27
                invLow.setLowShelf   (150.0f,  0.6f, 0.72f);
                invMid1.setBell      (420.0f, -0.6f, 1.20f);
                invMid2.setBell      (7800.0f,-2.2f, 1.35f);
                invHigh.setHighShelf (13500.0f,-0.5f, 0.70f);
                break;

            case 1: // Shure SM57
                invLow.setLowShelf   (145.0f,  3.5f, 0.70f);
                invMid1.setBell      (265.0f, -1.5f, 1.15f);
                invMid2.setBell      (5200.0f,-4.8f, 1.05f);
                invHigh.setHighShelf (11500.0f, 4.2f, 0.68f);
                break;

            case 2: // Shure SM7B
                invLow.setBell       (205.0f, -2.5f, 0.90f);
                invMid1.setBell      (1100.0f, 0.4f, 1.10f);
                invMid2.setBell      (3500.0f, 2.3f, 1.00f);
                invHigh.setHighShelf (9500.0f, 4.0f, 0.65f);
                break;

            default: // Generic LDC
                invLow.setBell       (300.0f, -1.6f, 1.25f);
                invMid1.setBell      (2400.0f,-0.7f, 1.30f);
                invMid2.setBell      (8600.0f,-3.2f, 1.80f);
                invHigh.setHighShelf (13500.0f,-0.8f, 0.72f);
                break;
        }

        switch (targetIdx)
        {
            case 0: // Sony C-800G
                tgtLow.setLowShelf   (90.0f,  -1.1f, 0.68f);
                tgtMid1.setBell      (3200.0f, 1.5f, 1.10f);
                tgtMid2.setBell      (6800.0f,-0.8f, 1.80f);
                tgtHigh.setHighShelf (10800.0f, 4.2f, 0.62f);
                break;

            case 1: // Neumann TLM 103
                tgtLow.setLowShelf   (135.0f,  1.5f, 0.70f);
                tgtMid1.setBell      (5600.0f, 2.8f, 0.92f);
                tgtMid2.setBell      (2800.0f, 0.6f, 1.20f);
                tgtHigh.setHighShelf (11800.0f, 2.1f, 0.68f);
                break;

            default: // Aston Origin
                tgtLow.setBell       (235.0f,  2.0f, 0.88f);
                tgtMid1.setBell      (2150.0f, 1.5f, 1.08f);
                tgtMid2.setBell      (7800.0f,-1.4f, 1.65f);
                tgtHigh.setHighShelf (12800.0f,-0.9f, 0.70f);
                break;
        }

        static constexpr std::array<std::array<float, 3>, 4> transMatrix {{
            { -0.10f,   0.04f,  -0.14f },
            {  0.25f,   0.36f,   0.14f },
            {  0.30f,   0.42f,   0.18f },
            { -0.08f,   0.08f,  -0.12f }
        }};
        transientAmount = transMatrix[static_cast<size_t> (sourceIdx)][static_cast<size_t> (targetIdx)];
    }

    void process (juce::AudioBuffer<float>& buffer, bool enabled, float inputDb, float outputDb)
    {
        if (! enabled)
        {
            wasEnabled = false;
            return;
        }

        const int numCh = std::min (2, buffer.getNumChannels());
        const int numSamples = buffer.getNumSamples();
        if (numCh <= 0 || numSamples <= 0) return;

        const float inTarget  = AnalogDspFast::fastDbToGain (inputDb);
        const float outTarget = AnalogDspFast::fastDbToGain (outputDb);

        if (! wasEnabled)
        {
            reset();
            smInGain.setCurrentAndTargetValue (inTarget);
            smOutGain.setCurrentAndTargetValue (outTarget);
            wasEnabled = true;
        }
        else
        {
            smInGain.setTargetValue  (inTarget);
            smOutGain.setTargetValue (outTarget);
        }

        float* chPtrs[2] {
            buffer.getWritePointer (0),
            numCh > 1 ? buffer.getWritePointer (1) : nullptr
        };

        bool isDualMono = (numCh == 2);
        if (isDualMono)
        {
            const float* pL = chPtrs[0];
            const float* pR = chPtrs[1];
            for (int i = 0; i < numSamples; ++i)
            {
                if (std::abs (pL[i] - pR[i]) > 1.0e-6f)
                {
                    isDualMono = false;
                    break;
                }
            }
        }

        const int activeCh = isDualMono ? 1 : numCh;
        const bool smoothIn  = smInGain.isSmoothing();
        const bool smoothOut = smOutGain.isSmoothing();

        const float harshMaxDuck = (targetIdx == 1) ? 0.32f : 0.24f;
        const float sibMaxDuck   = (targetIdx == 0) ? 0.42f : 0.34f;
        const float capFactor    = (targetIdx == 1) ? 0.10f : 0.16f;
        const bool isTubeMic     = (targetIdx == 0);
        const bool boostTrans    = (transientAmount > 0.005f);
        const bool softTrans     = (transientAmount < -0.005f);
        const float transScale   = boostTrans ? (transientAmount * 2.2f) : (-transientAmount * 2.4f);

        constexpr float c800Bias = 0.08f;
        const float c800BiasTanh = AnalogDspFast::fastTanh (c800Bias);
        const float c800InvSlope = 1.0f / (1.0f - c800BiasTanh * c800BiasTanh);

        const auto savedInSmooth  = smInGain;
        const auto savedOutSmooth = smOutGain;

        for (int ch = 0; ch < activeCh; ++ch)
        {
            const auto c = static_cast<size_t> (ch);
            float* data = chPtrs[c];

            auto localInSmooth  = savedInSmooth;
            auto localOutSmooth = savedOutSmooth;

            // 1. Ganancia de entrada (auto-vectorizable si no esta suavizando)
            if (smoothIn)
            {
                for (int i = 0; i < numSamples; ++i)
                    data[i] *= localInSmooth.getNextValue();
            }
            else if (std::abs (inTarget - 1.0f) > 1.0e-5f)
            {
                for (int i = 0; i < numSamples; ++i)
                    data[i] *= inTarget;
            }

            // 2. Curvas lineales de emulacion (8 biquads en registros CPU por bloques)
            invLow.processChannelBlock  (ch, data, numSamples);
            invMid1.processChannelBlock (ch, data, numSamples);
            invMid2.processChannelBlock (ch, data, numSamples);
            invHigh.processChannelBlock (ch, data, numSamples);

            tgtLow.processChannelBlock  (ch, data, numSamples);
            tgtMid1.processChannelBlock (ch, data, numSamples);
            tgtMid2.processChannelBlock (ch, data, numSamples);
            tgtHigh.processChannelBlock (ch, data, numSamples);

            // 3. Etapa dinamica + tubo + de-harsh + de-esser + DC en registros locales
            float lCapEnv       = capEnv[c];
            float lTransFastEnv = transFastEnv[c];
            float lTransSlowEnv = transSlowEnv[c];
            float lHarshEnv     = harshEnv[c];
            float lSibEnv       = sibEnv[c];
            float lDcIn         = dcIn[c];
            float lDcOut        = dcOut[c];

            const float lEnvAtk = envAtkCoeff, lEnvRel = envRelCoeff;
            const float lTrFast = transFastCoeff, lTrSlow = transSlowCoeff;
            const float lHarAtk = harshAtkCoeff, lHarRel = harshRelCoeff;
            const float lSibAtk = sibAtkCoeff, lSibRel = sibRelCoeff;
            const float lDcC    = dcCoeff;

            for (int i = 0; i < numSamples; ++i)
            {
                float x = data[i];

                const float tSig = std::abs (transDetectHp.processSample (ch, x));
                lTransFastEnv += lTrFast * (tSig - lTransFastEnv);
                lTransSlowEnv += lTrSlow * (tSig - lTransSlowEnv);
                const float transDelta = std::max (0.0f, lTransFastEnv - lTransSlowEnv);

                if (boostTrans)
                    x *= (1.0f + std::clamp (transDelta * transScale, 0.0f, 0.35f));
                else if (softTrans)
                    x /= (1.0f + std::clamp (transDelta * transScale, 0.0f, 0.25f));

                const float absX = std::abs (x);
                lCapEnv += ((absX > lCapEnv) ? lEnvAtk : lEnvRel) * (absX - lCapEnv);
                x /= (1.0f + lCapEnv * capFactor);

                if (isTubeMic)
                    x = (AnalogDspFast::fastTanh (x + c800Bias) - c800BiasTanh) * c800InvSlope;

                const float harshBand = harshBp.processSample (ch, x);
                const float absHarsh  = std::abs (harshBand);
                lHarshEnv += ((absHarsh > lHarshEnv) ? lHarAtk : lHarRel) * (absHarsh - lHarshEnv);

                const float harshOver = std::max (0.0f, lHarshEnv - (0.035f + lCapEnv * 0.28f));
                x -= harshBand * std::clamp (harshOver * 2.2f, 0.0f, harshMaxDuck);

                const float sibBand = sibDetectHp.processSample (ch, x);
                const float absSib  = std::abs (sibBand);
                lSibEnv += ((absSib > lSibEnv) ? lSibAtk : lSibRel) * (absSib - lSibEnv);

                const float sibOver = std::max (0.0f, lSibEnv - (0.025f + lCapEnv * 0.22f));
                x -= sibBand * std::clamp (sibOver * 2.6f, 0.0f, sibMaxDuck);

                const float dc = x - lDcIn + lDcC * lDcOut;
                lDcIn  = x;
                lDcOut = dc;

                const float outG = smoothOut ? localOutSmooth.getNextValue() : outTarget;
                data[i] = dc * outG;
            }

            capEnv[c]       = lCapEnv;
            transFastEnv[c] = lTransFastEnv;
            transSlowEnv[c] = lTransSlowEnv;
            harshEnv[c]     = lHarshEnv;
            sibEnv[c]       = lSibEnv;
            dcIn[c]         = lDcIn;
            dcOut[c]        = lDcOut;

            if (ch == activeCh - 1)
            {
                smInGain  = localInSmooth;
                smOutGain = localOutSmooth;
            }
        }

        if (isDualMono)
        {
            std::memcpy (chPtrs[1], chPtrs[0], static_cast<size_t> (numSamples) * sizeof (float));

            invLow.syncRightFromLeft();  invMid1.syncRightFromLeft();
            invMid2.syncRightFromLeft(); invHigh.syncRightFromLeft();
            tgtLow.syncRightFromLeft();  tgtMid1.syncRightFromLeft();
            tgtMid2.syncRightFromLeft(); tgtHigh.syncRightFromLeft();
            transDetectHp.syncRightFromLeft();
            harshBp.syncRightFromLeft();
            sibDetectHp.syncRightFromLeft();

            capEnv[1]       = capEnv[0];
            transFastEnv[1] = transFastEnv[0];
            transSlowEnv[1] = transSlowEnv[0];
            harshEnv[1]     = harshEnv[0];
            sibEnv[1]       = sibEnv[0];
            dcIn[1]         = dcIn[0];
            dcOut[1]        = dcOut[0];
        }
    }

private:
    class FastStaticBiquad
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate > 0.0 ? sampleRate : 44100.0;
            reset();
        }

        void reset()
        {
            z1 = { 0.0f, 0.0f };
            z2 = { 0.0f, 0.0f };
        }

        void syncRightFromLeft() noexcept
        {
            z1[1] = z1[0];
            z2[1] = z2[0];
        }

        void setBypass() { active = false; b0 = 1.0f; b1 = b2 = a1 = a2 = 0.0f; }

        void setHighPass (float freq, float q = 0.7071f)
        {
            active = true;
            freq = std::clamp (freq, 18.0f, static_cast<float> (sr * 0.45));
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float alpha = std::sin (w0) / (2.0f * std::max (0.1f, q));
            setNormalized ((1.0f + cosw) * 0.5f, -(1.0f + cosw), (1.0f + cosw) * 0.5f,
                           1.0f + alpha, -2.0f * cosw, 1.0f - alpha);
        }

        void setBandPass (float freq, float q = 1.0f)
        {
            active = true;
            freq = std::clamp (freq, 30.0f, static_cast<float> (sr * 0.45));
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float alpha = std::sin (w0) / (2.0f * std::max (0.15f, q));
            setNormalized (alpha, 0.0f, -alpha,
                           1.0f + alpha, -2.0f * cosw, 1.0f - alpha);
        }

        void setBell (float freq, float gainDb, float q = 1.0f)
        {
            if (std::abs (gainDb) < 0.01f) { setBypass(); return; }
            active = true;
            freq = std::clamp (freq, 20.0f, static_cast<float> (sr * 0.45));
            const float A = std::pow (10.0f, gainDb / 40.0f);
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float alpha = std::sin (w0) / (2.0f * std::max (0.1f, q));
            setNormalized (1.0f + alpha * A, -2.0f * cosw, 1.0f - alpha * A,
                           1.0f + alpha / A, -2.0f * cosw, 1.0f - alpha / A);
        }

        void setLowShelf (float freq, float gainDb, float q = 0.7071f)
        {
            if (std::abs (gainDb) < 0.01f) { setBypass(); return; }
            active = true;
            freq = std::clamp (freq, 20.0f, static_cast<float> (sr * 0.45));
            const float A = std::pow (10.0f, gainDb / 40.0f);
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float alpha = std::sin (w0) / (2.0f * std::max (0.25f, q));
            const float sq = 2.0f * std::sqrt (A) * alpha;
            setNormalized (A * ((A + 1.0f) - (A - 1.0f) * cosw + sq),
                           2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosw),
                           A * ((A + 1.0f) - (A - 1.0f) * cosw - sq),
                           (A + 1.0f) + (A - 1.0f) * cosw + sq,
                           -2.0f * ((A - 1.0f) + (A + 1.0f) * cosw),
                           (A + 1.0f) + (A - 1.0f) * cosw - sq);
        }

        void setHighShelf (float freq, float gainDb, float q = 0.7071f)
        {
            if (std::abs (gainDb) < 0.01f) { setBypass(); return; }
            active = true;
            freq = std::clamp (freq, 20.0f, static_cast<float> (sr * 0.45));
            const float A = std::pow (10.0f, gainDb / 40.0f);
            const float w0 = juce::MathConstants<float>::twoPi * freq / static_cast<float> (sr);
            const float cosw = std::cos (w0);
            const float alpha = std::sin (w0) / (2.0f * std::max (0.25f, q));
            const float sq = 2.0f * std::sqrt (A) * alpha;
            setNormalized (A * ((A + 1.0f) + (A - 1.0f) * cosw + sq),
                           -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosw),
                           A * ((A + 1.0f) + (A - 1.0f) * cosw - sq),
                           (A + 1.0f) - (A - 1.0f) * cosw + sq,
                           2.0f * ((A - 1.0f) - (A + 1.0f) * cosw),
                           (A + 1.0f) - (A - 1.0f) * cosw - sq);
        }

        inline float processSample (int ch, float x) noexcept
        {
            const auto c = static_cast<size_t> (ch & 1);
            const float y = b0 * x + z1[c];
            z1[c] = b1 * x - a1 * y + z2[c];
            z2[c] = b2 * x - a2 * y;
            return y;
        }

        inline void processChannelBlock (int ch, float* data, int numSamples) noexcept
        {
            if (! active) return;
            const auto c = static_cast<size_t> (ch & 1);
            const float lb0 = b0, lb1 = b1, lb2 = b2, la1 = a1, la2 = a2;
            float lz1 = z1[c], lz2 = z2[c];

            for (int i = 0; i < numSamples; ++i)
            {
                const float x = data[i];
                const float y = lb0 * x + lz1;
                lz1 = lb1 * x - la1 * y + lz2;
                lz2 = lb2 * x - la2 * y;
                data[i] = y;
            }

            z1[c] = lz1;
            z2[c] = lz2;
        }

    private:
        void setNormalized (float nb0, float nb1, float nb2, float na0, float na1, float na2)
        {
            const float inv = 1.0f / na0;
            b0 = nb0 * inv; b1 = nb1 * inv; b2 = nb2 * inv;
            a1 = na1 * inv; a2 = na2 * inv;
        }

        double sr = 44100.0;
        bool active = false;
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        std::array<float, 2> z1 { 0.0f, 0.0f };
        std::array<float, 2> z2 { 0.0f, 0.0f };
    };

    double sr = 44100.0;
    int sourceIdx = 0;
    int targetIdx = 0;
    float transientAmount = 0.0f;
    bool wasEnabled = false;

    FastStaticBiquad invLow, invMid1, invMid2, invHigh;
    FastStaticBiquad tgtLow, tgtMid1, tgtMid2, tgtHigh;
    FastStaticBiquad transDetectHp, harshBp, sibDetectHp;

    juce::SmoothedValue<float> smInGain { 1.0f }, smOutGain { 1.0f };
    float envAtkCoeff = 0.01f, envRelCoeff = 0.0005f;
    float transFastCoeff = 0.025f, transSlowCoeff = 0.0012f;
    float harshAtkCoeff = 0.01f, harshRelCoeff = 0.0008f;
    float sibAtkCoeff = 0.02f, sibRelCoeff = 0.001f;
    float dcCoeff = 0.9993f;

    std::array<float, 2> capEnv       { 0.0f, 0.0f };
    std::array<float, 2> transFastEnv { 0.0f, 0.0f };
    std::array<float, 2> transSlowEnv { 0.0f, 0.0f };
    std::array<float, 2> harshEnv     { 0.0f, 0.0f };
    std::array<float, 2> sibEnv       { 0.0f, 0.0f };
    std::array<float, 2> dcIn         { 0.0f, 0.0f };
    std::array<float, 2> dcOut        { 0.0f, 0.0f };
};
