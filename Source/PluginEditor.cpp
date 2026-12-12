#include "PluginEditor.h"
#include <queue>

#if HAS_CUSTOM_ASSETS
 #include "BinaryData.h"
#endif

namespace
{
    juce::Image fitImageToMax (const juce::Image& img, int maxW, int maxH)
    {
        if (! img.isValid()) return img;
        const int w = img.getWidth();
        const int h = img.getHeight();
        if (w <= maxW && h <= maxH) return img;

        const float scale = std::min (static_cast<float> (maxW) / static_cast<float> (w),
                                      static_cast<float> (maxH) / static_cast<float> (h));
        const int nw = std::max (1, static_cast<int> (std::round (w * scale)));
        const int nh = std::max (1, static_cast<int> (std::round (h * scale)));
        return img.rescaled (nw, nh, juce::Graphics::highResamplingQuality);
    }

    void removeGreenScreen (juce::Image& img, bool trimBottomBand = false)
    {
        if (! img.isValid()) return;

        juce::Image argb = img.convertedToFormat (juce::Image::ARGB);
        const int w = argb.getWidth();
        const int h = argb.getHeight();
        const int effectiveBottom = trimBottomBand ? static_cast<int> (h * 0.84f) : h;

        juce::Image::BitmapData data (argb, juce::Image::BitmapData::readWrite);

        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                if (y >= effectiveBottom)
                {
                    data.setPixelColour (x, y, juce::Colour (0x00000000));
                    continue;
                }

                const auto px = data.getPixelColour (x, y);
                const int r = static_cast<int> (px.getRed());
                const int g = static_cast<int> (px.getGreen());
                const int b = static_cast<int> (px.getBlue());

                const int excessGreen = g - std::max (r, b);

                if (g > 85 && excessGreen > 34)
                {
                    data.setPixelColour (x, y, juce::Colour (0x00000000));
                }
                else if (g > 70 && excessGreen > 14)
                {
                    const float spill = std::clamp ((static_cast<float> (excessGreen) - 14.0f) / 22.0f, 0.0f, 1.0f);
                    const int newAlpha = static_cast<int> (std::round (px.getAlpha() * (1.0f - spill)));
                    const int clampedG = std::min (g, std::max (r, b) + 12);
                    data.setPixelColour (x, y, juce::Colour::fromRGBA (static_cast<juce::uint8> (r),
                                                                      static_cast<juce::uint8> (clampedG),
                                                                      static_cast<juce::uint8> (b),
                                                                      static_cast<juce::uint8> (std::clamp (newAlpha, 0, 255))));
                }
            }
        }

        img = argb;
    }


    // Recorte inteligente para FRFR Guitar (Blanco), FRFR Bass y Line/Direct (DI):
    // 1) Respeta transparencia nativa de PNG (recortando bordes vacios).
    // 2) Si trae fondo verde -> removeGreenScreen.
    // 3) Si trae fondo uniforme blanco/negro -> flood-fill BFS solo desde el borde exterior (nunca muerde la caja!).
    void prepareSmartSourceCutout (juce::Image& img)
    {
        if (! img.isValid()) return;

        juce::Image argb = img.convertedToFormat (juce::Image::ARGB);
        const int w = argb.getWidth();
        const int h = argb.getHeight();
        if (w < 4 || h < 4) { img = argb; return; }

        bool alreadyTransparent = false;
        bool isGreenBg = false;
        int bgR = 255, bgG = 255, bgB = 255;

        {
            juce::Image::BitmapData data (argb, juce::Image::BitmapData::readOnly);
            const auto c0 = data.getPixelColour (0, 0);
            const auto c1 = data.getPixelColour (w - 1, 0);
            const auto c2 = data.getPixelColour (0, h - 1);
            const auto c3 = data.getPixelColour (w - 1, h - 1);

            if (c0.getAlpha() < 24 && c1.getAlpha() < 24 && c2.getAlpha() < 24 && c3.getAlpha() < 24)
                alreadyTransparent = true;

            bgR = (static_cast<int> (c0.getRed())   + c1.getRed()   + c2.getRed()   + c3.getRed())   / 4;
            bgG = (static_cast<int> (c0.getGreen()) + c1.getGreen() + c2.getGreen() + c3.getGreen()) / 4;
            bgB = (static_cast<int> (c0.getBlue())  + c1.getBlue()  + c2.getBlue()  + c3.getBlue())  / 4;

            if (! alreadyTransparent && bgG > 90 && (bgG - std::max (bgR, bgB)) > 32)
                isGreenBg = true;
        }

        if (isGreenBg)
        {
            removeGreenScreen (argb, false);
        }
        else if (! alreadyTransparent)
        {
            juce::Image::BitmapData data (argb, juce::Image::BitmapData::readWrite);
            std::vector<std::uint8_t> visited (static_cast<size_t> (w * h), 0);
            std::queue<int> q;

            auto isBgLike = [&] (int x, int y) noexcept -> bool
            {
                const auto px = data.getPixelColour (x, y);
                const int dr = std::abs (static_cast<int> (px.getRed())   - bgR);
                const int dg = std::abs (static_cast<int> (px.getGreen()) - bgG);
                const int db = std::abs (static_cast<int> (px.getBlue())  - bgB);
                return (dr + dg + db) <= 46;
            };

            auto pushIfBg = [&] (int x, int y)
            {
                const int idx = y * w + x;
                if (! visited[static_cast<size_t> (idx)] && isBgLike (x, y))
                {
                    visited[static_cast<size_t> (idx)] = 1;
                    q.push (idx);
                }
            };

            for (int x = 0; x < w; ++x) { pushIfBg (x, 0); pushIfBg (x, h - 1); }
            for (int y = 0; y < h; ++y) { pushIfBg (0, y); pushIfBg (w - 1, y); }

            while (! q.empty())
            {
                const int idx = q.front();
                q.pop();
                const int x = idx % w;
                const int y = idx / w;
                data.setPixelColour (x, y, juce::Colour (0x00000000));

                if (x > 0)     pushIfBg (x - 1, y);
                if (x + 1 < w) pushIfBg (x + 1, y);
                if (y > 0)     pushIfBg (x, y - 1);
                if (y + 1 < h) pushIfBg (x, y + 1);
            }

            for (int y = 1; y < h - 1; ++y)
            {
                for (int x = 1; x < w - 1; ++x)
                {
                    const size_t idx = static_cast<size_t> (y * w + x);
                    if (visited[idx]) continue;
                    const int bgNeighbors = static_cast<int> (visited[idx - 1]) + static_cast<int> (visited[idx + 1])
                                          + static_cast<int> (visited[idx - static_cast<size_t> (w)])
                                          + static_cast<int> (visited[idx + static_cast<size_t> (w)]);
                    if (bgNeighbors > 0)
                    {
                        const auto px = data.getPixelColour (x, y);
                        const int dr = std::abs (static_cast<int> (px.getRed())   - bgR);
                        const int dg = std::abs (static_cast<int> (px.getGreen()) - bgG);
                        const int db = std::abs (static_cast<int> (px.getBlue())  - bgB);
                        const int diff = dr + dg + db;
                        if (diff < 88)
                        {
                            const float a = std::clamp ((static_cast<float> (diff) - 36.0f) / 52.0f, 0.0f, 1.0f);
                            data.setPixelColour (x, y, px.withMultipliedAlpha (a));
                        }
                    }
                }
            }
        }

        int minX = w, minY = h, maxX = -1, maxY = -1;
        {
            juce::Image::BitmapData data (argb, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < h; ++y)
            {
                for (int x = 0; x < w; ++x)
                {
                    if (data.getPixelColour (x, y).getAlpha() > 14)
                    {
                        if (x < minX) minX = x;
                        if (x > maxX) maxX = x;
                        if (y < minY) minY = y;
                        if (y > maxY) maxY = y;
                    }
                }
            }
        }

        if (maxX >= minX && maxY >= minY)
            img = argb.getClippedImage ({ minX, minY, maxX - minX + 1, maxY - minY + 1 }).createCopy();
        else
            img = argb;
    }

    void removeBlackBackground (juce::Image& img)
    {
        if (! img.isValid()) return;

        juce::Image argb = img.convertedToFormat (juce::Image::ARGB);
        const int w = argb.getWidth();
        const int h = argb.getHeight();
        juce::Image::BitmapData data (argb, juce::Image::BitmapData::readWrite);

        for (int y = 0; y < h; ++y)
        {
            for (int x = 0; x < w; ++x)
            {
                const auto px = data.getPixelColour (x, y);
                const int r = static_cast<int> (px.getRed());
                const int g = static_cast<int> (px.getGreen());
                const int b = static_cast<int> (px.getBlue());
                const int maxC = std::max ({ r, g, b });

                if (maxC <= 18)
                {
                    data.setPixelColour (x, y, juce::Colour (0x00000000));
                }
                else
                {
                    const float norm  = std::clamp ((static_cast<float> (maxC) - 18.0f) / 237.0f, 0.0f, 1.0f);
                    const float alpha = std::pow (norm, 0.72f);
                    const float boost = std::min (1.0f / std::max (alpha, 0.05f), 2.1f);

                    const auto nr = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (r * boost)), 0, 255));
                    const auto ng = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (g * boost)), 0, 255));
                    const auto nb = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (b * boost)), 0, 255));
                    const auto na = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (alpha * 255.0f)), 0, 255));

                    data.setPixelColour (x, y, juce::Colour::fromRGBA (nr, ng, nb, na));
                }
            }
        }

        img = argb;
    }
}

//==============================================================================
// SharedStudioAssets (1 copia en RAM para todas las instancias abiertas:
// assets, tapas de perillas 2x, caratulas VU 2x, chasis 2x y salas 2x)
//==============================================================================
juce::Image SharedStudioAssets::loadBinaryResourceImage (int resIdx)
{
#if HAS_CUSTOM_ASSETS
    if (resIdx < 0 || resIdx >= BinaryData::namedResourceListSize)
        return {};
    int dataSize = 0;
    if (const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[resIdx], dataSize))
        return juce::ImageFileFormat::loadFrom (data, static_cast<size_t> (dataSize));
#else
    (void) resIdx;
#endif
    return {};
}

SharedStudioAssets::SharedStudioAssets()
{
#if HAS_CUSTOM_ASSETS
    // Escaneo instantaneo (<0.05 ms): decodifica solo chasis/logo/mics siempre visibles;
    // las 4 salas (1400x700) y 10 fuentes (520x520) se decodifican bajo demanda (Lazy Loading)!
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        const juce::String resName (BinaryData::namedResourceList[i]);

        if (resName.containsIgnoreCase ("neon_studios"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
            {
                auto n = fitImageToMax (img, 600, 200);
                removeBlackBackground (n);
                neonTitleImg = n;
            }
        }
        else if (resName.containsIgnoreCase ("logo") || resName.containsIgnoreCase ("pte"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
                logoImage = fitImageToMax (img, 720, 240);
        }
        else if (resName.containsIgnoreCase ("volcano"))
        {
            if (resName.containsIgnoreCase ("closed")) roomResIdx[2] = i;
            else                                       roomResIdx[3] = i;
        }
        else if (resName.containsIgnoreCase ("canyon"))
            roomResIdx[1] = i;
        else if (resName.containsIgnoreCase ("shangri"))
            roomResIdx[0] = i;
        else if (resName.containsIgnoreCase ("chassis") || resName.containsIgnoreCase ("wood"))
            chassisResIdx = i;
        else if (resName.containsIgnoreCase ("frfr") && resName.containsIgnoreCase ("bass"))
            frfrBassResIdx = i;
        else if (resName.containsIgnoreCase ("frfr"))
            frfrGuitarResIdx = i;
        else if ((resName.containsIgnoreCase ("line_mono")
                  || resName.containsIgnoreCase ("line_direct")
                  || resName.containsIgnoreCase ("source_line")
                  || resName.containsIgnoreCase ("src_line")
                  || resName.startsWithIgnoreCase ("line"))
                 && ! resName.containsIgnoreCase ("linearray")
                 && ! resName.containsIgnoreCase ("line_array"))
            lineDirectResIdx = i;
        else if (resName.containsIgnoreCase ("vocals"))        sourceResIdx[0] = i;
        else if (resName.containsIgnoreCase ("drums"))         sourceResIdx[1] = i;
        else if (resName.containsIgnoreCase ("ensemble"))      sourceResIdx[2] = i;
        else if (resName.containsIgnoreCase ("monitors"))      sourceResIdx[3] = i;
        else if (resName.containsIgnoreCase ("guitar_mono"))   sourceResIdx[4] = i;
        else if (resName.containsIgnoreCase ("guitar_stereo")) sourceResIdx[5] = i;
        else if (resName.containsIgnoreCase ("bass"))          sourceResIdx[6] = i;
        else if (resName.containsIgnoreCase ("far_l"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
            { auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); farMicImgs[0] = m; }
        }
        else if (resName.containsIgnoreCase ("far_r"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
            { auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); farMicImgs[1] = m; }
        }
        else if (resName.containsIgnoreCase ("main_mono"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
            { auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[0] = m; }
        }
        else if (resName.containsIgnoreCase ("main_xy"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
            { auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[1] = m; }
        }
        else if (resName.containsIgnoreCase ("stereo_pair"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
            { auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[2] = m; }
        }
        else if (resName.containsIgnoreCase ("decca"))
        {
            if (auto img = loadBinaryResourceImage (i); img.isValid())
            { auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[3] = m; }
        }
        else if (resName.containsIgnoreCase ("room") && roomResIdx[0] < 0)
            roomResIdx[0] = i;
    }
#endif
}

juce::Image SharedStudioAssets::loadRoomRawTemp (int visualSlot) const
{
    const auto slot = static_cast<size_t> (std::clamp (visualSlot, 0, 3));
    if (roomResIdx[slot] >= 0)
    {
        if (auto img = loadBinaryResourceImage (roomResIdx[slot]); img.isValid())
            return fitImageToMax (img, 1400, 700);
    }
    return {};
}

juce::Image SharedStudioAssets::loadChassisTemp() const
{
    if (chassisResIdx >= 0)
    {
        if (auto img = loadBinaryResourceImage (chassisResIdx); img.isValid())
            return fitImageToMax (img, 1600, 1000);
    }
    return {};
}

const juce::Image& SharedStudioAssets::getSourceImage (int idx)
{
    const auto u = static_cast<size_t> (std::clamp (idx, 0, 6));
    if (! sourceImgs[u].isValid() && sourceResIdx[u] >= 0)
    {
        if (auto img = loadBinaryResourceImage (sourceResIdx[u]); img.isValid())
        {
            const int maxD = (u < 4) ? 520 : 480;
            auto s = fitImageToMax (img, maxD, maxD);
            removeGreenScreen (s, u == 5);
            sourceImgs[u] = s;
        }
    }
    return sourceImgs[u];
}

const juce::Image& SharedStudioAssets::getFrfrGuitarImage()
{
    if (! frfrGuitarImg.isValid() && frfrGuitarResIdx >= 0)
    {
        if (auto img = loadBinaryResourceImage (frfrGuitarResIdx); img.isValid())
        {
            auto s = fitImageToMax (img, 480, 480);
            prepareSmartSourceCutout (s);
            frfrGuitarImg = s;
        }
    }
    return frfrGuitarImg;
}

const juce::Image& SharedStudioAssets::getFrfrBassImage()
{
    if (! frfrBassImg.isValid() && frfrBassResIdx >= 0)
    {
        if (auto img = loadBinaryResourceImage (frfrBassResIdx); img.isValid())
        {
            auto s = fitImageToMax (img, 480, 480);
            prepareSmartSourceCutout (s);
            frfrBassImg = s;
        }
    }
    return frfrBassImg;
}

const juce::Image& SharedStudioAssets::getLineDirectImage()
{
    if (! lineDirectImg.isValid() && lineDirectResIdx >= 0)
    {
        if (auto img = loadBinaryResourceImage (lineDirectResIdx); img.isValid())
        {
            auto s = fitImageToMax (img, 480, 360);
            prepareSmartSourceCutout (s);
            lineDirectImg = s;
        }
    }
    return lineDirectImg;
}

const juce::Image& SharedStudioAssets::getOrCreateKnobCapCache (int diameterPx, StudioKnobStyle style)
{
    const int d = std::clamp (diameterPx, 16, 160);
    const auto key = std::make_pair (d, static_cast<int> (style));
    auto it = knobCapCache.find (key);
    if (it != knobCapCache.end())
        return it->second;

    constexpr int scale = 2;
    const int pad = 6 * scale;
    const int imgSize = d * scale + pad * 2;
    juce::Image img (juce::Image::ARGB, imgSize, imgSize, true);

    const float cx = static_cast<float> (imgSize) * 0.5f;
    const float cy = static_cast<float> (imgSize) * 0.5f;
    const float R  = static_cast<float> (d * scale) * 0.5f;
    const float capRatio = (style == StudioKnobStyle::EqInnerBrass) ? 0.78f
                         : ((style == StudioKnobStyle::CompGraphite) ? 0.73f : 0.70f);
    const float capR = R * capRatio;

    // Paleta diferenciada por zona de consola (v2.13.1: Bronce liso, Grafito estriado en Comp, Cobre estriado en Chambers)
    juce::Colour skirtTop (0xff3c332c), skirtBot (0xff0d0a08), outerRim (0xff7a6448), innerRim (0xffd9ab62);
    float rTint = 238.0f, gTint = 184.0f, bTint = 108.0f;
    float baseLum = 0.56f, specAmp = 0.28f;
    bool drawKnurling = false;

    if (style == StudioKnobStyle::CompGraphite)
    {
        skirtTop = juce::Colour (0xff43484e);
        skirtBot = juce::Colour (0xff121518);
        outerRim = juce::Colour (0xff8a929c);
        innerRim = juce::Colour (0xffb8c0c8);
        rTint = 164.0f; gTint = 172.0f; bTint = 182.0f;
        baseLum = 0.44f; specAmp = 0.26f;
        drawKnurling = true;
    }
    else if (style == StudioKnobStyle::ChamberCopper)
    {
        skirtTop = juce::Colour (0xff4f2b1e);
        skirtBot = juce::Colour (0xff160b07);
        outerRim = juce::Colour (0xffb8704a);
        innerRim = juce::Colour (0xffe59b6d);
        rTint = 242.0f; gTint = 148.0f; bTint = 104.0f;
        baseLum = 0.54f; specAmp = 0.30f;
        drawKnurling = true;
    }
    else if (style == StudioKnobStyle::EqInnerBrass)
    {
        skirtTop = juce::Colour (0xff4a3d2e);
        skirtBot = juce::Colour (0xff17120c);
        outerRim = juce::Colour (0xffa8895c);
        innerRim = juce::Colour (0xffe6bf78);
        rTint = 232.0f; gTint = 192.0f; bTint = 132.0f;
        baseLum = 0.54f; specAmp = 0.26f;
    }

    {
        juce::Graphics g (img);
        for (int s = 3; s >= 1; --s)
        {
            const float spread = static_cast<float> (s) * 2.2f;
            const float alpha  = 0.18f * static_cast<float> (4 - s);
            g.setColour (juce::Colours::black.withAlpha (alpha));
            g.fillEllipse (cx - R + 1.2f, cy - R + 3.4f * scale + spread * 0.35f,
                           R * 2.0f + spread * 0.25f, R * 2.0f + spread * 0.25f);
        }

        juce::ColourGradient skirt (skirtTop, cx - R * 0.55f, cy - R * 0.55f,
                                    skirtBot, cx + R * 0.65f, cy + R * 0.65f, true);
        g.setGradientFill (skirt);
        g.fillEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);

        // Estriado radial sutil de hardware en perillas Grafito (Comp) y Cobre (Chambers)
        if (drawKnurling)
        {
            constexpr int numFlutes = 28;
            for (int f = 0; f < numFlutes; ++f)
            {
                const float ang = static_cast<float> (f) * (juce::MathConstants<float>::twoPi / static_cast<float> (numFlutes));
                const float cs = std::cos (ang), sn = std::sin (ang);
                const bool brightSide = (std::cos (ang + 2.35f) > 0.0f);
                g.setColour (brightSide ? juce::Colours::white.withAlpha (0.14f) : juce::Colours::black.withAlpha (0.34f));
                g.drawLine (cx + cs * (capR + 1.0f), cy + sn * (capR + 1.0f),
                            cx + cs * (R - 1.5f),    cy + sn * (R - 1.5f), 1.6f);
            }
        }

        g.setColour (outerRim.withAlpha (0.70f));
        g.drawEllipse (cx - R + 1.0f, cy - R + 1.0f, R * 2.0f - 2.0f, R * 2.0f - 2.0f, 1.5f);
    }

    // Tapa central metalica torneada con reflejo anisotropico conico real + micro-surcos
    {
        juce::Image::BitmapData bm (img, juce::Image::BitmapData::readWrite);
        const int x0 = std::max (0, static_cast<int> (std::floor (cx - capR - 2.0f)));
        const int x1 = std::min (imgSize - 1, static_cast<int> (std::ceil  (cx + capR + 2.0f)));
        const int y0 = std::max (0, static_cast<int> (std::floor (cy - capR - 2.0f)));
        const int y1 = std::min (imgSize - 1, static_cast<int> (std::ceil  (cy + capR + 2.0f)));

        for (int py = y0; py <= y1; ++py)
        {
            const float dy = static_cast<float> (py) - cy;
            for (int px = x0; px <= x1; ++px)
            {
                const float dx = static_cast<float> (px) - cx;
                const float dist = std::hypot (dx, dy);
                if (dist > capR + 1.0f) continue;

                const float ang = std::atan2 (dy, dx);
                const float c2 = std::cos (2.0f * (ang + 0.68f));
                const float c1 = std::cos (ang + 2.35f);
                const float rNorm = std::clamp (dist / capR, 0.0f, 1.0f);
                const float rings = 0.032f * std::sin (dist * 1.45f);

                float lum = baseLum + specAmp * c2 + 0.10f * c1 + rings;
                if (rNorm > 0.88f)
                    lum += (rNorm - 0.88f) * 1.25f * (0.4f + 0.6f * std::max (0.0f, c1));

                lum = std::clamp (lum, 0.16f, 0.96f);

                const auto rCol = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (lum * rTint)), 0, 255));
                const auto gCol = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (lum * gTint)), 0, 255));
                const auto bCol = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (lum * bTint)), 0, 255));

                if (dist <= capR - 0.6f)
                {
                    bm.setPixelColour (px, py, juce::Colour::fromRGBA (rCol, gCol, bCol, 255));
                }
                else
                {
                    const float edgeAlpha = std::clamp (capR + 0.6f - dist, 0.0f, 1.0f);
                    const auto existing = bm.getPixelColour (px, py);
                    const auto blended = existing.interpolatedWith (juce::Colour::fromRGBA (rCol, gCol, bCol, 255), edgeAlpha);
                    bm.setPixelColour (px, py, blended);
                }
            }
        }
    }

    {
        juce::Graphics g (img);
        g.setColour (innerRim.withAlpha (0.72f));
        g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.5f);
    }

    auto res = knobCapCache.emplace (key, std::move (img));
    return res.first->second;
}

const juce::Image& SharedStudioAssets::getOrCreateVuFaceplate (int width, int height, bool showGR)
{
    const int w = std::max (16, width);
    const int h = std::max (16, height);

    juce::Image& target = showGR ? vuFaceGr : vuFaceOut;
    int& cachedW = showGR ? vuGrW : vuOutW;
    int& cachedH = showGR ? vuGrH : vuOutH;

    if (target.isValid() && cachedW == w && cachedH == h)
        return target;

    constexpr int retinaScale = 2;
    target = juce::Image (juce::Image::RGB, w * retinaScale, h * retinaScale, true);
    juce::Graphics g (target);
    g.addTransform (juce::AffineTransform::scale (static_cast<float> (retinaScale)));

    auto outer = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (w), static_cast<float> (h));
    g.fillAll (juce::Colour (0xff120d0a));

    // Placa metalica atornillada de consola 70s
    auto plate = outer.reduced (1.0f);
    juce::ColourGradient plateGrad (juce::Colour (0xff3a2f25), plate.getTopLeft(),
                                    juce::Colour (0xff1c1611), plate.getBottomLeft(), false);
    g.setGradientFill (plateGrad);
    g.fillRoundedRectangle (plate, 5.0f);
    g.setColour (juce::Colour (0xff8a6f4c).withAlpha (0.85f));
    g.drawRoundedRectangle (plate, 5.0f, 1.2f);
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.drawHorizontalLine (static_cast<int> (plate.getY() + 1.5f), plate.getX() + 4.0f, plate.getRight() - 4.0f);

    // 4 tornillitos discretos en el marco estrecho del VU ancho
    auto drawVuScrew = [&] (float sx, float sy, float ang)
    {
        g.setColour (juce::Colours::black.withAlpha (0.48f));
        g.fillEllipse (sx - 2.3f, sy - 1.9f, 4.8f, 4.8f);
        juce::ColourGradient sg (juce::Colour (0xffaa8e62), sx - 1.0f, sy - 1.0f,
                                 juce::Colour (0xff44331f), sx + 1.6f, sy + 1.6f, true);
        g.setGradientFill (sg);
        g.fillEllipse (sx - 2.1f, sy - 2.1f, 4.2f, 4.2f);
        const float dx = std::cos (ang) * 1.5f, dy = std::sin (ang) * 1.5f;
        g.setColour (juce::Colour (0xff1a120a));
        g.drawLine (sx - dx, sy - dy, sx + dx, sy + dy, 0.85f);
    };
    drawVuScrew (plate.getX() + 6.0f,     plate.getY() + 7.0f,      0.45f);
    drawVuScrew (plate.getRight() - 6.0f, plate.getY() + 7.0f,     -0.65f);
    drawVuScrew (plate.getX() + 6.0f,     plate.getBottom() - 7.0f,-0.35f);
    drawVuScrew (plate.getRight() - 6.0f, plate.getBottom() - 7.0f, 0.85f);

    // Bisel oscuro rectangular ancho empotrado
    auto bezel = plate.reduced (11.5f, 3.0f);
    g.setColour (juce::Colour (0xff0b0806));
    g.fillRoundedRectangle (bezel, 6.0f);
    g.setColour (juce::Colour (0xff8a704e).withAlpha (0.78f));
    g.drawRoundedRectangle (bezel, 6.0f, 1.15f);

    auto glass = bezel.reduced (2.5f);
    juce::Path glassClip;
    glassClip.addRoundedRectangle (glass, 4.0f);
    g.saveState();
    g.reduceClipRegion (glassClip);

    // Lampara incandescente ambar calida tipo VU de consola 70s
    juce::ColourGradient lamp (juce::Colour (0xffffefc0), glass.getCentreX(), glass.getBottom() + 2.0f,
                               juce::Colour (0xffb98230), glass.getCentreX(), glass.getY() - 8.0f, true);
    g.setGradientFill (lamp);
    g.fillRect (glass);

    // Sombra interior superior del bisel sobre el vidrio
    juce::ColourGradient innerSh (juce::Colours::black.withAlpha (0.36f), glass.getCentreX(), glass.getY(),
                                  juce::Colours::transparentBlack, glass.getCentreX(), glass.getY() + 10.0f, false);
    g.setGradientFill (innerSh);
    g.fillRect (glass);

    // Escala curva ancha y legible (~180 px de ancho dentro del vidrio de 282 px!)
    const float pivotX = glass.getCentreX();
    const float pivotY = glass.getBottom() + 184.0f;
    const float arcR   = 210.0f;
    const float lblR   = 221.0f;
    constexpr float maxA = 0.44f;

    juce::Path scaleArc;
    scaleArc.addCentredArc (pivotX, pivotY, arcR, arcR, 0.0f, -maxA, 0.25f, true);
    g.setColour (juce::Colour (0xff26190a));
    g.strokePath (scaleArc, juce::PathStrokeType (1.35f));

    juce::Path redArc;
    redArc.addCentredArc (pivotX, pivotY, arcR, arcR, 0.0f, 0.25f, maxA, true);
    g.setColour (juce::Colour (0xffb82318));
    g.strokePath (redArc, juce::PathStrokeType (2.4f));

    struct VuMark { float norm; const char* lbl; bool red; };
    static constexpr std::array<VuMark, 7> marks {{
        { 0.02f, "-20", false },
        { 0.22f, "-10", false },
        { 0.38f, "-7",  false },
        { 0.52f, "-5",  false },
        { 0.66f, "-3",  false },
        { 0.80f, "0",   false },
        { 0.98f, "+3",  true  }
    }};
    g.setFont (juce::Font (juce::FontOptions (8.4f).withStyle ("Bold")));
    for (const auto& m : marks)
    {
        const float a  = juce::jmap (m.norm, 0.0f, 1.0f, -maxA, maxA);
        const float sn = std::sin (a), cs = -std::cos (a);
        g.setColour (m.red ? juce::Colour (0xffb82318) : juce::Colour (0xff26190a));
        g.drawLine (pivotX + sn * (arcR - 4.5f), pivotY + cs * (arcR - 4.5f),
                    pivotX + sn * (arcR + 3.0f), pivotY + cs * (arcR + 3.0f), m.red ? 1.4f : 1.05f);
        const float lx = pivotX + sn * lblR;
        const float ly = pivotY + cs * lblR;
        g.drawText (m.lbl, juce::Rectangle<float> (lx - 13.0f, ly - 5.0f, 26.0f, 10.0f), juce::Justification::centred);
    }

    g.setColour (juce::Colour (0xff2b1c0b));
    g.setFont (juce::Font (juce::FontOptions (9.2f).withStyle ("Bold")));
    g.drawText (showGR ? "GR  dB" : "VU  OUT",
                juce::Rectangle<float> (glass.getCentreX() - 40.0f, glass.getBottom() - 14.0f, 80.0f, 12.0f),
                juce::Justification::centred);

    // Reflejo sutil superior de vidrio
    juce::Path gloss;
    gloss.addEllipse (glass.getX() - 14.0f, glass.getY() - 14.0f, glass.getWidth() + 28.0f, 21.0f);
    g.setColour (juce::Colours::white.withAlpha (0.12f));
    g.fillPath (gloss);

    g.restoreState();

    cachedW = w;
    cachedH = h;
    return target;
}

const juce::Image& SharedStudioAssets::getOrCreateEditorBg (int width, int height, EditorViewMode viewMode)
{
    const int w = std::max (1, width);
    const int h = std::max (1, height);

    juce::Image& target = (viewMode == EditorViewMode::Rack)   ? bgRack
                        : (viewMode == EditorViewMode::Stage)  ? bgExpanded
                                                               : bgNormal;
    int& cachedW = (viewMode == EditorViewMode::Rack)  ? bgRackW
                 : (viewMode == EditorViewMode::Stage) ? bgExpW
                                                       : bgNormW;
    int& cachedH = (viewMode == EditorViewMode::Rack)  ? bgRackH
                 : (viewMode == EditorViewMode::Stage) ? bgExpH
                                                       : bgNormH;

    if (target.isValid() && cachedW == w && cachedH == h)
        return target;

    constexpr int retinaScale = 2;
    target = juce::Image (juce::Image::RGB, w * retinaScale, h * retinaScale, true);
    juce::Graphics g (target);
    g.addTransform (juce::AffineTransform::scale (static_cast<float> (retinaScale)));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    juce::Rectangle<int> bounds (0, 0, w, h);

    if (auto chassisImg = loadChassisTemp(); chassisImg.isValid())
    {
        g.drawImage (chassisImg, bounds.toFloat(), juce::RectanglePlacement::fillDestination);
        g.setColour (juce::Colour (0xff140f0b).withAlpha (0.24f));
        g.fillRect (bounds);
    }
    else
    {
        juce::ColourGradient bg (juce::Colour (0xff2b221a), 0.0f, 0.0f,
                                 juce::Colour (0xff140f0c), 0.0f, static_cast<float> (h), false);
        g.setGradientFill (bg);
        g.fillRect (bounds);
    }

    auto drawWoodRail = [&] (juce::Rectangle<int> r)
    {
        juce::ColourGradient wood (juce::Colour (0xff5c361c), static_cast<float> (r.getX()), 0.0f,
                                   juce::Colour (0xff261308), static_cast<float> (r.getRight()), 0.0f, false);
        g.setGradientFill (wood);
        g.fillRect (r);
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        for (int x = r.getX() + 3; x < r.getRight(); x += 5)
            g.drawVerticalLine (x, 0.0f, static_cast<float> (h));
    };
    drawWoodRail (bounds.removeFromLeft (18));
    drawWoodRail (bounds.removeFromRight (18));

    auto header = bounds.removeFromTop (68);
    g.setColour (juce::Colour (0xff120e0b).withAlpha (0.88f));
    g.fillRect (header);
    g.setColour (juce::Colour (0xffe5a94c).withAlpha (0.5f));
    g.drawHorizontalLine (header.getBottom() - 1, static_cast<float> (header.getX()), static_cast<float> (header.getRight()));

    if (logoImage.isValid())
    {
        const float signW = 166.0f;
        const float signH = 40.0f;
        const juce::Rectangle<float> signRect (static_cast<float> (header.getX()) + 14.0f,
                                               static_cast<float> (header.getY()) + 14.0f,
                                               signW, signH);

        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (-0.045f, signRect.getCentreX(), signRect.getCentreY()));

        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (signRect.translated (2.0f, 3.0f), 5.0f);

        juce::Path signClip;
        signClip.addRoundedRectangle (signRect, 5.0f);
        g.reduceClipRegion (signClip);
        g.drawImage (logoImage, signRect, juce::RectanglePlacement::fillDestination);

        g.setColour (juce::Colour (0xffe5a94c).withAlpha (0.45f));
        g.drawRoundedRectangle (signRect, 5.0f, 1.0f);
        g.restoreState();

        if (neonTitleImg.isValid())
        {
            const juce::Rectangle<float> neonRect (static_cast<float> (header.getX()) + 186.0f,
                                                   static_cast<float> (header.getY()) + 13.0f,
                                                   156.0f, 40.0f);
            g.drawImage (neonTitleImg, neonRect,
                         juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid | juce::RectanglePlacement::onlyReduceInSize);
        }
        else
        {
            g.setColour (juce::Colour (0xfff6ead4));
            g.setFont (juce::Font (juce::FontOptions (22.0f).withStyle ("Bold")));
            g.drawText ("STUDIOS",
                        juce::Rectangle<int> (header.getX() + 190, header.getY() + 19, 160, 30),
                        juce::Justification::centredLeft);
        }
    }
    else
    {
        g.setColour (juce::Colour (0xfff6ead4));
        g.setFont (juce::Font (juce::FontOptions (22.0f).withStyle ("Bold")));
        g.drawText ("SHANGRILA STUDIOS", header.reduced (14, 18), juce::Justification::centredLeft);
    }

    auto presetBar = bounds.removeFromTop (32);
    g.setColour (juce::Colour (0xff18120e).withAlpha (0.88f));
    g.fillRect (presetBar);
    g.setColour (juce::Colour (0xff5c4935).withAlpha (0.7f));
    g.drawHorizontalLine (presetBar.getBottom() - 1, static_cast<float> (presetBar.getX()), static_cast<float> (presetBar.getRight()));

    auto drawScrew = [&] (float cx, float cy, float ang)
    {
        g.setColour (juce::Colours::black.withAlpha (0.46f));
        g.fillEllipse (cx - 2.4f, cy - 2.0f, 5.0f, 5.0f);
        juce::ColourGradient sg (juce::Colour (0xffb09367), cx - 1.0f, cy - 1.0f,
                                 juce::Colour (0xff453420), cx + 1.6f, cy + 1.6f, true);
        g.setGradientFill (sg);
        g.fillEllipse (cx - 2.2f, cy - 2.2f, 4.4f, 4.4f);
        const float dx = std::cos (ang) * 1.5f, dy = std::sin (ang) * 1.5f;
        g.setColour (juce::Colour (0xff140d07));
        g.drawLine (cx - dx, cy - dy, cx + dx, cy + dy, 0.85f);
    };

    auto drawPanel = [&] (juce::Rectangle<int> r, const juce::String& title, bool drawHeaderRule = false)
    {
        auto rf = r.toFloat();
        // Sombra suave exterior
        g.setColour (juce::Colours::black.withAlpha (0.34f));
        g.fillRoundedRectangle (rf.translated (0.0f, 2.0f), 6.5f);

        // Panel cafe espresso ahumado traslucido (~68%) para que la madera del chasis converse con toda la consola!
        juce::ColourGradient pGrad (juce::Colour (0xff1c1510).withAlpha (0.68f), rf.getTopLeft(),
                                    juce::Colour (0xff120d0a).withAlpha (0.72f), rf.getBottomLeft(), false);
        g.setGradientFill (pGrad);
        g.fillRoundedRectangle (rf, 6.0f);

        // Borde bronce envejecido fino y elegante + brillo superior sutil
        g.setColour (juce::Colour (0xff8c7250).withAlpha (0.74f));
        g.drawRoundedRectangle (rf, 6.0f, 1.05f);
        g.setColour (juce::Colour (0xffffe8c4).withAlpha (0.10f));
        g.drawHorizontalLine (static_cast<int> (rf.getY() + 1.2f), rf.getX() + 6.0f, rf.getRight() - 6.0f);

        // 4 tornillos pequenos y discretos en las esquinas
        const float seed = static_cast<float> ((r.getX() * 13 + r.getY() * 7) % 10) * 0.27f;
        drawScrew (rf.getX() + 7.5f,     rf.getY() + 8.0f,      0.40f + seed);
        drawScrew (rf.getRight() - 7.5f, rf.getY() + 8.0f,     -0.55f + seed);
        drawScrew (rf.getX() + 7.5f,     rf.getBottom() - 7.5f,-0.25f + seed);
        drawScrew (rf.getRight() - 7.5f, rf.getBottom() - 7.5f, 0.78f + seed);

        // Titulo en dorado champana suave (serigrafia elegante, sin amarillo estridente)
        g.setColour (juce::Colour (0xffd8ba84));
        g.setFont (juce::Font (juce::FontOptions (9.8f).withStyle ("Bold")));
        g.drawText (title, r.reduced (17, 5).removeFromTop (16), juce::Justification::centredLeft);

        if (drawHeaderRule)
        {
            g.setColour (juce::Colour (0xff8c7250).withAlpha (0.28f));
            g.drawHorizontalLine (r.getY() + 24, rf.getX() + 14.0f, rf.getRight() - 14.0f);
        }
    };

    auto drawFanCapsule = [&] (juce::Rectangle<float> box)
    {
        g.setColour (juce::Colour (0xff100c09).withAlpha (0.86f));
        g.fillRoundedRectangle (box, 5.0f);
        g.setColour (juce::Colour (0xff8c7250).withAlpha (0.72f));
        g.drawRoundedRectangle (box, 5.0f, 1.0f);
    };

    if (viewMode == EditorViewMode::Rack)
    {
        // Modo Rack Boutique limpio (1260x470): EQ amplio al centro + 2 perillas verticales por bloque!
        drawPanel ({ 24,   108, 176, 350 }, "PREAMP",                   true);
        drawPanel ({ 210,  108, 486, 350 }, "ANALOG CONSOLE EQ (MAIN)", true);
        drawPanel ({ 706,  108, 190, 350 }, "COMPRESSOR",               true);
        drawPanel ({ 906,  108, 190, 350 }, "ECHO CHAMBERS",            true);
        drawPanel ({ 1106, 108, 130, 350 }, "MASTER",                   true);
    }
    else if (viewMode == EditorViewMode::Stage)
    {
        drawPanel ({ 24, 108, 1212, 668 }, "LIVE ROOM 3D STAGE", false);
        drawFanCapsule ({ 714.0f, 110.0f, 206.0f, 26.0f });
    }
    else
    {
        drawPanel ({ 24,   108, 256, 450 }, "VOCAL MIC MOD & SOURCE",   false);
        drawPanel ({ 292,  108, 656, 450 }, "LIVE ROOM 3D STAGE",       false);
        drawPanel ({ 960,  108, 276, 450 }, "ECHO CHAMBERS & IR",       false);
        drawPanel ({ 24,   568, 576, 208 }, "ANALOG CONSOLE EQ",        false);
        drawPanel ({ 612,  568, 476, 208 }, "OUTBOARD & PARALLEL COMP", false);
        drawPanel ({ 1100, 568, 136, 208 }, "MASTER",                   false);

        drawFanCapsule ({ 428.0f, 110.0f, 206.0f, 26.0f });

        g.setColour (juce::Colour (0xff786044).withAlpha (0.42f));
        g.drawHorizontalLine (286, 36.0f, 268.0f);
        g.drawHorizontalLine (394, 36.0f, 268.0f);
        g.drawVerticalLine   (916, 598.0f, 766.0f);
    }

    cachedW = w;
    cachedH = h;
    return target;
}

const juce::Image& SharedStudioAssets::getOrCreateStageRoomBg (int roomIdx, int wallsLive, int width, int height)
{
    const int rIdx = std::clamp (roomIdx, 0, 2);
    const int w = std::max (1, width);
    const int h = std::max (1, height);

    size_t visualIdx = 0;
    if (rIdx == 1)      visualIdx = 1;
    else if (rIdx == 2) visualIdx = (wallsLive != 0) ? 3 : 2;

    // 0..3 = vista normal, 4..7 = vista expandida (evita thrashing si coexisten 2 ventanas)
    const size_t slot = visualIdx + (w > 900 ? 4u : 0u);

    if (stageRoomCache[slot].isValid() && stageRoomW[slot] == w && stageRoomH[slot] == h)
        return stageRoomCache[slot];

    juce::Image activeRoom;
    if (rIdx == 2)
    {
        if (wallsLive != 0)
        {
            activeRoom = loadRoomRawTemp (3);
            if (! activeRoom.isValid()) activeRoom = loadRoomRawTemp (2);
        }
        else
        {
            activeRoom = loadRoomRawTemp (2);
            if (! activeRoom.isValid()) activeRoom = loadRoomRawTemp (3);
        }
    }
    else if (rIdx == 1)
    {
        activeRoom = loadRoomRawTemp (1);
        if (! activeRoom.isValid()) activeRoom = loadRoomRawTemp (0);
    }
    else
    {
        activeRoom = loadRoomRawTemp (0);
        if (! activeRoom.isValid()) activeRoom = loadRoomRawTemp (1);
    }

    if (activeRoom.isValid())
    {
        constexpr int retinaScale = 2;
        stageRoomCache[slot] = juce::Image (juce::Image::RGB, w * retinaScale, h * retinaScale, false);
        juce::Graphics bgG (stageRoomCache[slot]);
        bgG.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        bgG.drawImage (activeRoom,
                       juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (w * retinaScale), static_cast<float> (h * retinaScale)),
                       juce::RectanglePlacement::fillDestination);
    }
    else
    {
        stageRoomCache[slot] = {};
    }

    stageRoomW[slot] = w;
    stageRoomH[slot] = h;
    return stageRoomCache[slot];
}

//==============================================================================
// RusticStudioLookAndFeel (Perillas compartidas en RAM via SharedStudioAssets)
//==============================================================================
RusticStudioLookAndFeel::RusticStudioLookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1a1511));
    setColour (juce::ComboBox::textColourId, juce::Colour (0xfff2e6d0));
    setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff6b563c));
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1b1612));
    setColour (juce::PopupMenu::textColourId, juce::Colour (0xfff2e6d0));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xffd69d46));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colour (0xff14100d));
    setColour (juce::TextButton::textColourOffId, juce::Colour (0xfff2e6d0));
    setColour (juce::TextButton::textColourOnId, juce::Colour (0xff14100d));
}

void RusticStudioLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                                float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                                juce::Slider& slider)
{
    const auto style = static_cast<StudioKnobStyle> (
        static_cast<int> (slider.getProperties().getWithDefault ("knobStyle", 0)));

    auto bounds = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                          static_cast<float> (width), static_cast<float> (height)).reduced (7.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    const juce::Colour litCol = (style == StudioKnobStyle::CompGraphite)  ? juce::Colour (0xffc8d2dc)
                              : (style == StudioKnobStyle::ChamberCopper) ? juce::Colour (0xffe89c68)
                                                                          : juce::Colour (0xffe5b05c);
    const juce::Colour dimCol = (style == StudioKnobStyle::CompGraphite)  ? juce::Colour (0xff4d545c)
                              : (style == StudioKnobStyle::ChamberCopper) ? juce::Colour (0xff664332)
                                                                          : juce::Colour (0xff594a3a);

    constexpr int numTicks = 11;
    const float tickR = radius + 4.2f;
    for (int i = 0; i < numTicks; ++i)
    {
        const float frac = static_cast<float> (i) / static_cast<float> (numTicks - 1);
        const float a = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle);
        const float tx = cx + std::sin (a) * tickR;
        const float ty = cy - std::cos (a) * tickR;
        const bool lit = frac <= sliderPos + 0.01f;
        const float dotR = (i == 0 || i == 5 || i == 10) ? 1.55f : 1.15f;
        g.setColour (lit ? litCol : dimCol);
        g.fillEllipse (tx - dotR, ty - dotR, dotR * 2.0f, dotR * 2.0f);
    }

    const int diamInt = std::max (16, static_cast<int> (std::round (radius * 2.0f)));
    const auto& capImg = assets->getOrCreateKnobCapCache (diamInt, style);
    const float drawSize = static_cast<float> (diamInt) + 12.0f;
    g.drawImage (capImg,
                 juce::Rectangle<float> (cx - drawSize * 0.5f, cy - drawSize * 0.5f, drawSize, drawSize),
                 juce::RectanglePlacement::stretchToFit);

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -radius * 0.86f, 3.0f, radius * 0.48f, 1.3f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (style == StudioKnobStyle::CompGraphite ? juce::Colour (0xff121519) : juce::Colour (0xff1a130c));
    g.fillPath (pointer);

    juce::Path tip;
    tip.addRoundedRectangle (-0.75f, -radius * 0.83f, 1.5f, radius * 0.30f, 0.7f);
    tip.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (style == StudioKnobStyle::CompGraphite ? juce::Colour (0xfff2f6fa)
               : (style == StudioKnobStyle::ChamberCopper ? juce::Colour (0xffffebd6) : juce::Colour (0xfffdf3df)));
    g.fillPath (tip);
}

void RusticStudioLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                            int, int, int, int, juce::ComboBox&)
{
    auto area = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);
    g.setColour (juce::Colour (0xff18130f));
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (juce::Colour (0xff6b573e));
    g.drawRoundedRectangle (area, 4.0f, 1.0f);

    juce::Path arrow;
    const float ax = static_cast<float> (width) - 13.0f;
    const float ay = static_cast<float> (height) * 0.5f - 2.0f;
    arrow.addTriangle (ax, ay, ax + 7.0f, ay, ax + 3.5f, ay + 4.5f);
    g.setColour (juce::Colour (0xffe5a94c));
    g.fillPath (arrow);
}

void RusticStudioLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                    const juce::Colour&, bool isHighlighted, bool isDown)
{
    auto area = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool toggled = button.getToggleState();
    const bool isKeycap = static_cast<bool> (button.getProperties().getWithDefault ("consoleKeycap", false));

    if (isKeycap)
    {
        juce::ColourGradient kg (toggled ? juce::Colour (0xff332619) : (isHighlighted ? juce::Colour (0xff2b221a) : juce::Colour (0xff191410)),
                                 area.getTopLeft(),
                                 toggled ? juce::Colour (0xff1e160e) : juce::Colour (0xff110d0a),
                                 area.getBottomLeft(), false);
        g.setGradientFill (kg);
        g.fillRoundedRectangle (area, 3.5f);
        g.setColour (toggled ? juce::Colour (0xffe8b058) : juce::Colour (0xff63503b));
        g.drawRoundedRectangle (area, 3.5f, toggled ? 1.3f : 0.9f);
        if (toggled)
        {
            g.setColour (juce::Colour (0xffffc966));
            g.fillRoundedRectangle (area.getX() + 5.0f, area.getY() + 1.5f, area.getWidth() - 10.0f, 2.0f, 1.0f);
        }
        return;
    }

    g.setColour (isDown || toggled ? juce::Colour (0xffd69d46)
                                   : (isHighlighted ? juce::Colour (0xff3c3024) : juce::Colour (0xff231c16)));
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (juce::Colour (0xffc99546));
    g.drawRoundedRectangle (area, 4.0f, 1.1f);
}

void RusticStudioLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                                bool isHighlighted, bool)
{
    auto area = button.getLocalBounds().toFloat().reduced (0.5f);
    const bool isOn = button.getToggleState();

    // Boton boutique limpio de un solo LED ambar (sin doble switch recargado)
    juce::ColourGradient bg (isOn ? juce::Colour (0xff2e2216) : (isHighlighted ? juce::Colour (0xff261e17) : juce::Colour (0xff17120e)),
                             area.getTopLeft(),
                             isOn ? juce::Colour (0xff1e160e) : juce::Colour (0xff110d0a),
                             area.getBottomLeft(), false);
    g.setGradientFill (bg);
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (isOn ? juce::Colour (0xffcfa05a) : juce::Colour (0xff564636));
    g.drawRoundedRectangle (area, 4.0f, isOn ? 1.2f : 0.95f);

    const float ledR = 3.5f;
    const float ledX = area.getX() + 9.0f;
    const float ledY = area.getCentreY();
    if (isOn)
    {
        g.setColour (juce::Colour (0xffffb84d).withAlpha (0.36f));
        g.fillEllipse (ledX - ledR * 1.9f, ledY - ledR * 1.9f, ledR * 3.8f, ledR * 3.8f);
        g.setColour (juce::Colour (0xffffcc68));
    }
    else
    {
        g.setColour (juce::Colour (0xff3c3228));
    }
    g.fillEllipse (ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

    g.setColour (isOn ? juce::Colour (0xfff6ecda) : juce::Colour (0xffa89986));
    g.setFont (juce::Font (juce::FontOptions (8.9f).withStyle ("Bold")));
    g.drawText (button.getButtonText(),
                area.withTrimmedLeft (16.0f).reduced (2.0f, 0.0f),
                juce::Justification::centredLeft, true);
}

//==============================================================================
// AnalogHpfKnob (Hardware HPF con serigrafia de frecuencias y peso tactil 420px)
//==============================================================================
void StudioEqSlotButton::paintButton (juce::Graphics& g, bool isOver, bool)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (selected ? juce::Colour (0xff2b2016) : (isOver ? juce::Colour (0xff231a13) : juce::Colour (0xff15100c)));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (selected ? accent : juce::Colour (0xff594633));
    g.drawRoundedRectangle (r, 4.0f, selected ? 1.4f : 0.9f);

    const float ledR = 2.7f;
    const float ledX = r.getX() + 7.0f;
    const float ledY = r.getCentreY();
    if (moduleActive)
    {
        g.setColour (accent.withAlpha (0.42f));
        g.fillEllipse (ledX - ledR * 1.9f, ledY - ledR * 1.9f, ledR * 3.8f, ledR * 3.8f);
        g.setColour (accent.brighter (0.3f));
    }
    else
    {
        g.setColour (juce::Colour (0xff423426));
    }
    g.fillEllipse (ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

    g.setColour (selected ? juce::Colour (0xfffff3d9) : juce::Colour (0xffbba78c));
    g.setFont (juce::Font (juce::FontOptions (8.2f).withStyle ("Bold")));
    g.drawText (getName(), r.withTrimmedLeft (11.5f), juce::Justification::centred);
}

AnalogHpfKnob::AnalogHpfKnob (juce::AudioProcessorValueTreeState& apvtsRef)
{
    rebindParameter (apvtsRef, "eqHpf");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void AnalogHpfKnob::rebindParameter (juce::AudioProcessorValueTreeState& apvtsRef, const juce::String& paramId)
{
    hpfAtt.reset();
    if (auto* p = apvtsRef.getParameter (paramId))
    {
        hpfAtt = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v)
        {
            currentHz = std::clamp (v, 20.0f, 300.0f);
            repaint();
        });
        hpfAtt->sendInitialUpdate();
    }
}

float AnalogHpfKnob::valueToAngle (float hz) const noexcept
{
    constexpr float startA = -2.3561945f; // -135 deg
    constexpr float endA   =  2.3561945f; // +135 deg
    const float norm = std::clamp ((hz - 20.0f) / 280.0f, 0.0f, 1.0f);
    return startA + norm * (endA - startA);
}

void AnalogHpfKnob::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xffeae0ce));
    g.setFont (juce::Font (juce::FontOptions (9.1f).withStyle ("Bold")));
    g.drawText ("HPF", b.removeFromTop (14.0f), juce::Justification::centred);

    auto readoutArea = b.removeFromBottom (18.0f);
    const float cx = b.getCentreX();
    const float cy = b.getCentreY() + 2.0f;
    const bool medium  = (getWidth() < 126);
    const bool compact = (getWidth() < 105);
    const float outerR = compact ? 19.5f : (medium ? 28.0f : 32.0f);

    // Serigrafia analogica grabada directo sobre el chasis
    struct Mark { float hz; const char* lbl; };
    static constexpr std::array<Mark, 5> marks {{
        { 20.0f,  "OFF" },
        { 55.0f,  "55"  },
        { 110.0f, "110" },
        { 200.0f, "200" },
        { 300.0f, "300" }
    }};

    g.setFont (juce::Font (juce::FontOptions (compact ? 7.2f : 8.2f).withStyle ("Bold")));
    for (const auto& m : marks)
    {
        const float a = valueToAngle (m.hz);
        const float sn = std::sin (a), cs = -std::cos (a);
        const bool active = (std::abs (currentHz - m.hz) < 12.0f);

        const float dotOff = compact ? 4.5f : 6.5f;
        g.setColour (active ? juce::Colour (0xfff4c370) : juce::Colour (0xff9e8d74));
        g.fillEllipse (cx + sn * (outerR + dotOff) - 1.4f, cy + cs * (outerR + dotOff) - 1.4f, 2.8f, 2.8f);

        const float lblOff = compact ? 12.5f : (medium ? 16.0f : 18.5f);
        const float lx = std::clamp (cx + sn * (outerR + lblOff), 11.0f, static_cast<float> (getWidth()) - 11.0f);
        const float ly = cy + cs * (outerR + (compact ? 11.5f : 16.5f));
        g.setColour (active ? juce::Colour (0xfffaf0dc) : juce::Colour (0xffc9b89e));
        g.drawText (m.lbl, juce::Rectangle<float> (lx - 12.0f, ly - 5.5f, 24.0f, 11.0f), juce::Justification::centred);
    }

    // Aro exterior metalico oscuro tipo Neve
    g.setColour (juce::Colour (0xff120e0a).withAlpha (0.80f));
    g.fillEllipse (cx - outerR - 2.0f, cy - outerR + 1.5f, (outerR + 2.0f) * 2.0f, (outerR + 2.0f) * 2.0f);
    juce::ColourGradient bezel (juce::Colour (0xff4e453b), cx - outerR * 0.5f, cy - outerR * 0.5f,
                                juce::Colour (0xff1a1612), cx + outerR * 0.6f, cy + outerR * 0.6f, true);
    g.setGradientFill (bezel);
    g.fillEllipse (cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f);
    g.setColour (isHovered ? juce::Colour (0xffe8b866) : juce::Colour (0xff786855));
    g.drawEllipse (cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f, isHovered ? 1.4f : 1.0f);

    // Tapa central de bronce torneado 2x
    const int capDiam = compact ? 30 : (medium ? 44 : 50);
    const auto& capImg = assets->getOrCreateKnobCapCache (capDiam, StudioKnobStyle::EqInnerBrass);
    const float drawSz = static_cast<float> (capDiam) + 12.0f;
    g.drawImage (capImg, juce::Rectangle<float> (cx - drawSz * 0.5f, cy - drawSz * 0.5f, drawSz, drawSz),
                 juce::RectanglePlacement::stretchToFit);

    const float ang = valueToAngle (currentHz);
    juce::Path ptr;
    ptr.addRoundedRectangle (-1.5f, -outerR * 0.84f, 3.0f, outerR * 0.48f, 1.3f);
    ptr.applyTransform (juce::AffineTransform::rotation (ang).translated (cx, cy));
    g.setColour (juce::Colour (0xff1a130c));
    g.fillPath (ptr);

    juce::Path tip;
    tip.addRoundedRectangle (-0.75f, -outerR * 0.80f, 1.5f, outerR * 0.30f, 0.7f);
    tip.applyTransform (juce::AffineTransform::rotation (ang).translated (cx, cy));
    g.setColour (juce::Colour (0xfffdf3df));
    g.fillPath (tip);

    // Lectura limpia inferior
    g.setColour (juce::Colour (0xffe0d1b8));
    g.setFont (juce::Font (juce::FontOptions (9.4f).withStyle ("Bold")));
    const juce::String txt = (currentHz <= 21.5f) ? "OFF (20 Hz)" : (juce::String (static_cast<int> (std::round (currentHz))) + " Hz");
    g.drawText (txt, readoutArea, juce::Justification::centred);
}

void AnalogHpfKnob::mouseMove (const juce::MouseEvent&)
{
    if (! isHovered) { isHovered = true; repaint(); }
}

void AnalogHpfKnob::mouseExit (const juce::MouseEvent&)
{
    if (isHovered) { isHovered = false; repaint(); }
}

void AnalogHpfKnob::mouseDown (const juce::MouseEvent& e)
{
    if (! hpfAtt) return;
    isDragging = true;
    dragStartHz = currentHz;
    dragStartY = e.position.y;
    hpfAtt->beginGesture();
}

void AnalogHpfKnob::mouseDrag (const juce::MouseEvent& e)
{
    if (! isDragging || ! hpfAtt) return;
    const float sens = e.mods.isShiftDown() ? 900.0f : 420.0f; // Peso analogico firme
    const float deltaNorm = (dragStartY - e.position.y) / sens;
    const float nextHz = std::clamp (dragStartHz + deltaNorm * 280.0f, 20.0f, 300.0f);
    hpfAtt->setValueAsPartOfGesture (nextHz);
    if (onUserValueChanged) onUserValueChanged (nextHz);
}

void AnalogHpfKnob::mouseUp (const juce::MouseEvent&)
{
    if (isDragging && hpfAtt)
        hpfAtt->endGesture();
    isDragging = false;
}

void AnalogHpfKnob::mouseDoubleClick (const juce::MouseEvent&)
{
    if (hpfAtt)
    {
        hpfAtt->setValueAsCompleteGesture (20.0f);
        if (onUserValueChanged) onUserValueChanged (20.0f);
    }
}

void AnalogHpfKnob::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (! hpfAtt || std::abs (wheel.deltaY) < 1e-4f) return;
    const float step = (wheel.deltaY > 0.0f ? 6.0f : -6.0f);
    const float nextHz = std::clamp (currentHz + step, 20.0f, 300.0f);
    hpfAtt->setValueAsCompleteGesture (nextHz);
    if (onUserValueChanged) onUserValueChanged (nextHz);
}

//==============================================================================
// DualConcentricEqKnob (Neve 1073 Hardware Dual-Concentric: Gain + Stepped Freq)
//==============================================================================
DualConcentricEqKnob::DualConcentricEqKnob (juce::AudioProcessorValueTreeState& apvtsRef,
                                            const juce::String& titleText,
                                            const juce::String& unitText,
                                            const juce::String& gainParamId,
                                            const juce::String& freqParamId,
                                            const juce::StringArray& freqLabelsList)
    : title (titleText), unitLabel (unitText), freqLabels (freqLabelsList)
{
    rebindParameters (apvtsRef, gainParamId, freqParamId);
}

void DualConcentricEqKnob::rebindParameters (juce::AudioProcessorValueTreeState& apvtsRef,
                                             const juce::String& gainParamId,
                                             const juce::String& freqParamId)
{
    gainAtt.reset();
    freqAtt.reset();

    if (auto* gp = apvtsRef.getParameter (gainParamId))
    {
        gainAtt = std::make_unique<juce::ParameterAttachment> (*gp, [this] (float v)
        {
            gainDb = std::clamp (v, -12.0f, 12.0f);
            repaint();
        });
        gainAtt->sendInitialUpdate();
    }

    if (auto* fp = apvtsRef.getParameter (freqParamId))
    {
        freqAtt = std::make_unique<juce::ParameterAttachment> (*fp, [this] (float v)
        {
            const int maxIdx = std::max (0, freqLabels.size() - 1);
            freqIdx = std::clamp (static_cast<int> (std::round (v)), 0, maxIdx);
            repaint();
        });
        freqAtt->sendInitialUpdate();
    }
}

void DualConcentricEqKnob::setFreqLabels (const juce::StringArray& newLabels)
{
    if (freqLabels == newLabels) return;
    freqLabels = newLabels;
    const int maxIdx = std::max (0, freqLabels.size() - 1);
    freqIdx = std::clamp (freqIdx, 0, maxIdx);
    repaint();
}

juce::Point<float> DualConcentricEqKnob::getDialCentre() const noexcept
{
    auto b = getLocalBounds().toFloat();
    b.removeFromTop (14.0f);
    b.removeFromBottom (18.0f);
    return { b.getCentreX(), b.getCentreY() + 2.0f };
}

float DualConcentricEqKnob::getOuterRadius() const noexcept { return getWidth() < 105 ? 20.5f : (getWidth() < 126 ? 29.0f : 34.0f); }
float DualConcentricEqKnob::getInnerRadius() const noexcept { return getWidth() < 105 ? 13.0f : (getWidth() < 126 ? 18.5f : 21.5f); }

float DualConcentricEqKnob::freqIndexToAngle (int idx) const noexcept
{
    const int n = std::max (1, freqLabels.size());
    if (n == 1) return 0.0f;
    // Arco superior limpio (-125 deg .. +125 deg) para que los textos no se pisen abajo
    const float span = (n == 3) ? 1.85f : 2.18f;
    const float frac = static_cast<float> (std::clamp (idx, 0, n - 1)) / static_cast<float> (n - 1);
    return -span + frac * (2.0f * span);
}

int DualConcentricEqKnob::findClickedFreqLabel (juce::Point<float> pt) const noexcept
{
    const auto c = getDialCentre();
    const float outerR = getOuterRadius();
    for (int i = 0; i < freqLabels.size(); ++i)
    {
        const float a = freqIndexToAngle (i);
        const float lx = c.x + std::sin (a) * (outerR + 17.5f);
        const float ly = c.y - std::cos (a) * (outerR + 15.5f);
        if (juce::Rectangle<float> (lx - 18.0f, ly - 9.0f, 36.0f, 18.0f).contains (pt))
            return i;
    }
    return -1;
}

void DualConcentricEqKnob::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xffeae0ce));
    g.setFont (juce::Font (juce::FontOptions (9.1f).withStyle ("Bold")));
    g.drawText (title, b.removeFromTop (14.0f), juce::Justification::centred);

    auto readoutArea = b.removeFromBottom (18.0f);
    const auto c = getDialCentre();
    const float outerR = getOuterRadius();
    const float innerR = getInnerRadius();

    // 1. Marcas de frecuencia serigrafiadas directo sobre el chasis
    const bool compact = (getWidth() < 105);
    g.setFont (juce::Font (juce::FontOptions (compact ? 7.1f : 8.2f).withStyle ("Bold")));
    for (int i = 0; i < freqLabels.size(); ++i)
    {
        const float a = freqIndexToAngle (i);
        const float sn = std::sin (a), cs = -std::cos (a);
        const bool isSel = (i == freqIdx);

        const float dotOff = compact ? 4.2f : 6.0f;
        g.setColour (isSel ? juce::Colour (0xffffc966) : juce::Colour (0xff8a7a64));
        const float dotR = isSel ? (compact ? 1.7f : 2.1f) : 1.3f;
        g.fillEllipse (c.x + sn * (outerR + dotOff) - dotR, c.y + cs * (outerR + dotOff) - dotR, dotR * 2.0f, dotR * 2.0f);

        const bool medium = (getWidth() < 126);
        const float lx = std::clamp (c.x + sn * (outerR + (compact ? 12.5f : (medium ? 16.0f : 18.0f))), 13.0f, static_cast<float> (getWidth()) - 13.0f);
        const float ly = c.y + cs * (outerR + (compact ? 11.5f : (medium ? 14.5f : 15.5f)));
        g.setColour (isSel ? juce::Colour (0xfffff4dc) : juce::Colour (0xffc2b197));
        g.drawText (freqLabels[i], juce::Rectangle<float> (lx - 13.0f, ly - 5.5f, 26.0f, 11.0f), juce::Justification::centred);
    }

    // 2. Anillo exterior estriado (Selector de Frecuencia de pasos fijos estilo Neve 1073)
    g.setColour (juce::Colours::black.withAlpha (0.52f));
    g.fillEllipse (c.x - outerR + 1.0f, c.y - outerR + 3.0f, outerR * 2.0f, outerR * 2.0f);

    juce::ColourGradient outerGrad (juce::Colour (0xff564e44), c.x - outerR * 0.55f, c.y - outerR * 0.55f,
                                    juce::Colour (0xff1a1612), c.x + outerR * 0.65f, c.y + outerR * 0.65f, true);
    g.setGradientFill (outerGrad);
    g.fillEllipse (c.x - outerR, c.y - outerR, outerR * 2.0f, outerR * 2.0f);

    // Estriado metalico del anillo selector
    constexpr int numNotches = 24;
    for (int k = 0; k < numNotches; ++k)
    {
        const float a = static_cast<float> (k) * (juce::MathConstants<float>::twoPi / static_cast<float> (numNotches));
        const float cs = std::cos (a), sn = std::sin (a);
        g.setColour ((std::cos (a + 2.35f) > 0.0f) ? juce::Colours::white.withAlpha (0.14f) : juce::Colours::black.withAlpha (0.35f));
        g.drawLine (c.x + cs * (innerR + 2.0f), c.y + sn * (innerR + 2.0f),
                    c.x + cs * (outerR - 1.5f), c.y + sn * (outerR - 1.5f), 1.4f);
    }

    const bool outerLit = (hoverTarget == DragTarget::OuterFreq || dragTarget == DragTarget::OuterFreq);
    g.setColour (outerLit ? juce::Colour (0xffffc866) : juce::Colour (0xff8c785c));
    g.drawEllipse (c.x - outerR, c.y - outerR, outerR * 2.0f, outerR * 2.0f, outerLit ? 1.5f : 1.0f);

    // Aleta / flecha indicadora fisica del anillo de frecuencia
    const float freqAngle = freqIndexToAngle (freqIdx);
    juce::Path fin;
    fin.addRoundedRectangle (-2.8f, -outerR - 3.2f, 5.6f, 11.5f, 2.0f);
    fin.applyTransform (juce::AffineTransform::rotation (freqAngle).translated (c.x, c.y));
    g.setColour (juce::Colour (0xff2c241c));
    g.fillPath (fin);
    g.setColour (juce::Colour (0xffe8b866));
    g.strokePath (fin, juce::PathStrokeType (1.0f));

    juce::Path finLine;
    finLine.addRoundedRectangle (-0.75f, -outerR - 2.0f, 1.5f, 7.5f, 0.7f);
    finLine.applyTransform (juce::AffineTransform::rotation (freqAngle).translated (c.x, c.y));
    g.setColour (juce::Colour (0xfffff3d6));
    g.fillPath (finLine);

    // 3. Perilla interior de ganancia en bronce torneado 2x
    const int innerDiam = static_cast<int> (std::round (innerR * 2.0f));
    const auto& capImg = assets->getOrCreateKnobCapCache (innerDiam, StudioKnobStyle::EqInnerBrass);
    const float drawSz = static_cast<float> (innerDiam) + 12.0f;
    g.drawImage (capImg, juce::Rectangle<float> (c.x - drawSz * 0.5f, c.y - drawSz * 0.5f, drawSz, drawSz),
                 juce::RectanglePlacement::stretchToFit);

    const bool innerLit = (hoverTarget == DragTarget::InnerGain || dragTarget == DragTarget::InnerGain);
    if (innerLit)
    {
        g.setColour (juce::Colour (0xffffd685).withAlpha (0.85f));
        g.drawEllipse (c.x - innerR, c.y - innerR, innerR * 2.0f, innerR * 2.0f, 1.3f);
    }

    // Indicador de ganancia (-12..+12 dB -> -135 deg .. +135 deg)
    constexpr float gainStart = -2.3561945f;
    constexpr float gainEnd   =  2.3561945f;
    const float gainNorm  = std::clamp ((gainDb + 12.0f) / 24.0f, 0.0f, 1.0f);
    const float gainAngle = gainStart + gainNorm * (gainEnd - gainStart);

    juce::Path gPtr;
    gPtr.addRoundedRectangle (-1.4f, -innerR * 0.86f, 2.8f, innerR * 0.52f, 1.1f);
    gPtr.applyTransform (juce::AffineTransform::rotation (gainAngle).translated (c.x, c.y));
    g.setColour (juce::Colour (0xff1a130c));
    g.fillPath (gPtr);

    juce::Path gTip;
    gTip.addRoundedRectangle (-0.7f, -innerR * 0.82f, 1.4f, innerR * 0.34f, 0.6f);
    gTip.applyTransform (juce::AffineTransform::rotation (gainAngle).translated (c.x, c.y));
    g.setColour (std::abs (gainDb) < 0.05f ? juce::Colour (0xfffdf3df) : juce::Colour (0xffffd67a));
    g.fillPath (gTip);

    // 4. Lectura compacta inferior (adaptada a Studio y Rack)
    const juce::String signStr = (gainDb > 0.04f ? "+" : "");
    const juce::String freqTxt = (freqIdx >= 0 && freqIdx < freqLabels.size()) ? freqLabels[freqIdx] : "";
    const juce::String freqDisp = compact
        ? freqTxt
        : (freqTxt.contains ("k") ? (freqTxt.replace ("k", " kHz")) : (freqTxt + " " + unitLabel));
    const juce::String readout = compact
        ? (signStr + juce::String (gainDb, 1) + "dB | " + freqDisp)
        : (signStr + juce::String (gainDb, 1) + " dB  |  " + freqDisp);
    g.setColour (juce::Colour (0xffe0d1b8));
    g.setFont (juce::Font (juce::FontOptions (compact ? 8.0f : 8.8f).withStyle ("Bold")));
    g.drawText (readout, readoutArea, juce::Justification::centred);
}

void DualConcentricEqKnob::mouseMove (const juce::MouseEvent& e)
{
    const float d = e.position.getDistanceFrom (getDialCentre());
    DragTarget next = DragTarget::None;
    if (d <= getInnerRadius() + 1.5f)
        next = DragTarget::InnerGain;
    else if (d <= getOuterRadius() + 6.0f || findClickedFreqLabel (e.position) >= 0)
        next = DragTarget::OuterFreq;

    if (next != hoverTarget)
    {
        hoverTarget = next;
        setMouseCursor (hoverTarget != DragTarget::None ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void DualConcentricEqKnob::mouseExit (const juce::MouseEvent&)
{
    hoverTarget = DragTarget::None;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

void DualConcentricEqKnob::mouseDown (const juce::MouseEvent& e)
{
    // 1. Clic directo sobre cualquier etiqueta de frecuencia serigrafiada -> salto inmediato!
    const int clickedLbl = findClickedFreqLabel (e.position);
    if (clickedLbl >= 0 && freqAtt)
    {
        freqAtt->setValueAsCompleteGesture (static_cast<float> (clickedLbl));
        if (onUserFreqChanged) onUserFreqChanged (clickedLbl);
        return;
    }

    const float d = e.position.getDistanceFrom (getDialCentre());
    dragStartX = e.position.x;
    dragStartY = e.position.y;

    if (d <= getInnerRadius() + 1.5f)
    {
        if (! gainAtt) return;
        dragTarget = DragTarget::InnerGain;
        dragStartGain = gainDb;
        gainAtt->beginGesture();
    }
    else if (d <= getOuterRadius() + 8.0f)
    {
        if (! freqAtt) return;
        dragTarget = DragTarget::OuterFreq;
        dragStartFreq = freqIdx;
        freqAtt->beginGesture();
    }
    repaint();
}

void DualConcentricEqKnob::mouseDrag (const juce::MouseEvent& e)
{
    if (dragTarget == DragTarget::InnerGain && gainAtt)
    {
        // Peso analogico pesado (420 px recorrido total -> control quirurgico de 0.1 dB)
        const float sens = e.mods.isShiftDown() ? 920.0f : 420.0f;
        const float deltaDb = ((dragStartY - e.position.y) / sens) * 24.0f;
        float nextDb = std::clamp (dragStartGain + deltaDb, -12.0f, 12.0f);
        if (std::abs (nextDb) < 0.14f) nextDb = 0.0f; // Micro-detent suave en 0.0 dB
        gainAtt->setValueAsPartOfGesture (nextDb);
        if (onUserGainChanged) onUserGainChanged (nextDb);
    }
    else if (dragTarget == DragTarget::OuterFreq && freqAtt)
    {
        const float deltaPx = (e.position.x - dragStartX) + (dragStartY - e.position.y);
        const int step = static_cast<int> (std::round (deltaPx / 26.0f));
        const int maxIdx = std::max (0, freqLabels.size() - 1);
        const int nextIdx = std::clamp (dragStartFreq + step, 0, maxIdx);
        if (nextIdx != freqIdx)
        {
            freqAtt->setValueAsPartOfGesture (static_cast<float> (nextIdx));
            if (onUserFreqChanged) onUserFreqChanged (nextIdx);
        }
    }
}

void DualConcentricEqKnob::mouseUp (const juce::MouseEvent&)
{
    if (dragTarget == DragTarget::InnerGain && gainAtt)
        gainAtt->endGesture();
    else if (dragTarget == DragTarget::OuterFreq && freqAtt)
        freqAtt->endGesture();

    dragTarget = DragTarget::None;
    repaint();
}

void DualConcentricEqKnob::mouseDoubleClick (const juce::MouseEvent& e)
{
    const float d = e.position.getDistanceFrom (getDialCentre());
    if (d <= getInnerRadius() + 2.0f && gainAtt)
    {
        gainAtt->setValueAsCompleteGesture (0.0f);
        if (onUserGainChanged) onUserGainChanged (0.0f);
    }
}

void DualConcentricEqKnob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (std::abs (wheel.deltaY) < 1e-4f) return;
    const float d = e.position.getDistanceFrom (getDialCentre());
    if (d <= getInnerRadius() + 1.5f && gainAtt)
    {
        const float step = (wheel.deltaY > 0.0f ? 0.4f : -0.4f);
        const float nextDb = std::clamp (gainDb + step, -12.0f, 12.0f);
        gainAtt->setValueAsCompleteGesture (nextDb);
        if (onUserGainChanged) onUserGainChanged (nextDb);
    }
    else if (freqAtt)
    {
        const int maxIdx = std::max (0, freqLabels.size() - 1);
        const int step = (wheel.deltaY > 0.0f ? 1 : -1);
        const int nextIdx = std::clamp (freqIdx + step, 0, maxIdx);
        freqAtt->setValueAsCompleteGesture (static_cast<float> (nextIdx));
        if (onUserFreqChanged) onUserFreqChanged (nextIdx);
    }
}

//==============================================================================
// MiniIconButton (Flechas vectoriales nitidas <, >, Undo, Redo)
//==============================================================================
void MiniIconButton::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    auto area = getLocalBounds().toFloat().reduced (0.5f);
    const bool en = isEnabled();

    g.setColour (isDown ? juce::Colour (0xffd69d46)
                        : (isOver && en ? juce::Colour (0xff3c3024) : juce::Colour (0xff1f1914)));
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (en ? juce::Colour (0xffb08546) : juce::Colour (0xff4d3f31));
    g.drawRoundedRectangle (area, 4.0f, 1.0f);

    const float cx = area.getCentreX();
    const float cy = area.getCentreY();
    const juce::Colour col = isDown ? juce::Colour (0xff14100d)
                                    : (en ? juce::Colour (0xfff4e6cc) : juce::Colour (0xff6e6152));
    g.setColour (col);

    if (iconType == IconType::Prev || iconType == IconType::Next)
    {
        const float dir = (iconType == IconType::Next) ? 1.0f : -1.0f;
        juce::Path tri;
        tri.addTriangle (cx - dir * 3.0f, cy - 4.0f,
                         cx - dir * 3.0f, cy + 4.0f,
                         cx + dir * 3.8f, cy);
        g.fillPath (tri);
    }
    else
    {
        const bool isUndo = (iconType == IconType::Undo);
        juce::Path arc;
        if (isUndo)
        {
            arc.startNewSubPath (cx - 4.2f, cy - 1.4f);
            arc.quadraticTo     (cx + 0.8f, cy - 5.2f, cx + 4.4f, cy - 0.6f);
            arc.quadraticTo     (cx + 5.2f, cy + 3.4f, cx + 0.5f, cy + 4.0f);
            g.strokePath (arc, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path tip;
            tip.startNewSubPath (cx - 4.8f, cy - 4.8f);
            tip.lineTo          (cx - 5.2f, cy - 0.8f);
            tip.lineTo          (cx - 1.0f, cy - 0.8f);
            g.strokePath (tip, juce::PathStrokeType (1.40f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }
        else
        {
            arc.startNewSubPath (cx + 4.2f, cy - 1.4f);
            arc.quadraticTo     (cx - 0.8f, cy - 5.2f, cx - 4.4f, cy - 0.6f);
            arc.quadraticTo     (cx - 5.2f, cy + 3.4f, cx - 0.5f, cy + 4.0f);
            g.strokePath (arc, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            juce::Path tip;
            tip.startNewSubPath (cx + 4.8f, cy - 4.8f);
            tip.lineTo          (cx + 5.2f, cy - 0.8f);
            tip.lineTo          (cx + 1.0f, cy - 0.8f);
            g.strokePath (tip, juce::PathStrokeType (1.40f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }
    }
}

//==============================================================================
// FanDirButton (Mini boton hardware CW / CCW con flecha circular vector Retina)
//==============================================================================
void FanDirButton::paintButton (juce::Graphics& g, bool isOver, bool isDown)
{
    auto area = getLocalBounds().toFloat().reduced (0.5f);
    const bool lit = fanActive && reversed;

    g.setColour (isDown || lit ? juce::Colour (0xff3b2b18)
                               : (isOver ? juce::Colour (0xff2b231b) : juce::Colour (0xff1a1511)));
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (lit ? juce::Colour (0xffe8ab4c) : (fanActive ? juce::Colour (0xff8c7252) : juce::Colour (0xff544535)));
    g.drawRoundedRectangle (area, 4.0f, lit ? 1.3f : 1.0f);

    const float cx = area.getCentreX();
    const float cy = area.getCentreY();
    const float r  = 5.2f;
    const juce::Colour iconCol = fanActive
        ? (reversed ? juce::Colour (0xffffc866) : juce::Colour (0xfff2e6d0))
        : juce::Colour (0xff8a7d6d);

    juce::Path arc;
    if (! reversed)
    {
        // Sentido horario (CW): arco de -140° a +120° con punta arriba-derecha
        arc.addCentredArc (cx, cy, r, r, 0.0f, -2.35f, 1.95f, true);
        g.setColour (iconCol);
        g.strokePath (arc, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float ax = cx + std::sin (1.95f) * r;
        const float ay = cy - std::cos (1.95f) * r;
        juce::Path tip;
        tip.startNewSubPath (ax - 3.6f, ay - 0.6f);
        tip.lineTo          (ax + 0.5f, ay + 0.6f);
        tip.lineTo          (ax + 0.2f, ay - 3.6f);
        g.strokePath (tip, juce::PathStrokeType (1.40f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }
    else
    {
        // Sentido anti-horario (CCW): arco espejo con punta abajo-izquierda
        arc.addCentredArc (cx, cy, r, r, 0.0f, -1.95f, 2.35f, true);
        g.setColour (iconCol);
        g.strokePath (arc, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float ax = cx + std::sin (-1.95f) * r;
        const float ay = cy - std::cos (-1.95f) * r;
        juce::Path tip;
        tip.startNewSubPath (ax + 3.6f, ay - 0.6f);
        tip.lineTo          (ax - 0.5f, ay + 0.6f);
        tip.lineTo          (ax - 0.2f, ay - 3.6f);
        g.strokePath (tip, juce::PathStrokeType (1.40f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }
}

//==============================================================================
// FanControlPill (Cuadro unificado: [• FAN: SLOW | 50%] con Depth arrastrable)
//==============================================================================
FanControlPill::FanControlPill (juce::AudioProcessorValueTreeState& apvtsRef)
    : apvts (apvtsRef)
{
    if (auto* p = apvts.getParameter ("fanDepth"))
    {
        depthAtt = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v)
        {
            fanDepth = std::clamp (v, 0.0f, 1.0f);
            repaint();
        });
        depthAtt->sendInitialUpdate();
    }
}

void FanControlPill::setSpeedIndex (int idx)
{
    const int clamped = std::clamp (idx, 0, 4);
    if (clamped > 0)
        lastActiveSpeedIdx = clamped;
    if (speedIdx != clamped)
    {
        speedIdx = clamped;
        repaint();
    }
}

void FanControlPill::paint (juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat().reduced (0.5f);
    const bool isOn = (speedIdx > 0);
    const float splitX = getSplitX();

    // 1. Fondo y borde unificado (identico al estilo ToggleButton de Shangrila Studios)
    g.setColour (isOn ? juce::Colour (0xff3b2b18) : (hoverZone == 1 ? juce::Colour (0xff29221c) : juce::Colour (0xff171310)));
    g.fillRoundedRectangle (area, 4.0f);

    // 2. Zona derecha integrada: medidor horizontal de FAN DEPTH (0..100%) dentro del mismo marco
    auto depthZone = area.withLeft (splitX).reduced (1.0f, 1.0f);
    g.saveState();
    {
        juce::Path rightClip;
        rightClip.addRoundedRectangle (area.reduced (0.8f), 3.4f);
        g.reduceClipRegion (rightClip);

        g.setColour (juce::Colour (0xff140f0b).withAlpha (isOn ? 0.62f : 0.45f));
        g.fillRect (depthZone);

        const float fillW = depthZone.getWidth() * std::clamp (fanDepth, 0.0f, 1.0f);
        if (fillW > 0.5f)
        {
            const juce::Colour fillCol = isOn
                ? ((hoverZone == 2 || isDraggingDepth) ? juce::Colour (0xffe8ab4c).withAlpha (0.48f) : juce::Colour (0xffe8ab4c).withAlpha (0.32f))
                : juce::Colour (0xff786248).withAlpha (0.22f);
            g.setColour (fillCol);
            g.fillRect (depthZone.withWidth (fillW));

            // Linea brillante inferior de nivel
            g.setColour (isOn ? juce::Colour (0xffffc866) : juce::Colour (0xff8a765e));
            g.fillRect (depthZone.getX(), depthZone.getBottom() - 2.0f, fillW, 2.0f);
        }
    }
    g.restoreState();

    // Separador vertical fino interior
    g.setColour (isOn ? juce::Colour (0xffe8ab4c).withAlpha (0.48f) : juce::Colour (0xff544535).withAlpha (0.65f));
    g.drawVerticalLine (static_cast<int> (std::round (splitX)), area.getY() + 2.0f, area.getBottom() - 2.0f);

    // 3. LED ambar y etiqueta de estado a la izquierda
    const float ledR = 3.5f;
    const float ledX = area.getX() + 8.5f;
    const float ledY = area.getCentreY();
    if (isOn)
    {
        g.setColour (juce::Colour (0xffffb84d).withAlpha (0.35f));
        g.fillEllipse (ledX - ledR * 1.8f, ledY - ledR * 1.8f, ledR * 3.6f, ledR * 3.6f);
        g.setColour (juce::Colour (0xffffc866));
    }
    else
    {
        g.setColour (juce::Colour (0xff3d332a));
    }
    g.fillEllipse (ledX - ledR, ledY - ledR, ledR * 2.0f, ledR * 2.0f);

    static constexpr std::array<const char*, 5> labels { "FAN: OFF", "FAN: SLOW", "FAN: MED", "FAN: FAST", "FAN: DRIFT" };
    g.setColour (isOn ? juce::Colour (0xfffaf0dc) : juce::Colour (0xff9c8e7d));
    g.setFont (juce::Font (juce::FontOptions (8.7f).withStyle ("Bold")));
    g.drawText (labels[static_cast<size_t> (std::clamp (speedIdx, 0, 4))],
                juce::Rectangle<float> (area.getX() + 15.0f, area.getY(), splitX - (area.getX() + 16.0f), area.getHeight()),
                juce::Justification::centredLeft);

    // 4. Porcentaje de intensidad a la derecha
    const int pct = std::clamp (static_cast<int> (std::round (fanDepth * 100.0f)), 0, 100);
    g.setColour (isOn ? ((hoverZone == 2 || isDraggingDepth) ? juce::Colour (0xfffff5df) : juce::Colour (0xfff5dfb4))
                      : juce::Colour (0xff8a7d6d));
    g.setFont (juce::Font (juce::FontOptions (8.3f).withStyle ("Bold")));
    g.drawText (juce::String (pct) + "%", depthZone, juce::Justification::centred);

    // 5. Borde exterior completo envolviendo ambos controles
    g.setColour (isOn ? juce::Colour (0xffe8ab4c) : (hoverZone != 0 ? juce::Colour (0xff786248) : juce::Colour (0xff544535)));
    g.drawRoundedRectangle (area, 4.0f, isOn ? 1.4f : 1.0f);
}

void FanControlPill::mouseMove (const juce::MouseEvent& e)
{
    const int nextZone = (e.position.x >= getSplitX()) ? 2 : 1;
    if (nextZone != hoverZone)
    {
        hoverZone = nextZone;
        setMouseCursor (hoverZone == 2 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::PointingHandCursor);
        repaint();
    }
}

void FanControlPill::mouseExit (const juce::MouseEvent&)
{
    hoverZone = 0;
    if (! isDraggingDepth)
        setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

void FanControlPill::mouseDown (const juce::MouseEvent& e)
{
    if (e.position.x >= getSplitX())
    {
        if (! depthAtt) return;
        isDraggingDepth = true;
        dragStartDepth  = fanDepth;
        dragStartX      = e.position.x;
        dragStartY      = e.position.y;
        depthAtt->beginGesture();
        repaint();
        return;
    }

    // Clic en el LED izquierdo (o clic derecho): apagado/encendido instantaneo (A/B sin recorrer velocidades!)
    if (auto* fanParam = apvts.getParameter ("fanSpeed"))
    {
        int next = 0;
        if (e.position.x < 18.0f || e.mods.isRightButtonDown())
            next = (speedIdx > 0) ? 0 : std::clamp (lastActiveSpeedIdx, 1, 4);
        else
            next = (speedIdx + 1) % 5;

        fanParam->beginChangeGesture();
        fanParam->setValueNotifyingHost (fanParam->convertTo0to1 (static_cast<float> (next)));
        fanParam->endChangeGesture();
        setSpeedIndex (next);
    }
}

void FanControlPill::mouseDrag (const juce::MouseEvent& e)
{
    if (! isDraggingDepth || ! depthAtt) return;
    const float sens = e.mods.isShiftDown() ? 320.0f : 140.0f;
    const float delta = ((dragStartY - e.position.y) + (e.position.x - dragStartX) * 0.65f) / sens;
    depthAtt->setValueAsPartOfGesture (std::clamp (dragStartDepth + delta, 0.0f, 1.0f));
}

void FanControlPill::mouseUp (const juce::MouseEvent& e)
{
    if (isDraggingDepth && depthAtt)
        depthAtt->endGesture();
    isDraggingDepth = false;
    mouseMove (e);
}

void FanControlPill::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.position.x >= getSplitX() && depthAtt)
        depthAtt->setValueAsCompleteGesture (0.50f);
}

void FanControlPill::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (std::abs (wheel.deltaY) < 1e-4f) return;
    if (e.position.x >= getSplitX() && depthAtt)
    {
        const float step = (wheel.deltaY > 0.0f) ? 0.05f : -0.05f;
        depthAtt->setValueAsCompleteGesture (std::clamp (fanDepth + step, 0.0f, 1.0f));
    }
}

//==============================================================================
// CeilingFanOverlay (Proyeccion 3D eliptica sincronizada 1:1 con DRIFT y CW/CCW)
//==============================================================================
CeilingFanOverlay::CeilingFanOverlay (BenBocazStudioProProcessor& proc)
    : processor (proc), apvts (proc.apvts)
{
    pFanSpeed   = apvts.getRawParameterValue ("fanSpeed");
    pFanReverse = apvts.getRawParameterValue ("fanReverse");
    pRoomOn     = apvts.getRawParameterValue ("roomOn");
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    startTimerHz (20);
}

void CeilingFanOverlay::timerCallback()
{
    if (! isShowing())
        return;

    const bool roomOn = (pRoomOn == nullptr) || (pRoomOn->load (std::memory_order_relaxed) >= 0.5f);
    const int spd = roomOn && (pFanSpeed != nullptr)
        ? std::clamp (static_cast<int> (pFanSpeed->load (std::memory_order_relaxed)), 0, 4)
        : 0;
    const bool rev = (pFanReverse != nullptr) && (pFanReverse->load (std::memory_order_relaxed) >= 0.5f);

    const auto hb = processor.getFanHeartbeat();
    if (hb != lastHeartbeat)
    {
        lastHeartbeat = hb;
        audioIdleTicks = 0;
    }
    else if (audioIdleTicks < 10)
    {
        ++audioIdleTicks;
    }

    const bool playing   = processor.isHostPlaying();
    const bool audioLive = (audioIdleTicks < 6);
    float targetHz = 0.0f;

    if (! playing || ! roomOn || spd == 0)
    {
        // En Stop del DAW el ventilador desacelera suave por inercia y queda en 0% GPU
        targetHz = 0.0f;
    }
    else if (audioLive)
    {
        // Sincronia real 1:1 con la inercia fisica del DSP (frena, pausa e invierte en DRIFT!)
        targetHz = std::clamp (processor.getFanVisualHz() * 0.78f, -3.8f, 3.8f);
    }
    else
    {
        // Transporte en Play pero pista aun en silencio (Auto-Sleep): giro visual coherente
        const float dir = rev ? -1.0f : 1.0f;
        if (spd == 4)
        {
            idleDriftPhase += 0.035f;
            if (idleDriftPhase >= juce::MathConstants<float>::twoPi)
                idleDriftPhase -= juce::MathConstants<float>::twoPi;
            targetHz = dir * 1.45f * std::sin (idleDriftPhase);
        }
        else
        {
            static constexpr std::array<float, 4> visHzTbl { 0.0f, 0.55f, 1.55f, 3.60f };
            targetHz = dir * visHzTbl[static_cast<size_t> (spd)];
        }
    }

    if (std::abs (targetHz) < 0.01f && std::abs (visualHz) < 0.015f)
    {
        visualHz = 0.0f;
        return; // 0% GPU cuando el ventilador esta detenido o el DAW en Stop!
    }

    const float accel = audioLive ? 0.35f : ((std::abs (targetHz) > std::abs (visualHz)) ? 0.10f : 0.07f);
    visualHz += accel * (targetHz - visualHz);
    bladeAngle += visualHz * (juce::MathConstants<float>::twoPi / 20.0f);
    while (bladeAngle >= juce::MathConstants<float>::twoPi) bladeAngle -= juce::MathConstants<float>::twoPi;
    while (bladeAngle < 0.0f)                               bladeAngle += juce::MathConstants<float>::twoPi;

    repaint();
}

void CeilingFanOverlay::mouseEnter (const juce::MouseEvent&) { hovered = true;  repaint(); }
void CeilingFanOverlay::mouseExit  (const juce::MouseEvent&) { hovered = false; repaint(); }

void CeilingFanOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isRightButtonDown())
    {
        if (auto* rp = apvts.getParameter ("fanReverse"))
        {
            const bool cur = pFanReverse != nullptr && pFanReverse->load (std::memory_order_relaxed) >= 0.5f;
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (cur ? 0.0f : 1.0f);
            rp->endChangeGesture();
            repaint();
        }
        return;
    }

    if (auto* p = apvts.getParameter ("fanSpeed"))
    {
        const int cur = pFanSpeed != nullptr ? static_cast<int> (pFanSpeed->load (std::memory_order_relaxed)) : 0;
        const int next = (cur + 1) % 5;
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (static_cast<float> (next)));
        p->endChangeGesture();
        repaint();
    }
}

void CeilingFanOverlay::paint (juce::Graphics& g)
{
    const bool roomOn = (pRoomOn == nullptr) || (pRoomOn->load (std::memory_order_relaxed) >= 0.5f);
    const int spd = (pFanSpeed != nullptr)
        ? std::clamp (static_cast<int> (pFanSpeed->load (std::memory_order_relaxed)), 0, 4)
        : 0;

    const float alpha = roomOn ? 0.94f : 0.32f;
    const float w = static_cast<float> (getWidth());
    const float h = static_cast<float> (getHeight());
    const float cx = w * 0.5f;
    const float hubY = h * 0.54f;
    const float rx = w * 0.44f;
    const float ry = h * 0.25f;

    // 1. Soporte de techo y tubo vertical de bronce envejecido
    g.setColour (juce::Colour (0xff2e2116).withAlpha (alpha));
    g.fillRoundedRectangle (cx - 10.0f, 0.0f, 20.0f, 5.5f, 2.5f);
    g.setColour (juce::Colour (0xffa8824c).withAlpha (0.85f * alpha));
    g.drawRoundedRectangle (cx - 10.0f, 0.0f, 20.0f, 5.5f, 2.5f, 0.8f);

    g.setColour (juce::Colour (0xff4d3922).withAlpha (alpha));
    g.fillRect (cx - 2.2f, 5.0f, 4.4f, hubY - 10.0f);
    g.setColour (juce::Colour (0xffd4a962).withAlpha (0.70f * alpha));
    g.drawVerticalLine (static_cast<int> (cx - 1.0f), 5.0f, hubY - 5.0f);

    auto drawBlade = [&] (float ang, float extraAlpha)
    {
        const float ca = std::cos (ang);
        const float sa = std::sin (ang);
        const float tipX = cx + ca * rx;
        const float tipY = hubY + sa * ry;

        const float pAng = ang + juce::MathConstants<float>::halfPi;
        const float halfWRoot = 3.2f;
        const float halfWTip  = 5.8f;
        const float dxR = std::cos (pAng) * halfWRoot;
        const float dyR = std::sin (pAng) * halfWRoot * 0.34f;
        const float dxT = std::cos (pAng) * halfWTip;
        const float dyT = std::sin (pAng) * halfWTip * 0.34f;

        const float rootX = cx + ca * 9.0f;
        const float rootY = hubY + sa * 2.5f;

        juce::Path blade;
        blade.startNewSubPath (rootX - dxR, rootY - dyR);
        blade.lineTo (tipX - dxT, tipY - dyT);
        blade.quadraticTo (tipX + ca * 2.8f, tipY + sa * 0.8f, tipX + dxT, tipY + dyT);
        blade.lineTo (rootX + dxR, rootY + dyR);
        blade.closeSubPath();

        const float depthShade = 0.5f + 0.5f * sa;
        const auto woodCol = juce::Colour (0xff4a2d19).interpolatedWith (juce::Colour (0xff784c2b), depthShade);
        g.setColour (woodCol.withAlpha (alpha * extraAlpha));
        g.fillPath (blade);

        g.setColour (juce::Colour (0xff24140a).withAlpha (0.75f * alpha * extraAlpha));
        g.strokePath (blade, juce::PathStrokeType (0.85f));

        g.setColour (juce::Colour (0xffb88e4e).withAlpha (0.85f * alpha * extraAlpha));
        g.drawLine (cx + ca * 6.5f, hubY + sa * 1.8f, cx + ca * 15.0f, hubY + sa * 4.2f, 1.8f);
    };

    // Motion-blur direccional cuando gira rapido (en cualquiera de ambos sentidos)
    if (std::abs (visualHz) > 1.8f && roomOn)
    {
        const float trailAng = (visualHz >= 0.0f) ? -0.24f : 0.24f;
        for (int k = 0; k < 4; ++k)
        {
            const float a = bladeAngle + trailAng + static_cast<float> (k) * juce::MathConstants<float>::halfPi;
            drawBlade (a, 0.22f);
        }
    }

    // 2. Aspas traseras (sin < 0) detras del motor
    for (int k = 0; k < 4; ++k)
    {
        const float a = bladeAngle + static_cast<float> (k) * juce::MathConstants<float>::halfPi;
        if (std::sin (a) < 0.0f)
            drawBlade (a, 0.90f);
    }

    // 3. Carcasa de motor central de bronce vintage
    juce::ColourGradient motor (juce::Colour (0xffcfa25a), cx - 5.0f, hubY - 5.0f,
                                juce::Colour (0xff3a2713), cx + 8.0f, hubY + 6.0f, true);
    g.setGradientFill (motor);
    g.fillEllipse (cx - 12.5f, hubY - 5.5f, 25.0f, 11.5f);
    g.setColour (hovered ? juce::Colour (0xffffd685) : juce::Colour (0xff8a6938));
    g.drawEllipse (cx - 12.5f, hubY - 5.5f, 25.0f, 11.5f, hovered ? 1.3f : 0.9f);

    g.setColour (juce::Colour (0xff593f1e).withAlpha (alpha));
    g.fillEllipse (cx - 5.5f, hubY + 2.5f, 11.0f, 6.0f);
    g.setColour (juce::Colour (0xffd6ac65).withAlpha (0.8f * alpha));
    g.drawEllipse (cx - 5.5f, hubY + 2.5f, 11.0f, 6.0f, 0.8f);

    // 4. Aspas delanteras (sin >= 0) delante del motor
    for (int k = 0; k < 4; ++k)
    {
        const float a = bladeAngle + static_cast<float> (k) * juce::MathConstants<float>::halfPi;
        if (std::sin (a) >= 0.0f)
            drawBlade (a, 1.0f);
    }

    if (hovered || (spd > 0 && roomOn))
    {
        const float glowA = hovered ? 0.28f : 0.10f;
        g.setColour (juce::Colour (0xffffbe55).withAlpha (glowA));
        g.fillEllipse (cx - 16.0f, hubY - 8.0f, 32.0f, 16.0f);
    }
}

//==============================================================================
// AnalogVuMeter (Caratula 2x cacheada + pausa automatica si esta oculto)
//==============================================================================
AnalogVuMeter::AnalogVuMeter (BenBocazStudioProProcessor& proc) : processor (proc)
{
    setOpaque (true);
    startTimerHz (24);
}

void AnalogVuMeter::timerCallback()
{
    if (! isShowing())
        return;

    float target = 0.0f;
    if (showGR)
        target = 1.0f - (std::clamp (processor.getCompGrDb(), 0.0f, 20.0f) / 20.0f);
    else
        target = juce::jmap (std::clamp (processor.getOutputVuDb(), -36.0f, 3.0f), -36.0f, 3.0f, 0.0f, 1.0f);

    const float next = smoothedNeedle * 0.70f + target * 0.30f;
    smoothedNeedle = (std::abs (next - target) < 0.0005f) ? target : next;

    if (std::abs (smoothedNeedle - lastPaintedNeedle) > 0.0014f)
    {
        lastPaintedNeedle = smoothedNeedle;
        repaint (getLocalBounds().reduced (4));
    }
}

void AnalogVuMeter::paint (juce::Graphics& g)
{
    const auto& face = assets->getOrCreateVuFaceplate (getWidth(), getHeight(), showGR);
    g.drawImage (face, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);

    auto glass = getLocalBounds().toFloat().reduced (15.0f, 6.5f);
    const float pivotX = glass.getCentreX();
    const float pivotY = glass.getBottom() + 184.0f;
    const float needleR = 216.0f;
    const float needleAngle = juce::jmap (smoothedNeedle, 0.0f, 1.0f, -0.44f, 0.44f);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle (glass, 4.0f);
    g.reduceClipRegion (clip);

    const float tipX = pivotX + std::sin (needleAngle) * needleR;
    const float tipY = pivotY - std::cos (needleAngle) * needleR;
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.drawLine (pivotX + 1.4f, pivotY + 1.4f, tipX + 1.4f, tipY + 1.4f, 1.9f);
    g.setColour (juce::Colour (0xff1a1108));
    g.drawLine (pivotX, pivotY, tipX, tipY, 1.65f);
    g.restoreState();
}

//==============================================================================
// Studio4MicStagePad (Opaco + Punteros cacheados + 15 Hz + pausa si esta oculto)
//==============================================================================
Studio4MicStagePad::Studio4MicStagePad (BenBocazStudioProProcessor& proc)
    : processor (proc), apvts (proc.apvts), fanOverlay (proc)
{
    setOpaque (true);
    addAndMakeVisible (fanOverlay);

    pRoomOn      = apvts.getRawParameterValue ("roomOn");
    pPhaseAlign  = apvts.getRawParameterValue ("phaseAlign");
    pMainStereo  = apvts.getRawParameterValue ("mainStereo");
    pMode        = apvts.getRawParameterValue ("mode");
    pRoom        = apvts.getRawParameterValue ("room");
    pWalls       = apvts.getRawParameterValue ("walls");
    pSource      = apvts.getRawParameterValue ("source");
    pMonitorType = apvts.getRawParameterValue ("monitorType");
    pPairSpread  = apvts.getRawParameterValue ("pairSpread");

    for (size_t i = 0; i < 4; ++i)
    {
        const juce::String pfx = "mic" + juce::String (static_cast<int> (i) + 1);
        pMicX[i]    = apvts.getRawParameterValue (pfx + "X");
        pMicY[i]    = apvts.getRawParameterValue (pfx + "Y");
        pMicGain[i] = apvts.getRawParameterValue (pfx + "Gain");
    }

    startTimerHz (15);
}

Studio4MicStagePad::~Studio4MicStagePad()
{
    endDragGesture();
}

void Studio4MicStagePad::beginDragGesture (int standIdx)
{
    endDragGesture();

    dragGestureStand  = std::clamp (standIdx, 0, 3);
    dragGestureLinked = linkAirDecca && (dragGestureStand == 2 || dragGestureStand == 3);
    dragGestureActive = true;

    const juce::String pfx = "mic" + juce::String (dragGestureStand + 1);
    if (auto* pX = apvts.getParameter (pfx + "X")) pX->beginChangeGesture();
    if (auto* pY = apvts.getParameter (pfx + "Y")) pY->beginChangeGesture();

    if (dragGestureLinked)
    {
        const int partner = (dragGestureStand == 2) ? 3 : 2;
        const juce::String partnerPfx = "mic" + juce::String (partner + 1);
        if (auto* ppX = apvts.getParameter (partnerPfx + "X")) ppX->beginChangeGesture();
        if (auto* ppY = apvts.getParameter (partnerPfx + "Y")) ppY->beginChangeGesture();
    }
}

void Studio4MicStagePad::endDragGesture()
{
    if (! dragGestureActive) return;

    const juce::String pfx = "mic" + juce::String (dragGestureStand + 1);
    if (auto* pX = apvts.getParameter (pfx + "X")) pX->endChangeGesture();
    if (auto* pY = apvts.getParameter (pfx + "Y")) pY->endChangeGesture();

    if (dragGestureLinked)
    {
        const int partner = (dragGestureStand == 2) ? 3 : 2;
        const juce::String partnerPfx = "mic" + juce::String (partner + 1);
        if (auto* ppX = apvts.getParameter (partnerPfx + "X")) ppX->endChangeGesture();
        if (auto* ppY = apvts.getParameter (partnerPfx + "Y")) ppY->endChangeGesture();
    }

    dragGestureActive = false;
    dragGestureStand  = -1;
    dragGestureLinked = false;
}

Studio4MicStagePad::VisualSnapshot Studio4MicStagePad::captureSnapshot() const
{
    VisualSnapshot s;
    s.roomOn     = loadP (pRoomOn) >= 0.5f;
    s.phaseSafe  = loadP (pPhaseAlign) >= 0.5f;
    s.mainStereo = loadP (pMainStereo) >= 0.5f;
    s.modeIdx    = static_cast<int> (loadP (pMode));
    s.roomIdx    = static_cast<int> (loadP (pRoom));
    s.wallsLive  = static_cast<int> (loadP (pWalls));
    s.sourceIdx  = static_cast<int> (loadP (pSource));
    s.monitorIdx = static_cast<int> (loadP (pMonitorType));
    s.soloMask   = processor.getSoloMask();
    s.pairSpread = loadP (pPairSpread);

    for (size_t i = 0; i < 4; ++i)
    {
        s.x[i] = loadP (pMicX[i]);
        s.y[i] = loadP (pMicY[i]);
        s.g[i] = loadP (pMicGain[i]);
    }
    return s;
}

void Studio4MicStagePad::timerCallback()
{
    if (! isShowing() || isDragging)
        return;

    const auto cur = captureSnapshot();
    if (cur.modeIdx == 0 && selectedStand == 0)
        setSelectedStand (1);

    if (! snapshotInitialized || cur.differsFrom (lastSnapshot))
    {
        lastSnapshot = cur;
        snapshotInitialized = true;
        stageStaticDirty = true;
        repaint();
    }
}

void Studio4MicStagePad::setSelectedStand (int idx)
{
    const int modeIdx = static_cast<int> (loadP (pMode));
    int clamped = std::clamp (idx, 0, 3);
    if (modeIdx == 0 && clamped == 0)
        clamped = 1;

    if (selectedStand != clamped)
    {
        selectedStand = clamped;
        stageStaticDirty = true;
        if (onSelectedStandChanged) onSelectedStandChanged (selectedStand);
        repaint();
    }
}

void Studio4MicStagePad::centerStand (int idx)
{
    const juce::String pfx = "mic" + juce::String (std::clamp (idx, 0, 3) + 1);
    if (auto* pX = apvts.getParameter (pfx + "X"))
    {
        pX->beginChangeGesture();
        pX->setValueNotifyingHost (0.5f);
        pX->endChangeGesture();
    }
    stageStaticDirty = true;
    repaint();
}

juce::Point<float> Studio4MicStagePad::getStandBasePos (int idx, juce::Rectangle<float> area) const
{
    const auto i = static_cast<size_t> (std::clamp (idx, 0, 3));
    const float mx = loadP (pMicX[i]);
    const float my = loadP (pMicY[i]);
    const int roomIdx = std::clamp (static_cast<int> (loadP (pRoom)), 0, 2);

    const float yTopRatio  = (roomIdx == 2) ? 0.65f : 0.75f;
    const float yBotPad    = (roomIdx == 2) ? 12.0f : 14.0f;
    const float backHalfW  = (roomIdx == 2) ? 0.18f : ((roomIdx == 1) ? 0.19f : 0.30f);
    const float frontHalfW = (roomIdx == 1) ? 0.30f : 0.43f;

    const float yTop  = area.getY() + area.getHeight() * yTopRatio;
    const float yBot  = area.getBottom() - yBotPad;
    const float sy    = juce::jmap (my, 0.0f, 1.0f, yTop, yBot);
    const float halfW = juce::jmap (my, 0.0f, 1.0f, area.getWidth() * backHalfW, area.getWidth() * frontHalfW);
    const float sx    = area.getCentreX() + mx * halfW;
    return { sx, sy };
}

float Studio4MicStagePad::getStandScale (int idx) const
{
    const auto i = static_cast<size_t> (std::clamp (idx, 0, 3));
    const float my = loadP (pMicY[i]);
    const int roomIdx = std::clamp (static_cast<int> (loadP (pRoom)), 0, 2);
    const float minScale = (roomIdx == 2) ? 0.64f : 0.78f;
    const float maxScale = (roomIdx == 2) ? 1.18f : 1.20f;
    return juce::jmap (my, 0.0f, 1.0f, minScale, maxScale);
}

float Studio4MicStagePad::getStandVisualHeight (int idx, float scale) const
{
    static constexpr std::array<float, 4> baseHeights { 116.0f, 146.0f, 152.0f, 152.0f };
    const float baseH = baseHeights[static_cast<size_t> (std::clamp (idx, 0, 3))];

    const float padFactor = std::clamp (static_cast<float> (getHeight()) / 360.0f, 0.88f, 1.48f);
    return baseH * scale * padFactor;
}

juce::Rectangle<float> Studio4MicStagePad::getStandTagRect (int idx, juce::Rectangle<float> area) const
{
    const auto base = getStandBasePos (idx, area);
    const float sc  = getStandScale (idx);
    const float vh  = getStandVisualHeight (idx, sc);
    const float tagW = (idx == 0) ? 102.0f : 88.0f;
    const float tagH = 14.5f;
    const float tagX = std::clamp (base.x - tagW * 0.5f, area.getX() + 4.0f, area.getRight() - tagW - 4.0f);
    const float aboveY = std::max (area.getY() + 26.0f, base.y - vh - 14.0f);

    if (idx <= 1)
    {
        const float haloRy = 8.0f * sc;
        const float belowY = base.y + haloRy + 3.5f;
        const juce::Rectangle<float> cand (tagX, belowY, tagW, tagH);

        const juce::Rectangle<float> srcHudGuard (area.getX() + 4.0f, area.getBottom() - 32.0f, 162.0f, 28.0f);
        const juce::Rectangle<float> selHudGuard (area.getRight() - 196.0f, area.getBottom() - 46.0f, 192.0f, 42.0f);
        const bool collidesBottom = (cand.getBottom() > area.getBottom() - 6.0f)
                                 || cand.intersects (srcHudGuard)
                                 || cand.intersects (selHudGuard);
        return collidesBottom ? juce::Rectangle<float> (tagX, aboveY, tagW, tagH) : cand;
    }

    return { tagX, aboveY, tagW, tagH };
}

int Studio4MicStagePad::findTargetStand (juce::Point<float> pt, juce::Rectangle<float> area, float& outMinDist, bool preferSelected) const
{
    const int modeIdx = static_cast<int> (loadP (pMode));
    std::uint8_t effectiveMask = processor.getSoloMask();
    if (modeIdx == 0) effectiveMask &= static_cast<std::uint8_t> (~0x01u);
    const bool anySolo = (effectiveMask != 0);

    auto isStandVisible = [&] (int i)
    {
        if (modeIdx == 0 && i == 0) return false;
        if (anySolo && (((effectiveMask >> i) & 0x01u) == 0)) return false;
        return loadP (pMicGain[static_cast<size_t> (i)]) > 0.005f;
    };

    for (int i = 3; i >= 0; --i)
    {
        if (! isStandVisible (i)) continue;

        if (getStandTagRect (i, area).expanded (3.0f).contains (pt))
        {
            outMinDist = 0.0f;
            return i;
        }
    }

    auto distToStand = [&] (int i)
    {
        const auto base = getStandBasePos (i, area);
        const float sc  = getStandScale (i);
        const float vh  = getStandVisualHeight (i, sc);
        const juce::Point<float> topPt (base.x, base.y - vh * 0.82f);
        const juce::Point<float> midPt (base.x, base.y - vh * 0.42f);
        return std::min ({ pt.getDistanceFrom (base), pt.getDistanceFrom (topPt), pt.getDistanceFrom (midPt) });
    };

    if (preferSelected && isStandVisible (selectedStand))
    {
        const float selDist = distToStand (selectedStand);
        if (selDist < 36.0f)
        {
            outMinDist = selDist;
            return selectedStand;
        }
    }

    outMinDist = 1e9f;
    int best = (modeIdx == 0 && selectedStand == 0) ? 1 : selectedStand;
    for (int i = 0; i < 4; ++i)
    {
        if (! isStandVisible (i)) continue;

        const float d = distToStand (i);
        if (d < outMinDist)
        {
            outMinDist = d;
            best = i;
        }
    }
    return best;
}

void Studio4MicStagePad::drawAmpFallback (juce::Graphics& g, float cx, float floorY, int sourceIdx, int monitorIdx, bool mainStereo, float scale, float alpha) const
{
    auto drawCabinet = [&] (float x, float y, float w, float h, juce::Colour tolex, juce::Colour grille, int speakers)
    {
        g.setColour (tolex.withAlpha (alpha));
        g.fillRoundedRectangle (x - w * 0.5f, y - h, w, h, 3.0f * scale);
        g.setColour (juce::Colour (0xffd6b372).withAlpha (0.85f * alpha));
        g.drawRoundedRectangle (x - w * 0.5f, y - h, w, h, 3.0f * scale, 1.2f);

        g.setColour (grille.withAlpha (0.92f * alpha));
        g.fillRect (x - w * 0.43f, y - h * 0.88f, w * 0.86f, h * 0.78f);

        g.setColour (juce::Colour (0xff14110f).withAlpha (0.55f * alpha));
        if (speakers == 1)
        {
            const float r = std::min (w, h) * 0.28f;
            g.fillEllipse (x - r, y - h * 0.48f - r, r * 2.0f, r * 2.0f);
        }
        else
        {
            const float r = std::min (w * 0.22f, h * 0.22f);
            g.fillEllipse (x - w * 0.22f - r, y - h * 0.48f - r, r * 2.0f, r * 2.0f);
            g.fillEllipse (x + w * 0.22f - r, y - h * 0.48f - r, r * 2.0f, r * 2.0f);
        }
    };

    auto drawFrfrWedge = [&] (float x, float y, float w, float h, bool isBass15)
    {
        // Monitor FRFR angular estilo Headrush (carcasa grafito mate + rejilla coaxial + LED ambar)
        juce::Path body;
        body.startNewSubPath (x - w * 0.44f, y - h);
        body.lineTo          (x + w * 0.44f, y - h);
        body.lineTo          (x + w * 0.52f, y);
        body.lineTo          (x - w * 0.52f, y);
        body.closeSubPath();

        g.setColour (juce::Colour (0xff1c1e22).withAlpha (alpha));
        g.fillPath (body);
        g.setColour (juce::Colour (0xff7e8690).withAlpha (0.85f * alpha));
        g.strokePath (body, juce::PathStrokeType (1.2f));

        juce::Path grille;
        grille.startNewSubPath (x - w * 0.37f, y - h * 0.86f);
        grille.lineTo          (x + w * 0.37f, y - h * 0.86f);
        grille.lineTo          (x + w * 0.43f, y - h * 0.14f);
        grille.lineTo          (x - w * 0.43f, y - h * 0.14f);
        grille.closeSubPath();
        g.setColour (juce::Colour (0xff2b2e33).withAlpha (0.95f * alpha));
        g.fillPath (grille);

        // Cono coaxial principal + tweeter central
        const float r = std::min (w, h) * (isBass15 ? 0.30f : 0.27f);
        const float cy = y - h * 0.50f;
        g.setColour (juce::Colour (0xff111316).withAlpha (0.72f * alpha));
        g.fillEllipse (x - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour (juce::Colour (0xff58606b).withAlpha (0.65f * alpha));
        g.drawEllipse (x - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
        g.setColour (juce::Colour (0xffcfa25a).withAlpha (0.72f * alpha));
        g.fillEllipse (x - r * 0.26f, cy - r * 0.26f, r * 0.52f, r * 0.52f);

        // Micro-LED de encendido frontal
        g.setColour (juce::Colour (0xffffbf54).withAlpha (0.90f * alpha));
        g.fillEllipse (x + w * 0.30f, y - h * 0.94f, 3.0f, 3.0f);
    };

    if (sourceIdx == 4)
        drawCabinet (cx, floorY, 64.0f * scale, 54.0f * scale, juce::Colour (0xff241c16), juce::Colour (0xff8a7152), 1);
    else if (sourceIdx == 5)
    {
        drawCabinet (cx - 42.0f * scale, floorY, 58.0f * scale, 48.0f * scale, juce::Colour (0xff241c16), juce::Colour (0xff8a7152), 1);
        drawCabinet (cx + 42.0f * scale, floorY, 58.0f * scale, 48.0f * scale, juce::Colour (0xff241c16), juce::Colour (0xff8a7152), 1);
    }
    else if (sourceIdx == 6)
    {
        drawCabinet (cx, floorY, 72.0f * scale, 66.0f * scale, juce::Colour (0xff191716), juce::Colour (0xff3a3836), 2);
        g.setColour (juce::Colour (0xff2b2927).withAlpha (alpha));
        g.fillRoundedRectangle (cx - 32.0f * scale, floorY - 82.0f * scale, 64.0f * scale, 16.0f * scale, 2.0f);
        g.setColour (juce::Colour (0xffe5a94c).withAlpha (0.85f * alpha));
        g.drawRect (cx - 27.0f * scale, floorY - 77.0f * scale, 54.0f * scale, 6.0f * scale, 1.0f);
    }
    else if (sourceIdx == 7) // Line / Direct: Caja DI Boutique de Estudio
    {
        const float w = 68.0f * scale;
        const float h = 24.0f * scale;
        g.setColour (juce::Colour (0xff1d1814).withAlpha (alpha));
        g.fillRoundedRectangle (cx - w * 0.5f, floorY - h, w, h, 3.0f * scale);
        g.setColour (juce::Colour (0xffd6a458).withAlpha (0.90f * alpha));
        g.drawRoundedRectangle (cx - w * 0.5f, floorY - h, w, h, 3.0f * scale, 1.2f);

        // Conectores XLR/TRS + LED ambar
        g.setColour (juce::Colour (0xff0c0a08).withAlpha (alpha));
        g.fillEllipse (cx - w * 0.32f, floorY - h * 0.66f, 7.0f * scale, 7.0f * scale);
        if (mainStereo)
            g.fillEllipse (cx - w * 0.14f, floorY - h * 0.66f, 7.0f * scale, 7.0f * scale);

        g.setColour (juce::Colour (0xffffc866).withAlpha (0.95f * alpha));
        g.fillEllipse (cx + w * 0.28f, floorY - h * 0.64f, 4.5f * scale, 4.5f * scale);

        g.setColour (juce::Colour (0xffe8d9be).withAlpha (0.90f * alpha));
        g.setFont (juce::Font (juce::FontOptions (7.6f * std::clamp (scale, 0.8f, 1.15f)).withStyle ("Bold")));
        g.drawText ("DI", juce::Rectangle<float> (cx - 10.0f * scale, floorY - h, 24.0f * scale, h), juce::Justification::centred);
    }
    else if (sourceIdx == 8) // FRFR Cab (Mono = 1 wedge, MAIN STEREO = par estereo de wedges!)
    {
        const bool isBass15 = (monitorIdx == 1);
        const float w = (isBass15 ? 70.0f : 60.0f) * scale;
        const float h = (isBass15 ? 52.0f : 42.0f) * scale;
        if (mainStereo)
        {
            drawFrfrWedge (cx - 42.0f * scale, floorY, w * 0.90f, h * 0.92f, isBass15);
            drawFrfrWedge (cx + 42.0f * scale, floorY, w * 0.90f, h * 0.92f, isBass15);
        }
        else
        {
            drawFrfrWedge (cx, floorY, w, h, isBass15);
        }
    }
}

void Studio4MicStagePad::drawTipsOverlay (juce::Graphics& g, juce::Rectangle<float> area, int sourceIdx) const
{
    const float w = std::min (265.0f, area.getWidth() * 0.44f);
    const float h = 136.0f;
    juce::Rectangle<float> card (area.getRight() - w - 10.0f, area.getY() + 30.0f, w, h);

    g.setColour (juce::Colour (0xff1a130d).withAlpha (0.93f));
    g.fillRoundedRectangle (card, 6.0f);
    g.setColour (juce::Colour (0xffe5a94c));
    g.drawRoundedRectangle (card, 6.0f, 1.3f);

    static const std::array<juce::String, 9> titles {
        "TIPS: VOCALS (3 TECHNIQUES)",
        "TIPS: DRUMS (3 TECHNIQUES)",
        "TIPS: ENSEMBLE (3 TECHNIQUES)",
        "TIPS: MONITORS (3 TECHNIQUES)",
        "TIPS: GUITAR MONO (3 TECHNIQUES)",
        "TIPS: GUITAR STEREO (3 TECHNIQUES)",
        "TIPS: BASS AMP (3 TECHNIQUES)",
        "TIPS: LINE / DIRECT (NAM & SYNTHS)",
        "TIPS: FRFR CAB (MODELERS & RIGS)"
    };

    static const std::array<juce::String, 9> bodies {
        "1. Proximity Effect: Drag 1:MAIN closer for warm bass, farther for air.\n"
        "2. Clean Bloom: Raise ROOM ATTACK so Mics 2-4 swell behind consonants.\n"
        "3. Haas / Comb: Turn PHASE SAFE OFF + move FAR L/R for physical width.",

        "1. Bonham / Volcano: PHASE SAFE OFF + FAR L/R back + PAR CRUSH on Room.\n"
        "2. Transient-Safe Room: Raise ROOM ATTACK to keep snare punch dry.\n"
        "3. Psych Fan: Set Fan to ALL (or ROOM) in MED/FAST to swirl the whole kit.",

        "1. Synths & Keys: Use Ceiling Fan (ROOM / MAIN / ALL) for Leslie swirl.\n"
        "2. Bass Synth Safe: Keep 1:MAIN Mono + DE-MUD ON; Fan protects <115 Hz!\n"
        "3. Blumlein Stereo: Mute 1:MAIN and push 2:ROOM PAIR (Figure-8) wide.",

        "1. Swedien Synth Re-Mic: Play synths thru Altec 604 or NS-10M in room.\n"
        "2. Natural Cone Glue: Run synth buses or pads thru Altec/NS-10 for analog cohesion.\n"
        "3. Wide Monitors: Open 2:ROOM PAIR + LINK 3+4 for lush cedar air.",

        "1. On-Axis vs Off-Axis: Drag 1:MAIN sideways to soften speaker cone bite.\n"
        "2. Haas Wall: PHASE SAFE OFF, 1:MAIN Left + 4:FAR R at ~16 ms distance.\n"
        "3. Comb Phaser: Put 2:ROOM PAIR close (~2.5 ms) with PHASE SAFE OFF.",

        "1. Dual Cab Wall: MAIN STEREO X-Y centered + 2:ROOM PAIR wide.\n"
        "2. Shoegaze Bloom: Raise ROOM ATTACK + Ceiling Fan MED + Chamber 8.\n"
        "3. Precision Move: Hold SHIFT while dragging a stand to lock X or Y axis.",

        "1. Sub Anchor: Keep 1:MAIN Mono close/center + El Gringo NY 60 Hz boost.\n"
        "2. Wide Top Safe: DE-MUD ON keeps subs mono while room opens mids.\n"
        "3. Re-Amp Bass Synth: Drive El British 73 + El Rayo 76 into cedar wood.",

        "1. Zero Double-Cab: Full 20Hz-20kHz path for NAM/IR captures & synths.\n"
        "2. Mono or Stereo: Toggle MAIN STEREO to match your pedalboard output.\n"
        "3. Console Only: Turn ROOM OFF for pure El British 73 / El Gringo NY + Chambers.",

        "1. Real Floor Wedge: Adds 12\" Guitar / 15\" Bass / Flat cab projection.\n"
        "2. Stereo FRFR Rig: Turn MAIN STEREO ON for dual stereo FRFR wedges.\n"
        "3. Off-Axis Soften: Drag 1:MAIN sideways to tame digital fizz smoothly."
    };

    const size_t idx = static_cast<size_t> (std::clamp (sourceIdx, 0, 8));
    auto inner = card.reduced (9.0f, 7.0f);

    g.setColour (juce::Colour (0xfff4c370));
    g.setFont (juce::Font (juce::FontOptions (9.4f).withStyle ("Bold")));
    g.drawText (titles[idx], inner.removeFromTop (15.0f), juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xffe8dcc6));
    g.setFont (juce::Font (juce::FontOptions (8.7f)));
    g.drawFittedText (bodies[idx], inner.toNearestInt(), juce::Justification::topLeft, 9);
}

void Studio4MicStagePad::resized()
{
    const int fanW = std::clamp (getWidth() / 4, 136, 210);
    const int fanH = std::clamp (getHeight() / 7, 44, 64);
    fanOverlay.setBounds ((getWidth() - fanW) / 2, 18, fanW, fanH);
}

void Studio4MicStagePad::renderStageScene (juce::Graphics& g, int cw, int ch)
{
    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);

    g.fillAll (juce::Colour (0xff1a1511));

    auto area = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (cw), static_cast<float> (ch)).reduced (2.0f);
    const bool roomIsOn   = loadP (pRoomOn) >= 0.5f;
    const int modeIdx     = static_cast<int> (loadP (pMode));
    const int roomIdx     = std::clamp (static_cast<int> (loadP (pRoom)), 0, 2);
    const int wallsLive   = static_cast<int> (loadP (pWalls));
    const int sourceIdx   = static_cast<int> (loadP (pSource));
    const int monitorIdx  = static_cast<int> (loadP (pMonitorType));
    const bool phaseOk    = loadP (pPhaseAlign) >= 0.5f;
    const bool mainStereo = loadP (pMainStereo) >= 0.5f;
    const float pairW     = loadP (pPairSpread);

    juce::Path clip;
    clip.addRoundedRectangle (area, 6.0f);
    g.saveState();
    g.reduceClipRegion (clip);

    const int targetW = std::max (1, static_cast<int> (std::round (area.getWidth())));
    const int targetH = std::max (1, static_cast<int> (std::round (area.getHeight())));
    const auto& roomBgImg = assets->getOrCreateStageRoomBg (roomIdx, wallsLive, targetW, targetH);

    if (roomBgImg.isValid())
    {
        g.drawImage (roomBgImg, area, juce::RectanglePlacement::stretchToFit);
        const float dimAlpha = ! roomIsOn ? 0.72f : (wallsLive ? 0.08f : 0.30f);
        g.setColour (juce::Colour (0xff140e09).withAlpha (dimAlpha));
        g.fillRect (area);
    }
    else
    {
        juce::ColourGradient wood (roomIdx == 2 ? juce::Colour (0xff3d2414) : (roomIdx == 0 ? juce::Colour (0xff4a311e) : juce::Colour (0xff2e1c11)),
                                   area.getTopLeft(), juce::Colour (0xff170f0a), area.getBottomRight(), false);
        g.setGradientFill (wood);
        g.fillRect (area);
    }

    const float stageAlpha = roomIsOn ? 1.0f : 0.35f;

    const float srcFloorX = area.getCentreX();
    const bool isCabinetSource = (sourceIdx >= 4);
    const bool isCanyon  = (roomIdx == 1);
    const bool isVolcano = (roomIdx == 2);

    float floorRatio = 0.70f;
    if (isCanyon)
        floorRatio = isCabinetSource ? 0.725f : 0.735f;
    else if (isVolcano)
        floorRatio = isCabinetSource ? 0.635f : 0.645f;
    else
        floorRatio = isCabinetSource ? 0.690f : 0.700f;

    const float srcFloorY = area.getY() + area.getHeight() * floorRatio;
    const float roomScale = isCanyon ? 0.88f : (isVolcano ? 0.68f : 1.04f);

    const int clampedSrc = std::clamp (sourceIdx, 0, 8);
    if (clampedSrc != 7 && clampedSrc != 8)
    {
        g.setColour (juce::Colours::black.withAlpha (0.48f * stageAlpha));
        g.fillEllipse (srcFloorX - 66.0f * roomScale, srcFloorY - 7.0f, 132.0f * roomScale, 16.0f);
    }
    if (clampedSrc < 7)
    {
        const auto& srcImg = assets->getSourceImage (clampedSrc);
        if (srcImg.isValid())
        {
            static constexpr std::array<float, 7> srcHeightRatios { 0.33f, 0.36f, 0.37f, 0.31f, 0.17f, 0.23f, 0.29f };
            const float drawH  = area.getHeight() * srcHeightRatios[static_cast<size_t> (clampedSrc)] * roomScale;
            const float aspect = static_cast<float> (srcImg.getWidth()) / std::max (1.0f, static_cast<float> (srcImg.getHeight()));
            const float drawW  = drawH * aspect;
            float yNudge = isCabinetSource ? 6.0f : 8.0f;
            if (clampedSrc == 5)
                yNudge += drawH * 0.16f;

            juce::Rectangle<float> srcDest (srcFloorX - drawW * 0.5f, srcFloorY - drawH + yNudge, drawW, drawH);
            g.setOpacity (stageAlpha);
            g.drawImage (srcImg, srcDest, juce::RectanglePlacement::stretchToFit);
            g.setOpacity (1.0f);
        }
        else if (clampedSrc >= 4)
        {
            drawAmpFallback (g, srcFloorX, srcFloorY + 12.0f, clampedSrc, monitorIdx, mainStereo, roomScale, stageAlpha);
        }
    }
    else if (clampedSrc == 7) // Line / Direct (proporcion compacta realista de caja DI sobre el piso)
    {
        const auto& lineImg = assets->getLineDirectImage();
        if (lineImg.isValid())
        {
            const float drawH  = area.getHeight() * 0.068f * roomScale;
            const float aspect = static_cast<float> (lineImg.getWidth()) / std::max (1.0f, static_cast<float> (lineImg.getHeight()));
            const float drawW  = drawH * aspect;
            g.setColour (juce::Colours::black.withAlpha (0.44f * stageAlpha));
            g.fillEllipse (srcFloorX - drawW * 0.48f, srcFloorY + 1.0f, drawW * 0.96f, 7.0f);
            juce::Rectangle<float> dest (srcFloorX - drawW * 0.5f, srcFloorY - drawH + 5.0f, drawW, drawH);
            g.setOpacity (stageAlpha);
            g.drawImage (lineImg, dest, juce::RectanglePlacement::stretchToFit);
            g.setOpacity (1.0f);
        }
        else
        {
            g.setColour (juce::Colours::black.withAlpha (0.42f * stageAlpha));
            g.fillEllipse (srcFloorX - 28.0f * roomScale, srcFloorY - 1.0f, 56.0f * roomScale, 8.0f);
            drawAmpFallback (g, srcFloorX, srcFloorY + 8.0f, 7, monitorIdx, mainStereo, roomScale * 0.62f, stageAlpha);
        }
    }
    else if (clampedSrc == 8) // FRFR Cab (1 cab en Mono, 2 gabinetes lado a lado en MAIN STEREO!)
    {
        const bool isBass15 = (monitorIdx == 1);
        const auto& frfrImg = isBass15
            ? (assets->getFrfrBassImage().isValid() ? assets->getFrfrBassImage() : assets->getFrfrGuitarImage())
            : (assets->getFrfrGuitarImage().isValid() ? assets->getFrfrGuitarImage() : assets->getFrfrBassImage());
        if (frfrImg.isValid())
        {
            const float drawH  = area.getHeight() * (isBass15 ? 0.24f : 0.20f) * roomScale;
            const float aspect = static_cast<float> (frfrImg.getWidth()) / std::max (1.0f, static_cast<float> (frfrImg.getHeight()));
            const float drawW  = drawH * aspect;
            auto drawOneFrfr = [&] (float cxPos, float dw, float dh)
            {
                g.setColour (juce::Colours::black.withAlpha (0.44f * stageAlpha));
                g.fillEllipse (cxPos - dw * 0.48f, srcFloorY - 3.5f, dw * 0.96f, 10.5f);
                g.setOpacity (stageAlpha);
                g.drawImage (frfrImg, juce::Rectangle<float> (cxPos - dw * 0.5f, srcFloorY - dh + 5.0f, dw, dh),
                             juce::RectanglePlacement::stretchToFit);
                g.setOpacity (1.0f);
            };
            if (mainStereo)
            {
                const float gapX = drawW * 0.62f;
                drawOneFrfr (srcFloorX - gapX, drawW * 0.92f, drawH * 0.92f);
                drawOneFrfr (srcFloorX + gapX, drawW * 0.92f, drawH * 0.92f);
            }
            else
            {
                drawOneFrfr (srcFloorX, drawW, drawH);
            }
        }
        else
        {
            g.setColour (juce::Colours::black.withAlpha (0.46f * stageAlpha));
            g.fillEllipse (srcFloorX - 66.0f * roomScale, srcFloorY - 7.0f, 132.0f * roomScale, 16.0f);
            drawAmpFallback (g, srcFloorX, srcFloorY + 12.0f, 8, monitorIdx, mainStereo, roomScale, stageAlpha);
        }
    }

    static const std::array<juce::String, 9> srcLabels {
        "SOURCE: VOCALS", "SOURCE: DRUMS", "SOURCE: ENSEMBLE", "MONITORS",
        "GUITAR CAB (MONO)", "GUITAR CAB (STEREO)", "BASS AMP (LOW END)",
        "LINE / DIRECT", "FRFR CAB"
    };
    juce::String srcLbl = srcLabels[static_cast<size_t> (clampedSrc)];
    if (clampedSrc == 3)
        srcLbl = (monitorIdx == 0 ? "MONITORS: ALTEC" : (monitorIdx == 1 ? "MONITORS: NS-10" : "MONITORS: JBL PA"));
    else if (clampedSrc == 7)
        srcLbl = mainStereo ? "LINE / DIRECT (ST)" : "LINE / DIRECT (MONO)";
    else if (clampedSrc == 8)
        srcLbl = (monitorIdx == 0 ? "FRFR: GUITAR 12\"" : (monitorIdx == 1 ? "FRFR: BASS 15\"" : "FRFR: STUDIO FLAT"));



    if (linkAirDecca && roomIsOn)
    {
        if (loadP (pMicGain[2]) > 0.005f && loadP (pMicGain[3]) > 0.005f)
        {
            const auto p3 = getStandBasePos (2, area);
            const auto p4 = getStandBasePos (3, area);
            g.setColour (juce::Colour (0xff8fc7e8).withAlpha (0.52f));
            float dash[2] = { 4.0f, 4.0f };
            g.drawDashedLine (juce::Line<float> (p3, p4), dash, 2, 1.3f);
        }
    }

    std::array<int, 4> order { 0, 1, 2, 3 };
    std::sort (order.begin(), order.end(), [this] (int a, int b)
    {
        return loadP (pMicY[static_cast<size_t> (a)]) < loadP (pMicY[static_cast<size_t> (b)]);
    });

    static const std::array<juce::String, 4> baseNames { "MAIN", "ROOM PAIR", "FAR L", "FAR R" };
    static const std::array<juce::Colour, 4> cols {
        juce::Colour (0xfff2b24c),
        juce::Colour (0xffe07a52),
        juce::Colour (0xff8fc7e8),
        juce::Colour (0xfff5ebd6)
    };

    std::uint8_t effectiveMask = processor.getSoloMask();
    if (modeIdx == 0) effectiveMask &= static_cast<std::uint8_t> (~0x01u);
    const bool anySolo = (effectiveMask != 0);

    std::array<juce::Rectangle<float>, 4> placedTagRects {};
    int placedTagCount = 0;

    for (int idx : order)
    {
        const auto uIdx  = static_cast<size_t> (idx);
        const float gain = loadP (pMicGain[uIdx]);
        const bool mutedBySolo   = anySolo && (((effectiveMask >> idx) & 0x01u) == 0);
        const bool mutedByReverb = (modeIdx == 0 && idx == 0);

        if (gain <= 0.005f || mutedBySolo || mutedByReverb)
            continue;

        const auto base   = getStandBasePos (idx, area);
        const float sc    = getStandScale (idx);
        const float vh    = getStandVisualHeight (idx, sc);

        const float mx    = loadP (pMicX[uIdx]);
        const float my    = loadP (pMicY[uIdx]);
        const float distM = AcousticEngine::computeStandDistanceMeters (roomIdx, mx, my);
        const float alpha = stageAlpha;
        const auto col    = cols[uIdx];
        const bool active = (idx == selectedStand || idx == hoveredStand) && roomIsOn;

        const float haloRx = (active ? 24.0f : 18.0f) * sc;
        const float haloRy = (active ? 8.0f  : 5.8f)  * sc;

        g.setColour (juce::Colours::black.withAlpha (0.55f * alpha));
        g.fillEllipse (base.x - 15.0f * sc, base.y - 4.0f * sc, 30.0f * sc, 9.0f * sc);

        g.setColour (col.withAlpha ((active ? 0.30f : 0.14f) * alpha));
        g.fillEllipse (base.x - haloRx, base.y - haloRy, haloRx * 2.0f, haloRy * 2.0f);
        g.setColour (col.withAlpha ((active ? 0.95f : 0.58f) * alpha));
        g.drawEllipse (base.x - haloRx, base.y - haloRy, haloRx * 2.0f, haloRy * 2.0f, active ? 1.8f : 1.1f);

        juce::Image mImg;
        float widthStretch = 1.0f;
        if (idx == 0)
        {
            mImg = assets->micImgs[static_cast<size_t> (mainStereo ? 1 : 0)];
        }
        else if (idx == 1)
        {
            const int micSpriteIdx = (pairW < 0.08f) ? 0 : 2;
            mImg = assets->micImgs[static_cast<size_t> (micSpriteIdx)];
            widthStretch = (pairW < 0.08f) ? 0.92f : juce::jmap (pairW, 0.08f, 1.5f, 0.68f, 1.32f);
        }
        else if (idx == 2)
        {
            mImg = assets->farMicImgs[0].isValid() ? assets->farMicImgs[0] : assets->micImgs[0];
        }
        else
        {
            mImg = assets->farMicImgs[1].isValid() ? assets->farMicImgs[1] : assets->micImgs[0];
        }

        if (mImg.isValid())
        {
            const float aspect = static_cast<float> (mImg.getWidth()) / std::max (1.0f, static_cast<float> (mImg.getHeight()));
            const float drawW  = vh * aspect * widthStretch;
            juce::Rectangle<float> dest (base.x - drawW * 0.5f, base.y - vh + 4.0f * sc, drawW, vh);

            g.setOpacity (alpha);
            g.drawImage (mImg, dest, juce::RectanglePlacement::stretchToFit);
            g.setOpacity (1.0f);
        }

        juce::String tag = juce::String (idx + 1) + ":" + baseNames[uIdx];
        if (idx == 0) tag += (mainStereo ? " X-Y" : " MONO");
        tag += " " + juce::String (distM, 1) + "m";

        auto tagRect = getStandTagRect (idx, area);
        const float nudgeStep = (idx <= 1) ? 16.5f : -16.5f;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            bool hit = false;
            for (int p = 0; p < placedTagCount; ++p)
            {
                if (tagRect.expanded (2.0f, 1.0f).intersects (placedTagRects[static_cast<size_t> (p)]))
                {
                    hit = true;
                    break;
                }
            }
            if (! hit) break;

            const float nextY = tagRect.getY() + nudgeStep;
            if (nextY >= area.getY() + 25.0f && nextY + tagRect.getHeight() <= area.getBottom() - 6.0f)
                tagRect.setY (nextY);
            else
                tagRect.setY (std::clamp (tagRect.getY() - nudgeStep, area.getY() + 25.0f, area.getBottom() - tagRect.getHeight() - 6.0f));
        }
        if (placedTagCount < 4)
            placedTagRects[static_cast<size_t> (placedTagCount++)] = tagRect;

        g.setColour (juce::Colour (0xff120d0a).withAlpha ((active ? 0.92f : 0.86f) * stageAlpha));
        g.fillRoundedRectangle (tagRect, 3.0f);
        g.setColour (col.withAlpha (active ? 1.0f : 0.78f * alpha));
        g.drawRoundedRectangle (tagRect, 3.0f, active ? 1.35f : 0.85f);
        g.setFont (juce::Font (juce::FontOptions (8.4f).withStyle ("Bold")));
        g.drawText (tag, tagRect.toNearestInt(), juce::Justification::centred);
    }

    if (roomIsOn)
    {
        const int hudStand = (modeIdx == 0 && selectedStand == 0) ? 1 : selectedStand;
        const auto uHud = static_cast<size_t> (hudStand);
        const float selX = loadP (pMicX[uHud]);
        const float selY = loadP (pMicY[uHud]);
        const float selDist = AcousticEngine::computeStandDistanceMeters (roomIdx, selX, selY);

        juce::String panStr = "CENTER";
        const int panPct = std::clamp (static_cast<int> (std::round (std::abs (selX) * 100.0f)), 0, 100);
        if (selX < -0.02f && panPct > 0) panStr = juce::String (panPct) + "% L";
        else if (selX > 0.02f && panPct > 0) panStr = juce::String (panPct) + "% R";

        juce::Rectangle<float> hud (area.getRight() - 190.0f, area.getBottom() - 42.0f, 182.0f, 35.0f);
        g.setColour (juce::Colour (0xff120d09).withAlpha (0.88f));
        g.fillRoundedRectangle (hud, 4.0f);
        g.setColour (cols[uHud].withAlpha (0.85f));
        g.drawRoundedRectangle (hud, 4.0f, 1.0f);

        g.setFont (juce::Font (juce::FontOptions (8.6f).withStyle ("Bold")));
        g.drawText ("SELECTED: " + juce::String (hudStand + 1) + ":" + baseNames[uHud],
                    hud.reduced (7.0f, 3.0f).removeFromTop (14.0f), juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffe8dcc6));
        g.drawText ("DIST: " + juce::String (selDist, 1) + "m  |  PAN: " + panStr,
                    hud.reduced (7.0f, 3.0f).removeFromBottom (14.0f), juce::Justification::centredLeft);
    }

    // Opcion A: Etiqueta de Fuente en la esquina inferior izquierda (espejando el HUD SELECTED)
    {
        const juce::Rectangle<float> srcHud (area.getX() + 8.0f, area.getBottom() - 28.0f, 154.0f, 21.0f);
        g.setColour (juce::Colour (0xff120d09).withAlpha (0.88f * stageAlpha));
        g.fillRoundedRectangle (srcHud, 4.0f);
        g.setColour (juce::Colour (0xffe5a94c).withAlpha (0.82f * stageAlpha));
        g.drawRoundedRectangle (srcHud, 4.0f, 1.0f);
        g.setColour (juce::Colour (0xfff5ebd6).withAlpha (0.96f * stageAlpha));
        g.setFont (juce::Font (juce::FontOptions (8.6f).withStyle ("Bold")));
        g.drawText (srcLbl, srcHud.toNearestInt(), juce::Justification::centred);
    }

    if (showTipsOverlay)
        drawTipsOverlay (g, area, sourceIdx);

    g.restoreState();

    g.setColour ((roomIsOn && wallsLive) ? juce::Colour (0xffd9a04a) : juce::Colour (0xff5c4f41));
    g.drawRoundedRectangle (area, 6.0f, (roomIsOn && wallsLive) ? 2.0f : 1.4f);

    auto topBar = area.reduced (8.0f).removeFromTop (16.0f);
    g.setColour (juce::Colour (0xff140f0b).withAlpha (0.85f));
    g.fillRoundedRectangle (topBar.expanded (4.0f, 2.0f), 3.0f);

    g.setColour (juce::Colour (0xfff4d08c).withAlpha (roomIsOn ? 1.0f : 0.55f));
    g.setFont (juce::Font (juce::FontOptions (9.8f).withStyle ("Bold")));
    juce::String roomTitle = (roomIdx == 0 ? "STUDIO A (SHANGRI-LA)" : ((roomIdx == 1) ? "STUDIO B (CANYON)" : "VOLCANO (20m)"));
    roomTitle += (wallsLive ? "  |  LIVE WOOD" : "  |  TIGHT");
    if (modeIdx == 0) roomTitle += "  |  100% WET";
    g.drawText (roomTitle, topBar, juce::Justification::centredLeft);

    if (! roomIsOn)
    {
        g.setColour (juce::Colour (0xffc99e6b));
        g.drawText ("ROOM BYPASSED", topBar, juce::Justification::centredRight);
    }
    else
    {
        g.setColour (phaseOk ? juce::Colour (0xff8ce08e) : juce::Colour (0xffe8a94c));
        g.drawText (phaseOk ? "[OK] PHASE LOCKED" : "[!] FREE DELAY", topBar, juce::Justification::centredRight);
    }

}

void Studio4MicStagePad::rebuildStageStaticCache (int w, int h)
{
    const int cw = std::max (1, w);
    const int ch = std::max (1, h);
    constexpr int retinaScale = 2;

    // Reutiliza el buffer 2x existente (0 realocaciones de 3-10 MB al mover parametros!)
    if (! stageStaticCache.isValid() || stageStaticW != cw || stageStaticH != ch)
        stageStaticCache = juce::Image (juce::Image::RGB, cw * retinaScale, ch * retinaScale, false);

    juce::Graphics g (stageStaticCache);
    g.addTransform (juce::AffineTransform::scale (static_cast<float> (retinaScale)));
    renderStageScene (g, cw, ch);

    stageStaticW = cw;
    stageStaticH = ch;
    stageStaticDirty = false;
}

void Studio4MicStagePad::paint (juce::Graphics& g)
{
    const int w = getWidth();
    const int h = getHeight();
    if (w <= 0 || h <= 0) return;

    // Durante arrastre de mics: dibujo GPU directo a 60 Hz sin reconstruir cache 2x ni ser recortado por el Fan!
    if (isDragging)
    {
        renderStageScene (g, w, h);
        return;
    }

    // Nunca muta lastSnapshot aqui: evita que el repaint recortado de 20 Hz del ventilador robe cambios de mics!
    if (stageStaticDirty || ! stageStaticCache.isValid() || stageStaticW != w || stageStaticH != h)
        rebuildStageStaticCache (w, h);

    // Blit unico 2x recortado automaticamente por CoreGraphics al dirtyRect (ej. ~158x46 bajo el ventilador!)
    g.drawImage (stageStaticCache, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}

void Studio4MicStagePad::mouseMove (const juce::MouseEvent& e)
{
    auto area = getLocalBounds().toFloat().reduced (2.0f);
    float dist = 0.0f;
    const int nearest = findTargetStand (e.position, area, dist, true);
    const int newHover = (dist < 40.0f) ? nearest : -1;

    if (newHover != hoveredStand)
    {
        hoveredStand = newHover;
        stageStaticDirty = true;
        setMouseCursor (hoveredStand >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void Studio4MicStagePad::mouseExit (const juce::MouseEvent&)
{
    if (hoveredStand != -1) { hoveredStand = -1; stageStaticDirty = true; repaint(); }
    if (! isDragging) setMouseCursor (juce::MouseCursor::NormalCursor);
}

void Studio4MicStagePad::mouseDown (const juce::MouseEvent& e)
{
    auto area = getLocalBounds().toFloat().reduced (2.0f);
    float dist = 0.0f;
    const int target = findTargetStand (e.position, area, dist, true);
    if (dist >= 1e8f) return;

    setSelectedStand (target);
    isDragging = true;
    beginDragGesture (selectedStand);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);

    const auto currentBase = getStandBasePos (selectedStand, area);
    dragStartBase = currentBase;
    dragAxisLock = 0;
    if (dist < 48.0f)
        dragOffset = currentBase - e.position;
    else
    {
        dragOffset = { 0.0f, 0.0f };
        dragStartBase = e.position;
        updateStandFromBasePoint (selectedStand, e.position, area);
    }
    repaint();
}

void Studio4MicStagePad::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto area = getLocalBounds().toFloat().reduced (2.0f);
    float dist = 0.0f;
    const int nearest = findTargetStand (e.position, area, dist, true);
    if (dist < 48.0f)
    {
        setSelectedStand (nearest);
        centerStand (nearest);
    }
}

void Studio4MicStagePad::mouseDrag (const juce::MouseEvent& e)
{
    if (! isDragging) return;
    auto area = getLocalBounds().toFloat().reduced (2.0f);
    auto targetBase = e.position + dragOffset;

    if (e.mods.isShiftDown())
    {
        const float dx = std::abs (targetBase.x - dragStartBase.x);
        const float dy = std::abs (targetBase.y - dragStartBase.y);
        if (dragAxisLock == 0 && (dx > 4.0f || dy > 4.0f))
            dragAxisLock = (dx >= dy) ? 1 : 2;
        if (dragAxisLock == 1)      targetBase.y = dragStartBase.y;
        else if (dragAxisLock == 2) targetBase.x = dragStartBase.x;
    }
    else
    {
        dragAxisLock = 0;
    }

    updateStandFromBasePoint (selectedStand, targetBase, area);
}

void Studio4MicStagePad::mouseUp (const juce::MouseEvent& e)
{
    isDragging = false;
    dragAxisLock = 0;
    endDragGesture();
    lastSnapshot = captureSnapshot();
    snapshotInitialized = true;
    stageStaticDirty = true;
    repaint();
    mouseMove (e);
}

void Studio4MicStagePad::updateStandFromBasePoint (int idx, juce::Point<float> targetBase, juce::Rectangle<float> area)
{
    const int roomIdx = std::clamp (static_cast<int> (loadP (pRoom)), 0, 2);
    const float yTopRatio  = (roomIdx == 2) ? 0.65f : 0.75f;
    const float yBotPad    = (roomIdx == 2) ? 12.0f : 14.0f;
    const float backHalfW  = (roomIdx == 2) ? 0.18f : ((roomIdx == 1) ? 0.19f : 0.30f);
    const float frontHalfW = (roomIdx == 1) ? 0.30f : 0.43f;

    const float yTop = area.getY() + area.getHeight() * yTopRatio;
    const float yBot = area.getBottom() - yBotPad;

    const float normY = juce::jlimit (0.0f, 1.0f, (targetBase.y - yTop) / std::max (1.0f, yBot - yTop));
    const float halfW = juce::jmap (normY, 0.0f, 1.0f, area.getWidth() * backHalfW, area.getWidth() * frontHalfW);
    float normX = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * ((targetBase.x - area.getCentreX()) / std::max (1.0f, halfW)));

    if (snapToCenter && std::abs (normX - 0.5f) < 0.032f)
        normX = 0.5f;

    const juce::String pfx = "mic" + juce::String (idx + 1);
    if (auto* pX = apvts.getParameter (pfx + "X")) pX->setValueNotifyingHost (normX);
    if (auto* pY = apvts.getParameter (pfx + "Y")) pY->setValueNotifyingHost (normY);

    if (linkAirDecca && (idx == 2 || idx == 3))
    {
        const int partner = (idx == 2) ? 3 : 2;
        const juce::String partnerPfx = "mic" + juce::String (partner + 1);
        if (auto* ppX = apvts.getParameter (partnerPfx + "X")) ppX->setValueNotifyingHost (1.0f - normX);
        if (auto* ppY = apvts.getParameter (partnerPfx + "Y")) ppY->setValueNotifyingHost (normY);
    }

    lastSnapshot = captureSnapshot();
    snapshotInitialized = true;
    if (! isDragging)
        stageStaticDirty = true;
    repaint();
}

//==============================================================================
// BenBocazStudioProEditor
//==============================================================================
BenBocazStudioProEditor::BenBocazStudioProEditor (BenBocazStudioProProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), vuMeter (p), roomPad (p),
      fanControlPill (p.apvts),
      eqHpfKnob      (p.apvts),
      eqLowDualKnob  (p.apvts, "LOW",  "Hz", "eqLow",  "eqLowFreq",  { "35", "60", "110", "220", "300" }),
      eqMidDualKnob  (p.apvts, "MID",  "Hz", "eqMid",  "eqMidFreq",  { "360", "700", "1.6k", "3.2k", "4.8k" }),
      eqHighDualKnob (p.apvts, "HIGH", "Hz", "eqHigh", "eqHighFreq", { "8k", "10k", "12k", "16k", "20k" })
{
    setOpaque (true);
    setLookAndFeel (&rusticLAF);
    canvasRoot.onPaint = [this] (juce::Graphics& g)
    {
        const int logH = (viewMode == EditorViewMode::Rack) ? 470 : 790;
        const auto& bgImg = assets->getOrCreateEditorBg (1260, logH, viewMode);
        g.drawImage (bgImg, juce::Rectangle<float> (0.0f, 0.0f, 1260.0f, static_cast<float> (logH)), juce::RectanglePlacement::stretchToFit);
    };
    canvasRoot.setBounds (0, 0, 1260, 790);
    addAndMakeVisible (canvasRoot);

    pMode       = audioProcessor.apvts.getRawParameterValue ("mode");
    pSource     = audioProcessor.apvts.getRawParameterValue ("source");
    pRoom       = audioProcessor.apvts.getRawParameterValue ("room");
    pRoomOn     = audioProcessor.apvts.getRawParameterValue ("roomOn");
    pVocalModOn = audioProcessor.apvts.getRawParameterValue ("vocalModOn");
    pFanSpeed   = audioProcessor.apvts.getRawParameterValue ("fanSpeed");
    pFanTarget  = audioProcessor.apvts.getRawParameterValue ("fanTarget");
    pFanReverse = audioProcessor.apvts.getRawParameterValue ("fanReverse");
    pChamberType = audioProcessor.apvts.getRawParameterValue ("chamberType");
    pEqSlotOn[0]   = audioProcessor.apvts.getRawParameterValue ("eqOn");
    pEqSlotType[0] = audioProcessor.apvts.getRawParameterValue ("eqType");
    for (int m = 2; m <= 4; ++m)
    {
        const auto sIdx = static_cast<size_t> (m - 1);
        const juce::String pfx = "eqMic" + juce::String (m);
        pEqSlotOn[sIdx]   = audioProcessor.apvts.getRawParameterValue (pfx + "On");
        pEqSlotType[sIdx] = audioProcessor.apvts.getRawParameterValue (pfx + "Type");
    }

    canvasRoot.addAndMakeVisible (vuMeter);
    canvasRoot.addAndMakeVisible (roomPad);

    roomPad.onSelectedStandChanged = [this] (int selIdx) { updateSelectedStandButtonsUI (selIdx); };

    presetLbl.setText ("PRESET", juce::dontSendNotification);
    presetLbl.setColour (juce::Label::textColourId, juce::Colour (0xffd8ba84));
    presetLbl.setFont (juce::Font (juce::FontOptions (9.4f).withStyle ("Bold")));
    canvasRoot.addAndMakeVisible (presetLbl);

    prevPresetBtn.onClick = [this] { stepPreset (-1); };
    nextPresetBtn.onClick = [this] { stepPreset (1); };
    presetMenuBtn.onClick = [this] { showPresetPackMenu(); };
    canvasRoot.addAndMakeVisible (prevPresetBtn);
    canvasRoot.addAndMakeVisible (presetBox);
    canvasRoot.addAndMakeVisible (nextPresetBtn);
    canvasRoot.addAndMakeVisible (presetMenuBtn);

    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
            selectPresetByMenuId (id);
    };

    const juce::String savedPresetPath = audioProcessor.apvts.state.getProperty ("currentPresetPath").toString();
    const int savedPresetIdx = static_cast<int> (audioProcessor.apvts.state.getProperty ("currentPreset", 0));
    rebuildPresetMenu (savedPresetPath, savedPresetIdx);

    abABtn.setClickingTogglesState (false);
    abBBtn.setClickingTogglesState (false);
    abABtn.onClick    = [this] { audioProcessor.selectAbSlot (0); updateAbButtonsUI(); };
    abBBtn.onClick    = [this] { audioProcessor.selectAbSlot (1); updateAbButtonsUI(); };
    abCopyBtn.onClick = [this] { audioProcessor.copyActiveAbToOther(); updateAbButtonsUI(); };
    canvasRoot.addAndMakeVisible (abABtn);
    canvasRoot.addAndMakeVisible (abBBtn);
    canvasRoot.addAndMakeVisible (abCopyBtn);

    undoBtn.onClick = [this] { audioProcessor.performUndo(); updateUndoRedoButtonsUI(); };
    redoBtn.onClick = [this] { audioProcessor.performRedo(); updateUndoRedoButtonsUI(); };
    canvasRoot.addAndMakeVisible (undoBtn);
    canvasRoot.addAndMakeVisible (redoBtn);

    const bool savedMono = static_cast<bool> (audioProcessor.apvts.state.getProperty ("monoCheck", false));
    monoCheckBtn.setToggleState (savedMono, juce::dontSendNotification);
    audioProcessor.setMonoCheck (savedMono);
    monoCheckBtn.onClick = [this]
    {
        const bool m = monoCheckBtn.getToggleState();
        audioProcessor.setMonoCheck (m);
        audioProcessor.apvts.state.setProperty ("monoCheck", m, nullptr);
    };
    canvasRoot.addAndMakeVisible (monoCheckBtn);

    const bool savedIoLock = static_cast<bool> (audioProcessor.apvts.state.getProperty ("ioLock", false));
    ioLockBtn.setToggleState (savedIoLock, juce::dontSendNotification);
    ioLockBtn.onClick = [this]
    {
        audioProcessor.apvts.state.setProperty ("ioLock", ioLockBtn.getToggleState(), nullptr);
    };
    canvasRoot.addAndMakeVisible (ioLockBtn);

    const bool savedSnap = static_cast<bool> (audioProcessor.apvts.state.getProperty ("snapCenter", true));
    snapCenterBtn.setToggleState (savedSnap, juce::dontSendNotification);
    roomPad.setSnapToCenter (savedSnap);
    snapCenterBtn.onClick = [this]
    {
        const bool st = snapCenterBtn.getToggleState();
        roomPad.setSnapToCenter (st);
        audioProcessor.apvts.state.setProperty ("snapCenter", st, nullptr);
    };
    canvasRoot.addAndMakeVisible (snapCenterBtn);

    const bool savedLink = static_cast<bool> (audioProcessor.apvts.state.getProperty ("link34", true));
    link34Btn.setToggleState (savedLink, juce::dontSendNotification);
    roomPad.setLinkAirDecca (savedLink);
    link34Btn.onClick = [this]
    {
        const bool st = link34Btn.getToggleState();
        roomPad.setLinkAirDecca (st);
        audioProcessor.apvts.state.setProperty ("link34", st, nullptr);
        updateEqSlotHeaderUI();
    };
    canvasRoot.addAndMakeVisible (link34Btn);

    centerSelBtn.onClick = [this] { roomPad.centerStand (roomPad.getSelectedStand()); };
    canvasRoot.addAndMakeVisible (centerSelBtn);

    hqModeBtn.onClick = [this] { updateHqModeButtonText(); };
    canvasRoot.addAndMakeVisible (hqModeBtn);

    tipsBtn.setClickingTogglesState (true);
    tipsBtn.onClick = [this] { roomPad.setShowTipsOverlay (tipsBtn.getToggleState()); };
    canvasRoot.addAndMakeVisible (tipsBtn);

    for (auto* vb : { &viewRackBtn, &viewStudioBtn, &viewStageBtn })
    {
        vb->getProperties().set ("consoleKeycap", true);
        vb->setColour (juce::TextButton::textColourOffId, juce::Colour (0xffc9bba6));
        vb->setColour (juce::TextButton::textColourOnId,  juce::Colour (0xfffff3dc));
    }
    viewRackBtn.onClick   = [this] { setViewMode (EditorViewMode::Rack); };
    viewStudioBtn.onClick = [this] { setViewMode (EditorViewMode::Studio); };
    viewStageBtn.onClick  = [this] { setViewMode (EditorViewMode::Stage); };
    canvasRoot.addAndMakeVisible (viewRackBtn);
    canvasRoot.addAndMakeVisible (viewStudioBtn);
    canvasRoot.addAndMakeVisible (viewStageBtn);

    rackRoomBtn.onClick = [this]
    {
        if (auto* p = audioProcessor.apvts.getParameter ("roomOn"))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (rackRoomBtn.getToggleState() ? 1.0f : 0.0f);
            p->endChangeGesture();
        }
        updateRackRoomStatusUI();
    };
    canvasRoot.addAndMakeVisible (rackRoomBtn);

    // Solo Multiple + Solo al unisono cuando LINK 3+4 esta activo
    auto setupSolo = [this] (juce::TextButton& b, int idx)
    {
        b.setClickingTogglesState (true);
        b.onClick = [this, idx]
        {
            std::uint8_t mask = audioProcessor.getSoloMask();
            if (link34Btn.getToggleState() && (idx == 2 || idx == 3))
            {
                const bool bothOn = ((mask & 0x0Cu) == 0x0Cu);
                if (bothOn) mask = static_cast<std::uint8_t> (mask & ~0x0Cu);
                else        mask = static_cast<std::uint8_t> (mask | 0x0Cu);
            }
            else
            {
                mask = static_cast<std::uint8_t> (mask ^ (1u << idx));
            }
            audioProcessor.setSoloMask (mask);
            updateSoloButtonsUI();
            roomPad.invalidateStage();
        };
        canvasRoot.addAndMakeVisible (b);
    };
    setupSolo (solo1Btn, 0);
    setupSolo (solo2Btn, 1);
    setupSolo (solo3Btn, 2);
    setupSolo (solo4Btn, 3);

    canvasRoot.addAndMakeVisible (phaseAlignBtn);
    canvasRoot.addAndMakeVisible (phaseInvBtn);
    canvasRoot.addAndMakeVisible (vocalModBtn);
    fanRevBtn.onClick = [this]
    {
        if (auto* revParam = audioProcessor.apvts.getParameter ("fanReverse"))
        {
            const bool cur  = pFanReverse != nullptr && pFanReverse->load (std::memory_order_relaxed) >= 0.5f;
            const bool next = ! cur;
            revParam->beginChangeGesture();
            revParam->setValueNotifyingHost (next ? 1.0f : 0.0f);
            revParam->endChangeGesture();
            const int spd = pFanSpeed != nullptr ? static_cast<int> (pFanSpeed->load (std::memory_order_relaxed)) : 0;
            updateFanReverseUI (next, spd);
        }
    };
    canvasRoot.addAndMakeVisible (fanRevBtn);

    fanTargetBtn.setClickingTogglesState (false);
    fanTargetBtn.onClick = [this]
    {
        if (auto* tgtParam = audioProcessor.apvts.getParameter ("fanTarget"))
        {
            const int cur  = pFanTarget != nullptr ? static_cast<int> (pFanTarget->load (std::memory_order_relaxed)) : 0;
            const int next = (cur + 1) % 3;
            tgtParam->beginChangeGesture();
            tgtParam->setValueNotifyingHost (tgtParam->convertTo0to1 (static_cast<float> (next)));
            tgtParam->endChangeGesture();
            const int spd = pFanSpeed != nullptr ? static_cast<int> (pFanSpeed->load (std::memory_order_relaxed)) : 0;
            updateFanTargetUI (next, spd);
        }
    };
    canvasRoot.addAndMakeVisible (fanTargetBtn);

    canvasRoot.addAndMakeVisible (fanControlPill);
    canvasRoot.addAndMakeVisible (roomDeMudBtn);
    canvasRoot.addAndMakeVisible (mainStereoBtn);
    canvasRoot.addAndMakeVisible (roomOnBtn);
    canvasRoot.addAndMakeVisible (chamberOnBtn);
    canvasRoot.addAndMakeVisible (eqOnBtn);
    canvasRoot.addAndMakeVisible (compOnBtn);
    canvasRoot.addAndMakeVisible (compScLinkBtn);
    canvasRoot.addAndMakeVisible (compScFiltBtn);
    canvasRoot.addAndMakeVisible (parCompOnBtn);

    vuModeBtn.onClick = [this]
    {
        const bool next = ! vuMeter.isShowingGainReduction();
        vuMeter.setShowGainReduction (next);
        vuModeBtn.setButtonText (next ? "VU: GR" : "VU: OUT");
    };
    canvasRoot.addAndMakeVisible (vuModeBtn);

    loadIRBtn.onClick = [this] { openIRFileChooser(); };
    canvasRoot.addAndMakeVisible (loadIRBtn);

    lastIrName = audioProcessor.getLoadedIRName();
    irNameLbl.setText (lastIrName, juce::dontSendNotification);
    irNameLbl.setJustificationType (juce::Justification::centredLeft);
    irNameLbl.setColour (juce::Label::textColourId, juce::Colour (0xffc9b99e));
    irNameLbl.setFont (juce::Font (juce::FontOptions (9.5f)));
    canvasRoot.addAndMakeVisible (irNameLbl);

    setupCombo (modeBox,      { "Reverb", "Re-Mic" }, modeLbl, "MODE");
    setupCombo (chainBox,     { "EQ-Comp -> Room/Ch", "Comp-EQ -> Room/Ch", "Room -> EQ-Comp-Ch", "Room -> Comp-EQ-Ch", "Room/Ch -> Comp-EQ" }, chainLbl, "ROUTING");
    setupCombo (vocalSrcBox,  { "Shure SM27", "Shure SM57", "Shure SM7B", "Generic LDC" }, vocalSrcLbl, "YOUR INPUT MIC");
    setupCombo (vocalTgtBox,  { "Sony C-800G", "Neumann TLM 103", "Aston Origin" }, vocalTgtLbl, "TARGET VOCAL MIC");
    setupCombo (sourceBox,    { "Vocals", "Drums", "Ensemble", "Monitors (Swedien)", "Guitar Cab (Mono)", "Guitar Cab (Stereo)", "Bass Amp (Low End)", "Line / Direct", "FRFR Cab" }, sourceLbl, "ROOM SOURCE");
    setupCombo (monitorBox,   { "Altec Main", "NS-10 Nearfield", "JBL PA Wedge" }, monitorLbl, "MONITOR SPEAKER");
    setupCombo (roomBox,      { "Studio A", "Studio B", "Volcano" }, roomLbl, "STUDIO ROOM");
    setupCombo (wallsBox,     { "Tight / Damped", "Live / Cedar" }, wallsLbl, "ROOM WALLS");
    setupCombo (eqTubeBox,    { "El British 73 (Class-A)", "El Gringo NY (Tube)", "El Gringo 55 (Punch)", "El Pulcro (Clean)" }, eqTubeLbl, "TUBE CIRCUIT");
    setupCombo (chamberBox,   { "Chamber 1 (Bright)", "Chamber 3 (Classic)", "Chamber 5 (Deep)", "Chamber 8 (Dense)", "Custom WAV IR" }, chamberLbl, "ECHO CHAMBER");
    setupCombo (eqTypeBox,    { "El British 73 (Warm)", "El Gringo NY (Tube)", "El Gringo 55 (Punch)", "El Pulcro (Clean)" }, eqTypeLbl, "EQ MODEL");
    setupCombo (compBox,      { "El Rayo 76 (FET)", "Pasadena 2A (Opto)", "Mastering Tube" }, compLbl, "COMP MODEL");
    setupCombo (parRouteBox,  { "All Bus", "Room Mics", "Chamber", "Main Mic" }, parRouteLbl, "PAR ROUTE");

    eqSlotMainBtn.onClick = [this] { setActiveEqSlot (0); };
    eqSlotMic2Btn.onClick = [this] { setActiveEqSlot (1); };
    eqSlotMic3Btn.onClick = [this] { setActiveEqSlot (2); };
    eqSlotMic4Btn.onClick = [this] { setActiveEqSlot (3); };
    canvasRoot.addAndMakeVisible (eqSlotMainBtn);
    canvasRoot.addAndMakeVisible (eqSlotMic2Btn);
    canvasRoot.addAndMakeVisible (eqSlotMic3Btn);
    canvasRoot.addAndMakeVisible (eqSlotMic4Btn);

    eqSlotInfoLbl.setJustificationType (juce::Justification::centredRight);
    eqSlotInfoLbl.setFont (juce::Font (juce::FontOptions (8.7f).withStyle ("Bold")));
    canvasRoot.addAndMakeVisible (eqSlotInfoLbl);

    eqOnBtn.onClick = [this]
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("On", eqOnBtn.getToggleState() ? 1.0f : 0.0f);
    };
    eqTypeBox.onChange = [this]
    {
        const int mIdx = std::clamp (eqTypeBox.getSelectedItemIndex(), 0, 3);
        updateEqFreqLabelsForModel (mIdx);
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("Type", static_cast<float> (mIdx));
    };

    eqHpfKnob.onUserValueChanged = [this] (float hz)
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("Hpf", hz);
    };
    eqLowDualKnob.onUserGainChanged = [this] (float db)
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("Low", db);
    };
    eqLowDualKnob.onUserFreqChanged = [this] (int idx)
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("LowFreq", static_cast<float> (idx));
    };
    eqMidDualKnob.onUserGainChanged = [this] (float db)
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("Mid", db);
    };
    eqMidDualKnob.onUserFreqChanged = [this] (int idx)
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("MidFreq", static_cast<float> (idx));
    };
    eqHighDualKnob.onUserGainChanged = [this] (float db)
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("High", db);
    };
    eqHighDualKnob.onUserFreqChanged = [this] (int idx)
    {
        if (! isSwitchingEqSlot && ! isApplyingPreset)
            mirrorEqParamIfLinked ("HighFreq", static_cast<float> (idx));
    };

    canvasRoot.addAndMakeVisible (eqHpfKnob);
    canvasRoot.addAndMakeVisible (eqLowDualKnob);
    canvasRoot.addAndMakeVisible (eqMidDualKnob);
    canvasRoot.addAndMakeVisible (eqHighDualKnob);

    setupKnob (vocalInSlider,    vocalInLbl,    "MIC IN",     StudioKnobStyle::VintageBrass, 360);
    setupKnob (vocalOutSlider,   vocalOutLbl,   "MIC OUT",    StudioKnobStyle::VintageBrass, 360);
    setupKnob (inGainSlider,     inGainLbl,     "INPUT",      StudioKnobStyle::VintageBrass, 360);
    setupKnob (driveSlider,      driveLbl,      "TUBE DRIVE", StudioKnobStyle::VintageBrass, 360);

    setupStandKnob (mic1GainSlider, mic1SelBtn, "1: MAIN",      0);
    setupStandKnob (mic2GainSlider, mic2SelBtn, "2: ROOM PAIR", 1);
    setupStandKnob (mic3GainSlider, mic3SelBtn, "3: FAR L",     2);
    setupStandKnob (mic4GainSlider, mic4SelBtn, "4: FAR R",     3);
    updateSelectedStandButtonsUI (0);

    auto beginFarLink = [this] (int standIdx, int partnerIdx)
    {
        roomPad.setSelectedStand (standIdx);
        endLinkedFarGesture();
        if (link34Btn.getToggleState())
        {
            const juce::String dstId = "mic" + juce::String (partnerIdx + 1) + "Gain";
            if (auto* pDst = audioProcessor.apvts.getParameter (dstId))
            {
                pDst->beginChangeGesture();
                linkedFarPartnerIdx = partnerIdx;
            }
        }
    };

    mic3GainSlider.onDragStart = [beginFarLink] { beginFarLink (2, 3); };
    mic4GainSlider.onDragStart = [beginFarLink] { beginFarLink (3, 2); };
    mic3GainSlider.onDragEnd   = [this] { endLinkedFarGesture(); };
    mic4GainSlider.onDragEnd   = [this] { endLinkedFarGesture(); };

    auto syncFarGain = [this] (int srcStand, int dstStand, juce::Slider& srcSlider, juce::Slider& dstSlider)
    {
        if (syncingFarGains || isApplyingPreset || ! link34Btn.getToggleState() || ! srcSlider.isMouseButtonDown())
            return;

        syncingFarGains = true;
        const juce::String srcId = "mic" + juce::String (srcStand + 1) + "Gain";
        const juce::String dstId = "mic" + juce::String (dstStand + 1) + "Gain";
        if (auto* pSrc = audioProcessor.apvts.getParameter (srcId))
        {
            if (auto* pDst = audioProcessor.apvts.getParameter (dstId))
            {
                const float normVal = pSrc->getValue();
                pDst->setValueNotifyingHost (normVal);
                dstSlider.setValue (pDst->convertFrom0to1 (normVal), juce::dontSendNotification);
            }
        }
        syncingFarGains = false;
    };

    mic3GainSlider.onValueChange = [this, syncFarGain] { syncFarGain (2, 3, mic3GainSlider, mic4GainSlider); };
    mic4GainSlider.onValueChange = [this, syncFarGain] { syncFarGain (3, 2, mic4GainSlider, mic3GainSlider); };

    setupKnob (pairWidthSlider,  pairWidthLbl,  "PAIR WIDE",   StudioKnobStyle::VintageBrass,  350);
    setupKnob (roomAttackSlider, roomAttackLbl, "ROOM ATTACK", StudioKnobStyle::VintageBrass,  350);
    setupKnob (deccaWidthSlider, deccaWidthLbl, "AIR / TAIL",  StudioKnobStyle::VintageBrass,  350);

    // Zona Echo Chambers: perillas Cobre Envejecido con peso tactil analogo (360 px)
    setupKnob (chMixSlider,      chMixLbl,      "SEND",        StudioKnobStyle::ChamberCopper, 360);
    setupKnob (chDecaySlider,    chDecayLbl,    "DECAY",       StudioKnobStyle::ChamberCopper, 360);
    setupKnob (chPreSlider,      chPreLbl,      "PRE-DELAY",   StudioKnobStyle::ChamberCopper, 360);
    setupKnob (chWidthSlider,    chWidthLbl,    "WIDTH",       StudioKnobStyle::ChamberCopper, 360);

    // Zona Compresor: perillas Grafito Mate con peso analogico firme (400 px)
    setupKnob (compThreshSlider, compThreshLbl, "THRESHOLD",   StudioKnobStyle::CompGraphite,  400);
    setupKnob (compMixSlider,    compMixLbl,    "MIX",         StudioKnobStyle::CompGraphite,  400);
    setupKnob (parAmtSlider,     parAmtLbl,     "PAR BLEND",   StudioKnobStyle::CompGraphite,  380);
    setupKnob (outGainSlider,    outGainLbl,    "OUTPUT",      StudioKnobStyle::VintageBrass,  360);

    auto& v = audioProcessor.apvts;
    phaseAlignAtt = std::make_unique<ButtonAtt> (v, "phaseAlign", phaseAlignBtn);
    phaseInvAtt   = std::make_unique<ButtonAtt> (v, "phaseInvert", phaseInvBtn);
    hqModeAtt     = std::make_unique<ButtonAtt> (v, "hqMode", hqModeBtn);
    vocalModAtt   = std::make_unique<ButtonAtt> (v, "vocalModOn", vocalModBtn);
    roomDeMudAtt  = std::make_unique<ButtonAtt> (v, "roomDeMud", roomDeMudBtn);
    mainStereoAtt = std::make_unique<ButtonAtt> (v, "mainStereo", mainStereoBtn);
    roomOnAtt     = std::make_unique<ButtonAtt> (v, "roomOn", roomOnBtn);
    chamberOnAtt  = std::make_unique<ButtonAtt> (v, "chamberOn", chamberOnBtn);
    eqOnAtt       = std::make_unique<ButtonAtt> (v, "eqOn", eqOnBtn);
    compOnAtt     = std::make_unique<ButtonAtt> (v, "compOn", compOnBtn);
    compScLinkAtt = std::make_unique<ButtonAtt> (v, "compScLink", compScLinkBtn);
    compScFiltAtt = std::make_unique<ButtonAtt> (v, "compScFilter", compScFiltBtn);
    parCompOnAtt  = std::make_unique<ButtonAtt> (v, "parCompOn", parCompOnBtn);
    updateHqModeButtonText();

    modeAtt       = std::make_unique<ComboAtt> (v, "mode", modeBox);
    chainAtt      = std::make_unique<ComboAtt> (v, "chainOrder", chainBox);
    vocalSrcAtt   = std::make_unique<ComboAtt> (v, "vocalSrcMic", vocalSrcBox);
    vocalTgtAtt   = std::make_unique<ComboAtt> (v, "vocalTgtMic", vocalTgtBox);
    sourceAtt     = std::make_unique<ComboAtt> (v, "source", sourceBox);
    monitorAtt    = std::make_unique<ComboAtt> (v, "monitorType", monitorBox);
    roomAtt       = std::make_unique<ComboAtt> (v, "room", roomBox);
    wallsAtt      = std::make_unique<ComboAtt> (v, "walls", wallsBox);
    chamberAtt    = std::make_unique<ComboAtt> (v, "chamberType", chamberBox);
    eqTypeAtt     = std::make_unique<ComboAtt> (v, "eqType", eqTypeBox);
    eqTubeAtt     = std::make_unique<ComboAtt> (v, "eqTubeModel", eqTubeBox);

    compAtt       = std::make_unique<ComboAtt> (v, "compType", compBox);
    parRouteAtt   = std::make_unique<ComboAtt> (v, "parCompRoute", parRouteBox);

    sourceBox.onUserPopupOpened = [this]
    {
        sourcePopupWasActive = true;
        sourceGraceTicks = 4;
    };

    sourceBox.onChange = [this]
    {
        const int srcIdx = sourceBox.getSelectedItemIndex();
        updateMonitorBoxForSource (srcIdx);

        if (! isApplyingPreset && (sourceBox.isPopupActive() || sourcePopupWasActive))
        {
            sourcePopupWasActive = false;
            sourceGraceTicks = 0;
            // En Line/Direct (7) y FRFR Cab (8) el usuario elige libremente MAIN STEREO Mono/Stereo
            if (srcIdx < 7)
            {
                const bool isMonoSource = (srcIdx == 0 || srcIdx == 4 || srcIdx == 6);
                if (auto* pMainSt = audioProcessor.apvts.getParameter ("mainStereo"))
                {
                    pMainSt->beginChangeGesture();
                    pMainSt->setValueNotifyingHost (isMonoSource ? 0.0f : 1.0f);
                    pMainSt->endChangeGesture();
                }
            }
        }
        roomPad.invalidateStage();
    };

    vocalInAtt    = std::make_unique<SliderAtt> (v, "vocalInGain", vocalInSlider);
    vocalOutAtt   = std::make_unique<SliderAtt> (v, "vocalOutGain", vocalOutSlider);
    inGainAtt     = std::make_unique<SliderAtt> (v, "inputGain", inGainSlider);
    driveAtt      = std::make_unique<SliderAtt> (v, "consoleDrive", driveSlider);
    mic1GainAtt   = std::make_unique<SliderAtt> (v, "mic1Gain", mic1GainSlider);
    mic2GainAtt   = std::make_unique<SliderAtt> (v, "mic2Gain", mic2GainSlider);
    mic3GainAtt   = std::make_unique<SliderAtt> (v, "mic3Gain", mic3GainSlider);
    mic4GainAtt   = std::make_unique<SliderAtt> (v, "mic4Gain", mic4GainSlider);
    pairWidthAtt  = std::make_unique<SliderAtt> (v, "pairSpread", pairWidthSlider);
    roomAttackAtt = std::make_unique<SliderAtt> (v, "roomAttack", roomAttackSlider);
    deccaWidthAtt = std::make_unique<SliderAtt> (v, "roomAirTail", deccaWidthSlider);
    chMixAtt      = std::make_unique<SliderAtt> (v, "chamberMix", chMixSlider);
    chDecayAtt    = std::make_unique<SliderAtt> (v, "chamberDecay", chDecaySlider);
    chPreAtt      = std::make_unique<SliderAtt> (v, "chamberPreDelay", chPreSlider);
    chWidthAtt    = std::make_unique<SliderAtt> (v, "chamberWidth", chWidthSlider);

    compThreshAtt = std::make_unique<SliderAtt> (v, "compThresh", compThreshSlider);
    compMixAtt    = std::make_unique<SliderAtt> (v, "compMix", compMixSlider);
    parAmtAtt     = std::make_unique<SliderAtt> (v, "parCompAmt", parAmtSlider);
    outGainAtt    = std::make_unique<SliderAtt> (v, "outputGain", outGainSlider);

    updateSoloButtonsUI();
    const int  initFanSpd = pFanSpeed   != nullptr ? static_cast<int> (pFanSpeed->load (std::memory_order_relaxed))  : 0;
    const int  initFanTgt = pFanTarget  != nullptr ? static_cast<int> (pFanTarget->load (std::memory_order_relaxed)) : 0;
    const bool initFanRev = pFanReverse != nullptr && pFanReverse->load (std::memory_order_relaxed) >= 0.5f;
    updateFanButtonUI  (initFanSpd);
    updateFanTargetUI  (initFanTgt, initFanSpd);
    updateFanReverseUI (initFanRev, initFanSpd);
    setActiveEqSlot (0);
    updateMonitorBoxForSource  (pSource != nullptr ? static_cast<int> (pSource->load (std::memory_order_relaxed)) : 0);
    updateModeVisuals (pMode != nullptr ? static_cast<int> (pMode->load (std::memory_order_relaxed)) : 1);
    updateChamberDecayFormatting (pChamberType != nullptr ? static_cast<int> (pChamberType->load (std::memory_order_relaxed)) : 1);
    updateAbButtonsUI();
    updateUndoRedoButtonsUI();
    updateViewModeButtonsUI();
    updateRackRoomStatusUI();
    lastStateRevision = audioProcessor.getStateRevision();
    layoutControls();

    const float savedScale = std::clamp (static_cast<float> (audioProcessor.apvts.state.getProperty ("uiScale", 1.0)), 0.75f, 1.35f);
    lastSavedUiScale = savedScale;
    pendingUiScale   = savedScale;
    setResizable (true, true);
    setResizeLimits (945, 593, 1701, 1066);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio (1260.0 / 790.0);
    setSize (static_cast<int> (std::round (1260.0f * savedScale)),
             static_cast<int> (std::round (790.0f * savedScale)));

    startTimerHz (12);
}

BenBocazStudioProEditor::~BenBocazStudioProEditor()
{
    endLinkedFarGesture();
    canvasRoot.removeAllChildren();
    setLookAndFeel (nullptr);
}

void BenBocazStudioProEditor::endLinkedFarGesture()
{
    if (linkedFarPartnerIdx < 0) return;

    const juce::String dstId = "mic" + juce::String (linkedFarPartnerIdx + 1) + "Gain";
    if (auto* pDst = audioProcessor.apvts.getParameter (dstId))
        pDst->endChangeGesture();
    linkedFarPartnerIdx = -1;
}

void BenBocazStudioProEditor::syncUiPrefsFromState()
{
    const auto rev = audioProcessor.getStateRevision();
    if (rev == lastStateRevision)
        return;
    lastStateRevision = rev;

    const bool savedSnap = static_cast<bool> (audioProcessor.apvts.state.getProperty ("snapCenter", true));
    snapCenterBtn.setToggleState (savedSnap, juce::dontSendNotification);
    roomPad.setSnapToCenter (savedSnap);

    const bool savedLink = static_cast<bool> (audioProcessor.apvts.state.getProperty ("link34", true));
    link34Btn.setToggleState (savedLink, juce::dontSendNotification);
    roomPad.setLinkAirDecca (savedLink);
    updateEqSlotHeaderUI();

    const bool savedMono = static_cast<bool> (audioProcessor.apvts.state.getProperty ("monoCheck", false));
    monoCheckBtn.setToggleState (savedMono, juce::dontSendNotification);
    audioProcessor.setMonoCheck (savedMono);

    const bool savedIoLock = static_cast<bool> (audioProcessor.apvts.state.getProperty ("ioLock", false));
    ioLockBtn.setToggleState (savedIoLock, juce::dontSendNotification);

    const juce::String savedPresetPath = audioProcessor.apvts.state.getProperty ("currentPresetPath").toString();
    const int savedPreset = static_cast<int> (audioProcessor.apvts.state.getProperty ("currentPreset", 0));
    syncPresetBoxSelectionOnly (savedPresetPath, savedPreset);
    updateAbButtonsUI();
    updateUndoRedoButtonsUI();
}

void BenBocazStudioProEditor::timerCallback()
{
    if (! isShowing())
        return;

    if (uiScaleDirty && ! juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
    {
        uiScaleDirty = false;
        if (std::abs (pendingUiScale - lastSavedUiScale) > 0.005f)
        {
            lastSavedUiScale = pendingUiScale;
            audioProcessor.apvts.state.setProperty ("uiScale", static_cast<double> (pendingUiScale), nullptr);
        }
    }

    syncUiPrefsFromState();

    if (sourceBox.isPopupActive())
    {
        sourcePopupWasActive = true;
        sourceGraceTicks = 4;
    }
    else if (sourceGraceTicks > 0)
    {
        if (--sourceGraceTicks == 0)
            sourcePopupWasActive = false;
    }

    const bool hqState = hqModeBtn.getToggleState();
    if (hqState != lastHqBtnState)
        updateHqModeButtonText();

    const int modeIdx = pMode != nullptr ? static_cast<int> (pMode->load (std::memory_order_relaxed)) : 1;
    if (modeIdx != lastModeIdx)
        updateModeVisuals (modeIdx);

    const int  fanIdx = pFanSpeed   != nullptr ? static_cast<int> (pFanSpeed->load (std::memory_order_relaxed))  : 0;
    const int  tgtIdx = pFanTarget  != nullptr ? static_cast<int> (pFanTarget->load (std::memory_order_relaxed)) : 0;
    const int  revInt = (pFanReverse != nullptr && pFanReverse->load (std::memory_order_relaxed) >= 0.5f) ? 1 : 0;
    if (fanIdx != lastFanSpeedIdx)
        updateFanButtonUI (fanIdx);
    if (tgtIdx != lastFanTargetIdx)
        updateFanTargetUI (tgtIdx, fanIdx);
    if (revInt != lastFanRevState)
        updateFanReverseUI (revInt != 0, fanIdx);

    const auto eqSlotU = static_cast<size_t> (std::clamp (activeEqSlot, 0, 3));
    const int eqM = pEqSlotType[eqSlotU] != nullptr ? static_cast<int> (pEqSlotType[eqSlotU]->load (std::memory_order_relaxed)) : 0;
    if (eqM != lastEqModelIdx)
        updateEqFreqLabelsForModel (eqM);

    eqSlotMainBtn.setModuleActive (pEqSlotOn[0] != nullptr && pEqSlotOn[0]->load (std::memory_order_relaxed) >= 0.5f);
    eqSlotMic2Btn.setModuleActive (pEqSlotOn[1] != nullptr && pEqSlotOn[1]->load (std::memory_order_relaxed) >= 0.5f);
    eqSlotMic3Btn.setModuleActive (pEqSlotOn[2] != nullptr && pEqSlotOn[2]->load (std::memory_order_relaxed) >= 0.5f);
    eqSlotMic4Btn.setModuleActive (pEqSlotOn[3] != nullptr && pEqSlotOn[3]->load (std::memory_order_relaxed) >= 0.5f);

    const int srcNow = pSource != nullptr ? static_cast<int> (pSource->load (std::memory_order_relaxed)) : 0;
    if (srcNow != lastSourceForMonIdx)
        updateMonitorBoxForSource (srcNow);

    const bool rmOnNow = (pRoomOn == nullptr) || (pRoomOn->load (std::memory_order_relaxed) >= 0.5f);
    const int  rmIdxNow = pRoom != nullptr ? static_cast<int> (pRoom->load (std::memory_order_relaxed)) : 0;
    if (rmOnNow != lastRoomOnUi || rmIdxNow != lastRoomIdxUi)
        updateRackRoomStatusUI();

    const bool vmOnNow = (pVocalModOn != nullptr) && (pVocalModOn->load (std::memory_order_relaxed) >= 0.5f);
    if (vmOnNow != lastVocalModOnUi)
    {
        lastVocalModOnUi = vmOnNow;
        const float vmA = vmOnNow ? 1.0f : 0.45f;
        vocalOutSlider.setAlpha (vmA); vocalOutLbl.setAlpha (vmA);
        vocalInSlider.setAlpha  (vmA); vocalInLbl.setAlpha  (vmA);
    }

    const int chNow = pChamberType != nullptr ? static_cast<int> (pChamberType->load (std::memory_order_relaxed)) : 1;
    if (chNow != lastChamberTypeIdx)
        updateChamberDecayFormatting (chNow);

    if (audioProcessor.canUndo() != lastCanUndo || audioProcessor.canRedo() != lastCanRedo)
        updateUndoRedoButtonsUI();

    if (audioProcessor.getActiveAbSlot() != lastAbSlotUi)
        updateAbButtonsUI();

    const auto curIrName = audioProcessor.getLoadedIRName();
    if (curIrName != lastIrName)
    {
        lastIrName = curIrName;
        irNameLbl.setText (lastIrName, juce::dontSendNotification);
    }
}

void BenBocazStudioProEditor::updateHqModeButtonText()
{
    lastHqBtnState = hqModeBtn.getToggleState();
    hqModeBtn.setButtonText (lastHqBtnState ? "MIXING 2x HQ" : "TRACKING 0ms");
}

void BenBocazStudioProEditor::updateFanButtonUI (int fanSpeedIdx)
{
    lastFanSpeedIdx = std::clamp (fanSpeedIdx, 0, 4);
    fanControlPill.setSpeedIndex (lastFanSpeedIdx);
    const int  tgt = pFanTarget  != nullptr ? static_cast<int> (pFanTarget->load (std::memory_order_relaxed)) : 0;
    const bool rev = pFanReverse != nullptr && pFanReverse->load (std::memory_order_relaxed) >= 0.5f;
    updateFanTargetUI  (tgt, lastFanSpeedIdx);
    updateFanReverseUI (rev, lastFanSpeedIdx);
}

void BenBocazStudioProEditor::updateFanTargetUI (int fanTargetIdx, int fanSpeedIdx)
{
    lastFanTargetIdx = std::clamp (fanTargetIdx, 0, 2);
    static constexpr std::array<const char*, 3> tgtLabels { "ROOM", "MAIN", "ALL" };
    fanTargetBtn.setButtonText (tgtLabels[static_cast<size_t> (lastFanTargetIdx)]);
    fanTargetBtn.setToggleState (fanSpeedIdx > 0 && lastFanTargetIdx > 0, juce::dontSendNotification);
    fanTargetBtn.setAlpha (fanSpeedIdx > 0 ? 1.0f : 0.62f);
}

void BenBocazStudioProEditor::updateFanReverseUI (bool reversed, int fanSpeedIdx)
{
    lastFanRevState = reversed ? 1 : 0;
    fanRevBtn.setFanState (reversed, fanSpeedIdx > 0);
}

void BenBocazStudioProEditor::updateEqFreqLabelsForModel (int eqModelIdx)
{
    lastEqModelIdx = std::clamp (eqModelIdx, 0, 3);
    switch (lastEqModelIdx)
    {
        case 0: // Neve 1073
            eqLowDualKnob.setFreqLabels  ({ "35", "60", "110", "220", "300" });
            eqMidDualKnob.setFreqLabels  ({ "360", "700", "1.6k", "3.2k", "4.8k" });
            eqHighDualKnob.setFreqLabels ({ "8k", "10k", "12k", "16k", "20k" });
            break;
        case 1: // Pultec EQP-1A
            eqLowDualKnob.setFreqLabels  ({ "20", "30", "60", "100", "160" });
            eqMidDualKnob.setFreqLabels  ({ "200", "300", "500", "700", "1.5k" });
            eqHighDualKnob.setFreqLabels ({ "3k", "5k", "8k", "12k", "16k" });
            break;
        case 2: // API 550A
            eqLowDualKnob.setFreqLabels  ({ "50", "100", "200", "300", "400" });
            eqMidDualKnob.setFreqLabels  ({ "400", "800", "1.5k", "3k", "5k" });
            eqHighDualKnob.setFreqLabels ({ "5k", "7k", "10k", "12.5k", "15k" });
            break;
        default: // 3: SSL 4000E
            eqLowDualKnob.setFreqLabels  ({ "40", "80", "140", "240", "400" });
            eqMidDualKnob.setFreqLabels  ({ "350", "800", "1.8k", "3.5k", "6k" });
            eqHighDualKnob.setFreqLabels ({ "6k", "9k", "12k", "15k", "18k" });
            break;
    }
}

void BenBocazStudioProEditor::setActiveEqSlot (int slotIdx)
{
    activeEqSlot = std::clamp (slotIdx, 0, 3);
    const juce::ScopedValueSetter<bool> switchGuard (isSwitchingEqSlot, true);

    auto& v = audioProcessor.apvts;
    const juce::String pfx = (activeEqSlot == 0) ? "eq" : ("eqMic" + juce::String (activeEqSlot + 1));

    eqOnAtt.reset();
    eqTypeAtt.reset();
    eqOnAtt   = std::make_unique<ButtonAtt> (v, pfx + "On",   eqOnBtn);
    eqTypeAtt = std::make_unique<ComboAtt>  (v, pfx + "Type", eqTypeBox);

    eqHpfKnob.rebindParameter      (v, pfx + "Hpf");
    eqLowDualKnob.rebindParameters (v, pfx + "Low",  pfx + "LowFreq");
    eqMidDualKnob.rebindParameters (v, pfx + "Mid",  pfx + "MidFreq");
    eqHighDualKnob.rebindParameters(v, pfx + "High", pfx + "HighFreq");

    const auto u = static_cast<size_t> (activeEqSlot);
    const int eqM = pEqSlotType[u] != nullptr ? static_cast<int> (pEqSlotType[u]->load (std::memory_order_relaxed)) : 0;
    lastEqModelIdx = -1;
    updateEqFreqLabelsForModel (eqM);
    updateEqSlotHeaderUI();
}

void BenBocazStudioProEditor::updateEqSlotHeaderUI()
{
    const bool linked34 = link34Btn.getToggleState() && (activeEqSlot == 2 || activeEqSlot == 3);
    eqSlotMainBtn.setSelected (activeEqSlot == 0);
    eqSlotMic2Btn.setSelected (activeEqSlot == 1);
    eqSlotMic3Btn.setSelected (activeEqSlot == 2 || linked34);
    eqSlotMic4Btn.setSelected (activeEqSlot == 3 || linked34);

    if (activeEqSlot == 0)
    {
        eqSlotInfoLbl.setText ("MAIN CONSOLE  |  2x HQ", juce::dontSendNotification);
        eqSlotInfoLbl.setColour (juce::Label::textColourId, juce::Colour (0xfff2c97d));
    }
    else if (activeEqSlot == 1)
    {
        eqSlotInfoLbl.setText ("MIC 2: ROOM PAIR  |  1x EQ", juce::dontSendNotification);
        eqSlotInfoLbl.setColour (juce::Label::textColourId, juce::Colour (0xffe5a94c));
    }
    else if (linked34)
    {
        eqSlotInfoLbl.setText ("MIC 3+4 FAR MICS  |  LINKED 1x", juce::dontSendNotification);
        eqSlotInfoLbl.setColour (juce::Label::textColourId, juce::Colour (0xff8ce08e));
    }
    else if (activeEqSlot == 2)
    {
        eqSlotInfoLbl.setText ("MIC 3: FAR L  |  1x EQ", juce::dontSendNotification);
        eqSlotInfoLbl.setColour (juce::Label::textColourId, juce::Colour (0xff8ce08e));
    }
    else
    {
        eqSlotInfoLbl.setText ("MIC 4: FAR R  |  1x EQ", juce::dontSendNotification);
        eqSlotInfoLbl.setColour (juce::Label::textColourId, juce::Colour (0xfff2e4c8));
    }
}

void BenBocazStudioProEditor::mirrorEqParamIfLinked (const juce::String& paramSuffix, float plainVal)
{
    if (! link34Btn.getToggleState() || (activeEqSlot != 2 && activeEqSlot != 3))
        return;

    const int partnerMic = (activeEqSlot == 2) ? 4 : 3;
    const juce::String dstId = "eqMic" + juce::String (partnerMic) + paramSuffix;
    if (auto* pDst = audioProcessor.apvts.getParameter (dstId))
    {
        pDst->beginChangeGesture();
        pDst->setValueNotifyingHost (pDst->convertTo0to1 (plainVal));
        pDst->endChangeGesture();
    }
}

void BenBocazStudioProEditor::updateMonitorBoxForSource (int sourceIdx)
{
    lastSourceForMonIdx = sourceIdx;
    const bool monActive = (sourceIdx == 3 || sourceIdx == 8);
    monitorBox.setEnabled (monActive);
    monitorBox.setAlpha   (monActive ? 1.0f : 0.42f);
    monitorLbl.setAlpha   (monActive ? 1.0f : 0.42f);

    const bool isFrfr = (sourceIdx == 8);
    monitorLbl.setText (isFrfr ? "FRFR CABINET" : "MONITOR SPEAKER", juce::dontSendNotification);
    if (isFrfr)
    {
        monitorBox.changeItemText (1, "FRFR Guitar (12\")");
        monitorBox.changeItemText (2, "FRFR Bass (15\")");
        monitorBox.changeItemText (3, "FRFR Studio (Flat)");
    }
    else
    {
        monitorBox.changeItemText (1, "Altec Main");
        monitorBox.changeItemText (2, "NS-10 Nearfield");
        monitorBox.changeItemText (3, "JBL PA Wedge");
    }
    monitorBox.repaint();
}

void BenBocazStudioProEditor::updateModeVisuals (int modeIdx)
{
    lastModeIdx = modeIdx;
    const bool isReverb = (modeIdx == 0);
    const float mainAlpha = isReverb ? 0.35f : 1.0f;

    mic1SelBtn.setAlpha (mainAlpha);
    mic1GainSlider.setAlpha (mainAlpha);
    solo1Btn.setAlpha (mainAlpha);
    mainStereoBtn.setAlpha (mainAlpha);

    mic1SelBtn.setEnabled (! isReverb);
    mic1GainSlider.setEnabled (! isReverb);
    solo1Btn.setEnabled (! isReverb);
    mainStereoBtn.setEnabled (! isReverb);

    if (isReverb)
    {
        const auto m = audioProcessor.getSoloMask();
        if ((m & 0x01u) != 0)
        {
            audioProcessor.setSoloMask (static_cast<std::uint8_t> (m & ~0x01u));
            updateSoloButtonsUI();
        }
        if (roomPad.getSelectedStand() == 0)
            roomPad.setSelectedStand (1);
    }
}

void BenBocazStudioProEditor::updateSoloButtonsUI()
{
    const auto mask = audioProcessor.getSoloMask();
    solo1Btn.setToggleState ((mask & 0x01u) != 0, juce::dontSendNotification);
    solo2Btn.setToggleState ((mask & 0x02u) != 0, juce::dontSendNotification);
    solo3Btn.setToggleState ((mask & 0x04u) != 0, juce::dontSendNotification);
    solo4Btn.setToggleState ((mask & 0x08u) != 0, juce::dontSendNotification);
}

void BenBocazStudioProEditor::updateSelectedStandButtonsUI (int selIdx)
{
    mic1SelBtn.setToggleState (selIdx == 0, juce::dontSendNotification);
    mic2SelBtn.setToggleState (selIdx == 1, juce::dontSendNotification);
    mic3SelBtn.setToggleState (selIdx == 2, juce::dontSendNotification);
    mic4SelBtn.setToggleState (selIdx == 3, juce::dontSendNotification);
}

void BenBocazStudioProEditor::applyFactoryPreset (int idx)
{
    const juce::ScopedValueSetter<bool> presetGuard (isApplyingPreset, true);
    sourcePopupWasActive = false;
    sourceGraceTicks = 0;
    audioProcessor.beginUndoTransaction ("Factory Preset");

    const bool keepIo = ioLockBtn.getToggleState();
    const float keptIn  = audioProcessor.apvts.getRawParameterValue ("inputGain")  != nullptr ? audioProcessor.apvts.getRawParameterValue ("inputGain")->load (std::memory_order_relaxed)  : 0.0f;
    const float keptOut = audioProcessor.apvts.getRawParameterValue ("outputGain") != nullptr ? audioProcessor.apvts.getRawParameterValue ("outputGain")->load (std::memory_order_relaxed) : 0.0f;

    auto setParam = [this] (const juce::String& id, float plainVal)
    {
        if (auto* param = audioProcessor.apvts.getParameter (id))
            param->setValueNotifyingHost (param->convertTo0to1 (plainVal));
    };

    auto setMics = [&] (float x1, float y1, float g1, float x2, float y2, float g2,
                        float x3, float y3, float g3, float x4, float y4, float g4)
    {
        setParam ("mic1X", x1); setParam ("mic1Y", y1); setParam ("mic1Gain", g1);
        setParam ("mic2X", x2); setParam ("mic2Y", y2); setParam ("mic2Gain", g2);
        setParam ("mic3X", x3); setParam ("mic3Y", y3); setParam ("mic3Gain", g3);
        setParam ("mic4X", x4); setParam ("mic4Y", y4); setParam ("mic4Gain", g4);
    };

    auto setMicEq = [&] (int micNum, int typeIdx, float hpfHz,
                         int lowF, float lowDb, int midF, float midDb, int highF, float highDb)
    {
        const juce::String pfx = "eqMic" + juce::String (micNum);
        setParam (pfx + "On", 1.0f);
        setParam (pfx + "Type", static_cast<float> (typeIdx));
        setParam (pfx + "Hpf", hpfHz);
        setParam (pfx + "LowFreq",  static_cast<float> (lowF));  setParam (pfx + "Low",  lowDb);
        setParam (pfx + "MidFreq",  static_cast<float> (midF));  setParam (pfx + "Mid",  midDb);
        setParam (pfx + "HighFreq", static_cast<float> (highF)); setParam (pfx + "High", highDb);
    };

    auto setFarEq = [&] (int typeIdx, float hpfHz,
                         int lowF, float lowDb, int midF, float midDb, int highF, float highDb)
    {
        setMicEq (3, typeIdx, hpfHz, lowF, lowDb, midF, midDb, highF, highDb);
        setMicEq (4, typeIdx, hpfHz, lowF, lowDb, midF, midDb, highF, highDb);
    };

    audioProcessor.setSoloMask (0);
    updateSoloButtonsUI();

    // Clean baseline defaults before applying preset signature
    setParam ("vocalModOn", 0.0f);
    setParam ("vocalSrcMic", 2.0f);
    setParam ("vocalTgtMic", 0.0f);
    setParam ("vocalInGain", 0.0f);
    setParam ("vocalOutGain", 0.0f);
    setParam ("roomOn", 1.0f);
    setParam ("roomDeMud", 0.0f);
    setParam ("fanSpeed", 0.0f);
    setParam ("fanTarget", 0.0f);
    setParam ("fanReverse", 0.0f);
    setParam ("fanDepth", 0.50f);
    setParam ("roomAttack", 0.0f);
    setParam ("mode", 1.0f);
    setParam ("chainOrder", 0.0f);
    setParam ("phaseAlign", 1.0f);
    setParam ("phaseInvert", 0.0f);
    setParam ("mainStereo", 0.0f);
    setParam ("monitorType", 0.0f);
    setParam ("pairSpread", 1.0f);
    setParam ("roomAirTail", 0.35f);
    setParam ("chamberOn", 0.0f);
    setParam ("chamberType", 1.0f);
    setParam ("chamberMix", 0.20f);
    setParam ("chamberDecay", 0.72f);
    setParam ("chamberPreDelay", 22.0f);
    setParam ("chamberWidth", 1.0f);
    setParam ("parCompOn", 0.0f);
    setParam ("parCompAmt", 0.35f);
    setParam ("parCompRoute", 1.0f);
    setParam ("eqOn", 1.0f);
    setParam ("eqType", 0.0f);
    setParam ("eqTubeModel", 0.0f);
    setParam ("consoleDrive", 0.0f);
    setParam ("eqHpf", 20.0f);
    setParam ("eqLowFreq", 2.0f);  setParam ("eqLow", 0.0f);
    setParam ("eqMidFreq", 2.0f);  setParam ("eqMid", 0.0f);
    setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 0.0f);
    for (int m = 2; m <= 4; ++m)
    {
        const juce::String pfx = "eqMic" + juce::String (m);
        setParam (pfx + "On", 0.0f);
        setParam (pfx + "Type", 0.0f);
        setParam (pfx + "Hpf", 20.0f);
        setParam (pfx + "LowFreq", 2.0f);  setParam (pfx + "Low", 0.0f);
        setParam (pfx + "MidFreq", 2.0f);  setParam (pfx + "Mid", 0.0f);
        setParam (pfx + "HighFreq", 2.0f); setParam (pfx + "High", 0.0f);
    }
    setParam ("compOn", 1.0f);
    setParam ("compType", 0.0f);
    setParam ("compThresh", 0.0f);
    setParam ("compMix", 1.0f);
    setParam ("compScLink", 1.0f);
    setParam ("compScFilter", 0.0f);
    setParam ("inputGain",  keepIo ? keptIn  : 0.0f);
    setParam ("outputGain", keepIo ? keptOut : 0.0f);

    switch (idx)
    {
        // =====================================================================
        // 01. DEFAULT — BLANK CANVAS (Room ON: 1:MAIN + Far L/R sutiles, EQ & Comp ON en 0 dB)
        // =====================================================================
        case 0: // 01. Default - Blank Canvas
            setParam ("source", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setMics (0.0f, 0.16f, 1.00f, -0.32f, 0.54f, 0.00f, -0.58f, 0.76f, 0.18f, 0.58f, 0.76f, 0.18f);
            setParam ("eqOn", 1.0f); setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.0f);
            setParam ("compOn", 1.0f); setParam ("compType", 0.0f); setParam ("compThresh", 0.0f);
            break;

        // =====================================================================
        // A. VOCALS — GRABACION CLASICA, MIXING & CREATIVO (02..09)
        // =====================================================================
        case 1: // 02. Vocal - Studio A Lead Pro
            setParam ("source", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("pairSpread", 1.05f); setParam ("roomAirTail", 0.44f);
            setMics (0.0f, 0.14f, 1.0f, -0.26f, 0.50f, 0.24f, -0.62f, 0.78f, 0.14f, 0.62f, 0.78f, 0.14f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.20f); setParam ("chamberDecay", 0.72f); setParam ("chamberPreDelay", 28.0f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.16f);
            setParam ("eqHpf", 85.0f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", -1.8f); setParam ("eqHighFreq", 3.0f); setParam ("eqHigh", 2.4f);
            setMicEq (2, 3, 210.0f, 2, 0.0f, 0, -1.8f, 2, 1.2f);
            setFarEq (1, 240.0f, 2, 0.0f, 2, -1.4f, 3, 2.0f);
            setParam ("compType", 1.0f); setParam ("compThresh", -19.0f); setParam ("compMix", 0.90f); setParam ("compScFilter", 1.0f);
            break;

        case 2: // 03. Vocal - Studio B Intimate Dry
            setParam ("chainOrder", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 0.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f); setParam ("roomAirTail", 0.28f);
            setMics (0.0f, 0.10f, 1.02f, -0.22f, 0.44f, 0.18f, -0.52f, 0.72f, 0.0f, 0.52f, 0.72f, 0.0f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 0.0f); setParam ("chamberMix", 0.13f); setParam ("chamberDecay", 0.50f); setParam ("chamberPreDelay", 18.0f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqHpf", 95.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.2f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.8f);
            setMicEq (2, 3, 220.0f, 2, 0.0f, 0, -1.5f, 1, -1.2f);
            setParam ("compType", 1.0f); setParam ("compThresh", -17.0f); setParam ("compScFilter", 1.0f);
            break;

        case 3: // 04. Vocal - Mod SM7B to Sony C-800G
            setParam ("vocalModOn", 1.0f); setParam ("vocalSrcMic", 2.0f); setParam ("vocalTgtMic", 0.0f);
            setParam ("source", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("roomAttack", 0.28f); setParam ("roomAirTail", 0.48f);
            setMics (0.0f, 0.14f, 1.0f, 0.0f, 0.48f, 0.22f, -0.58f, 0.76f, 0.14f, 0.58f, 0.76f, 0.14f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.18f); setParam ("chamberPreDelay", 30.0f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.15f);
            setParam ("eqHpf", 90.0f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", -1.6f); setParam ("eqHighFreq", 4.0f); setParam ("eqHigh", 1.8f);
            setParam ("compType", 1.0f); setParam ("compThresh", -18.5f); setParam ("compScFilter", 1.0f);
            break;

        case 4: // 05. Vocal - Tight Haas Doubler (L/R Free Delay)
            setParam ("chainOrder", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 0.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f); setParam ("phaseAlign", 0.0f);
            setParam ("roomAirTail", 0.44f);
            setMics (0.0f, 0.10f, 1.0f, 0.0f, 0.45f, 0.0f, -0.78f, 0.44f, 0.46f, 0.78f, 0.62f, 0.46f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 0.0f); setParam ("chamberMix", 0.12f); setParam ("chamberDecay", 0.44f); setParam ("chamberPreDelay", 16.0f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 3.0f); setParam ("consoleDrive", 0.0f);
            setParam ("eqHpf", 95.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.0f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.5f);
            setFarEq (3, 180.0f, 2, 0.0f, 3, -1.8f, 2, -1.5f);
            setParam ("compType", 1.0f); setParam ("compThresh", -18.0f); setParam ("compMix", 0.65f); setParam ("compScFilter", 1.0f);
            break;

        case 5: // 06. Vocal - Wide Chorus + Room Bloom (Room Attack)
            setParam ("source", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("roomAttack", 0.52f); setParam ("pairSpread", 1.32f); setParam ("roomAirTail", 0.62f);
            setMics (0.0f, 0.16f, 0.88f, 0.0f, 0.54f, 0.36f, -0.88f, 0.76f, 0.46f, 0.88f, 0.84f, 0.46f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.24f); setParam ("chamberDecay", 0.74f); setParam ("chamberWidth", 1.32f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqHpf", 110.0f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", -2.0f); setParam ("eqHighFreq", 4.0f); setParam ("eqHigh", 2.2f);
            setFarEq (1, 260.0f, 2, 0.0f, 3, -2.0f, 4, 2.6f);
            setParam ("compType", 1.0f); setParam ("compThresh", -17.0f); setParam ("compMix", 0.70f); setParam ("compScFilter", 1.0f);
            break;

        case 6: // 07. Vocal - El Rayo 76 Vocal Slam
            setParam ("chainOrder", 1.0f); setParam ("source", 0.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("roomAttack", 0.35f);
            setMics (0.0f, 0.10f, 1.04f, 0.0f, 0.44f, 0.20f, -0.58f, 0.72f, 0.10f, 0.58f, 0.72f, 0.10f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 0.0f); setParam ("chamberMix", 0.15f); setParam ("chamberPreDelay", 35.0f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.28f);
            setParam ("eqHpf", 105.0f); setParam ("eqMidFreq", 3.0f); setParam ("eqMid", 2.2f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 2.6f);
            setParam ("compType", 0.0f); setParam ("compThresh", -26.0f); setParam ("compMix", 0.85f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 0.0f); setParam ("parCompAmt", 0.28f);
            break;

        case 7: // 08. Vocal - Backing Vocals Bus Spread
            setParam ("source", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("pairSpread", 1.38f); setParam ("roomAttack", 0.32f); setParam ("roomAirTail", 0.58f);
            setMics (0.0f, 0.32f, 0.72f, 0.0f, 0.56f, 0.46f, -0.90f, 0.80f, 0.44f, 0.90f, 0.80f, 0.44f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.28f); setParam ("chamberWidth", 1.35f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.12f);
            setParam ("eqHpf", 160.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.8f); setParam ("eqHighFreq", 3.0f); setParam ("eqHigh", 2.4f);
            setMicEq (2, 3, 240.0f, 2, 0.0f, 2, -2.0f, 3, 1.8f);
            setFarEq (1, 280.0f, 2, 0.0f, 2, -1.6f, 4, 2.4f);
            setParam ("compType", 1.0f); setParam ("compThresh", -21.0f); setParam ("compScFilter", 1.0f);
            break;

        case 8: // 09. Creative - Vocal Thru Mono Guitar Cab (Indie / Strokes)
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f); setParam ("roomDeMud", 1.0f);
            setMics (0.0f, 0.12f, 1.04f, -0.25f, 0.42f, 0.24f, -0.50f, 0.65f, 0.0f, 0.50f, 0.65f, 0.0f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 0.0f); setParam ("chamberMix", 0.14f); setParam ("chamberDecay", 0.48f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.54f);
            setParam ("eqHpf", 220.0f); setParam ("eqMidFreq", 2.0f); setParam ("eqMid", 3.4f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", -2.0f);
            setParam ("compType", 0.0f); setParam ("compThresh", -25.0f); setParam ("compScFilter", 1.0f);
            break;

        // =====================================================================
        // B. SYNTHS, PADS & KEYS — ENSEMBLE, FAN & SWEDIEN MONITORS (10..17)
        // =====================================================================
        case 9: // 10. Synth - Analog Room Depth (Ensemble)
            setParam ("source", 2.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("mainStereo", 1.0f);
            setParam ("roomAttack", 0.22f); setParam ("pairSpread", 1.18f); setParam ("roomAirTail", 0.52f);
            setMics (0.0f, 0.22f, 0.94f, 0.0f, 0.54f, 0.42f, -0.72f, 0.80f, 0.30f, 0.72f, 0.80f, 0.30f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.18f); setParam ("chamberPreDelay", 24.0f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.22f);
            setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.2f); setParam ("eqHighFreq", 3.0f); setParam ("eqHigh", 1.6f);
            setFarEq (1, 160.0f, 2, 0.0f, 1, -1.2f, 3, 1.8f);
            setParam ("compType", 2.0f); setParam ("compThresh", -15.0f); setParam ("compMix", 0.75f);
            break;

        case 10: // 11. Synth - Pad Ceiling Fan Swirl (Drift)
            setParam ("source", 2.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("mainStereo", 1.0f);
            setParam ("fanSpeed", 4.0f); setParam ("fanDepth", 0.48f); setParam ("roomAttack", 0.48f); setParam ("pairSpread", 1.30f); setParam ("roomAirTail", 0.64f);
            setMics (0.0f, 0.28f, 0.84f, 0.0f, 0.58f, 0.52f, -0.82f, 0.84f, 0.44f, 0.82f, 0.84f, 0.44f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.28f); setParam ("chamberDecay", 0.86f); setParam ("chamberWidth", 1.32f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.18f);
            setParam ("eqHpf", 55.0f); setParam ("eqHighFreq", 4.0f); setParam ("eqHigh", 2.0f);
            setFarEq (1, 180.0f, 2, 0.0f, 1, -1.5f, 4, 2.2f);
            setParam ("compType", 2.0f); setParam ("compThresh", -14.0f); setParam ("compMix", 0.60f);
            break;

        case 11: // 12. Synth/Keys - Rhodes Leslie Fan (Fast)
            setParam ("source", 2.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("mainStereo", 1.0f);
            setParam ("phaseAlign", 0.0f); setParam ("fanSpeed", 3.0f); setParam ("fanTarget", 2.0f); setParam ("fanDepth", 0.64f); setParam ("pairSpread", 1.34f); setParam ("roomAirTail", 0.46f);
            setMics (0.0f, 0.22f, 0.76f, 0.0f, 0.48f, 0.64f, -0.74f, 0.72f, 0.46f, 0.74f, 0.72f, 0.46f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.16f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.30f);
            setParam ("eqLowFreq", 3.0f); setParam ("eqLow", 1.6f); setParam ("eqMidFreq", 4.0f); setParam ("eqMid", 1.2f);
            setParam ("compType", 1.0f); setParam ("compThresh", -16.0f); setParam ("compMix", 0.75f);
            break;

        case 12: // 13. Synth - Arpeggio Haas 3D Widener
            setParam ("source", 2.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f); setParam ("phaseAlign", 0.0f);
            setParam ("roomDeMud", 1.0f); setParam ("roomAirTail", 0.45f);
            setMics (-0.18f, 0.14f, 0.92f, 0.0f, 0.46f, 0.18f, -0.84f, 0.38f, 0.54f, 0.84f, 0.64f, 0.54f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 0.0f); setParam ("chamberMix", 0.14f); setParam ("chamberPreDelay", 20.0f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.20f);
            setParam ("eqHpf", 85.0f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.8f);
            setParam ("compType", 0.0f); setParam ("compThresh", -16.5f); setParam ("compMix", 0.60f);
            break;

        case 13: // 14. Synth - Distance Phaser / Comb Room
            setParam ("source", 2.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f);
            setParam ("phaseAlign", 0.0f); setParam ("phaseInvert", 1.0f); setParam ("fanSpeed", 2.0f); setParam ("fanDepth", 0.52f);
            setMics (0.0f, 0.12f, 0.86f, 0.14f, 0.22f, 0.68f, -0.45f, 0.28f, 0.36f, 0.45f, 0.34f, 0.36f);
            setParam ("chamberOn", 0.0f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.26f);
            setParam ("eqHpf", 90.0f); setParam ("eqHighFreq", 3.0f); setParam ("eqHigh", 1.5f);
            setParam ("compType", 1.0f); setParam ("compThresh", -15.0f); setParam ("compMix", 0.65f);
            break;

        case 14: // 15. Synth - Swedien Altec 604 Re-Mic
            setParam ("chainOrder", 2.0f); setParam ("source", 3.0f); setParam ("monitorType", 0.0f);
            setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("mainStereo", 1.0f); setParam ("roomAirTail", 0.48f);
            setMics (0.0f, 0.22f, 0.95f, 0.0f, 0.56f, 0.42f, -0.70f, 0.84f, 0.32f, 0.70f, 0.84f, 0.32f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.18f); setParam ("chamberDecay", 0.74f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.22f);
            setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.2f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.4f);
            setParam ("compType", 2.0f); setParam ("compThresh", -15.0f); setParam ("compScFilter", 1.0f);
            break;

        case 15: // 16. Synth - Swedien NS-10M Punch
            setParam ("chainOrder", 2.0f); setParam ("source", 3.0f); setParam ("monitorType", 1.0f);
            setParam ("room", 1.0f); setParam ("walls", 1.0f); setParam ("mainStereo", 1.0f); setParam ("roomAirTail", 0.36f);
            setMics (0.0f, 0.18f, 0.95f, 0.0f, 0.50f, 0.36f, -0.62f, 0.78f, 0.24f, 0.62f, 0.78f, 0.24f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.15f); setParam ("chamberDecay", 0.66f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 3.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.5f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.2f);
            setParam ("compType", 0.0f); setParam ("compThresh", -16.0f); setParam ("compMix", 0.70f);
            break;

        case 16: // 17. Piano - Creative Fan Drift Chamber
            setParam ("source", 2.0f); setParam ("room", 2.0f); setParam ("walls", 1.0f); setParam ("mainStereo", 1.0f);
            setParam ("fanSpeed", 4.0f); setParam ("fanReverse", 1.0f); setParam ("fanDepth", 0.45f); setParam ("roomAttack", 0.62f); setParam ("pairSpread", 1.28f); setParam ("roomAirTail", 0.70f);
            setMics (0.0f, 0.26f, 0.88f, 0.0f, 0.62f, 0.50f, -0.86f, 0.88f, 0.48f, 0.86f, 0.88f, 0.48f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 2.0f); setParam ("chamberMix", 0.30f); setParam ("chamberDecay", 0.88f); setParam ("chamberPreDelay", 34.0f); setParam ("chamberWidth", 1.25f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqHpf", 48.0f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", -1.4f); setParam ("eqHighFreq", 4.0f); setParam ("eqHigh", 2.0f);
            setFarEq (1, 145.0f, 2, 0.0f, 1, -1.6f, 4, 2.2f);
            setParam ("compType", 2.0f); setParam ("compThresh", -13.0f); setParam ("compScFilter", 1.0f);
            break;

        // =====================================================================
        // C. BASS SYNTHS & BASS GUITAR (18..22)
        // =====================================================================
        case 17: // 18. Bass Synth - Sub Anchor + Wide Top (Mono Sub Safe!)
            setParam ("source", 2.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("mainStereo", 0.0f); setParam ("pairSpread", 1.35f); setParam ("roomAttack", 0.20f); setParam ("roomAirTail", 0.34f);
            setMics (0.0f, 0.10f, 1.04f, 0.0f, 0.46f, 0.36f, -0.78f, 0.72f, 0.26f, 0.78f, 0.72f, 0.26f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.28f);
            setParam ("eqHpf", 30.0f); setParam ("eqLowFreq", 2.0f); setParam ("eqLow", 2.4f); setParam ("eqMidFreq", 4.0f); setParam ("eqMid", 1.2f);
            setMicEq (2, 3, 240.0f, 2, 0.0f, 2, 1.4f, 2, 1.0f);
            setFarEq (3, 260.0f, 2, 0.0f, 2, 1.2f, 2, 1.5f);
            setParam ("compType", 0.0f); setParam ("compThresh", -18.0f); setParam ("compMix", 0.75f); setParam ("compScFilter", 1.0f);
            break;

        case 18: // 19. Bass Synth - Re-Amped Bass Cab Grit
            setParam ("chainOrder", 2.0f); setParam ("source", 6.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f); setParam ("roomAirTail", 0.22f);
            setMics (0.0f, 0.12f, 1.04f, -0.22f, 0.42f, 0.24f, -0.52f, 0.68f, 0.10f, 0.52f, 0.68f, 0.10f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.44f);
            setParam ("eqHpf", 32.0f); setParam ("eqLowFreq", 1.0f); setParam ("eqLow", 2.0f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", 1.6f);
            setParam ("compType", 0.0f); setParam ("compThresh", -19.5f); setParam ("compScFilter", 1.0f);
            break;

        case 19: // 20. Bass Synth - Club Wedge (Volcano)
            setParam ("chainOrder", 2.0f); setParam ("source", 3.0f); setParam ("monitorType", 2.0f);
            setParam ("room", 2.0f); setParam ("walls", 0.0f); setParam ("roomDeMud", 1.0f); setParam ("roomAttack", 0.24f);
            setMics (0.0f, 0.14f, 1.02f, 0.0f, 0.50f, 0.34f, -0.74f, 0.80f, 0.26f, 0.74f, 0.80f, 0.26f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.30f);
            setParam ("eqHpf", 30.0f); setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.2f);
            setParam ("compType", 0.0f); setParam ("compThresh", -17.5f); setParam ("compMix", 0.80f); setParam ("compScFilter", 1.0f);
            break;

        case 20: // 21. Bass Guitar - Warm Motown (El Gringo NY)
            setParam ("chainOrder", 2.0f); setParam ("source", 6.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f); setParam ("roomAirTail", 0.20f);
            setMics (0.0f, 0.14f, 1.04f, -0.24f, 0.46f, 0.20f, -0.48f, 0.70f, 0.0f, 0.48f, 0.70f, 0.0f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.32f);
            setParam ("eqHpf", 32.0f); setParam ("eqLowFreq", 2.0f); setParam ("eqLow", 3.2f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", -1.6f);
            setParam ("compType", 1.0f); setParam ("compThresh", -19.0f); setParam ("compScFilter", 1.0f);
            break;

        case 21: // 22. Bass Guitar - Rock Growl & Wood
            setParam ("chainOrder", 2.0f); setParam ("source", 6.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setMics (0.0f, 0.14f, 1.02f, 0.0f, 0.48f, 0.32f, -0.64f, 0.74f, 0.18f, 0.64f, 0.74f, 0.18f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.38f);
            setParam ("eqHpf", 38.0f); setParam ("eqLowFreq", 1.0f); setParam ("eqLow", 1.5f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", 2.4f);
            setParam ("compType", 0.0f); setParam ("compThresh", -20.0f); setParam ("compScFilter", 1.0f);
            break;

        // =====================================================================
        // D. GUITAR AMP MIKING TECHNIQUES (23..31)
        // =====================================================================
        case 22: // 23. Guitar - On-Axis Cone Center (Bite)
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f); setParam ("roomDeMud", 1.0f);
            setMics (0.0f, 0.06f, 1.04f, -0.28f, 0.44f, 0.18f, -0.55f, 0.72f, 0.0f, 0.55f, 0.72f, 0.0f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.34f);
            setParam ("eqHpf", 85.0f); setParam ("eqMidFreq", 3.0f); setParam ("eqMid", 2.0f);
            setParam ("compType", 0.0f); setParam ("compThresh", -17.0f); setParam ("compMix", 0.75f);
            break;

        case 23: // 24. Guitar - Off-Axis Edge (Smooth)
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setMics (0.36f, 0.14f, 1.02f, -0.32f, 0.48f, 0.28f, -0.60f, 0.76f, 0.14f, 0.60f, 0.76f, 0.14f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.12f); setParam ("chamberDecay", 0.56f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.32f);
            setParam ("eqHpf", 80.0f); setParam ("eqMidFreq", 2.0f); setParam ("eqMid", 1.4f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 1.0f);
            setParam ("compType", 1.0f); setParam ("compThresh", -16.5f); setParam ("compMix", 0.75f);
            break;

        case 24: // 25. Guitar - Close + Room Blend (70s)
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("pairSpread", 1.15f); setParam ("roomAirTail", 0.38f);
            setMics (0.06f, 0.12f, 0.98f, 0.0f, 0.52f, 0.44f, -0.68f, 0.80f, 0.24f, 0.68f, 0.80f, 0.24f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.36f);
            setParam ("eqHpf", 80.0f); setParam ("eqMidFreq", 2.0f); setParam ("eqMid", 1.8f);
            setMicEq (2, 0, 140.0f, 2, 0.0f, 0, -1.6f, 1, -1.0f);
            setParam ("compType", 0.0f); setParam ("compThresh", -18.0f); setParam ("compMix", 0.80f);
            break;

        case 25: // 26. Guitar - Jimmy Page Distance (Volcano)
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 2.0f); setParam ("walls", 1.0f);
            setParam ("phaseAlign", 0.0f); setParam ("roomAirTail", 0.54f);
            setMics (0.0f, 0.48f, 0.92f, 0.0f, 0.66f, 0.46f, -0.82f, 0.88f, 0.42f, 0.82f, 0.88f, 0.42f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.40f);
            setParam ("eqHpf", 85.0f); setParam ("eqMidFreq", 2.0f); setParam ("eqMid", 1.6f);
            setFarEq (0, 160.0f, 2, 0.0f, 0, -2.0f, 0, 1.2f);
            setParam ("compType", 0.0f); setParam ("compThresh", -20.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 1.0f); setParam ("parCompAmt", 0.36f);
            break;

        case 26: // 27. Guitar - Mono to Stereo Haas Wall
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f);
            setParam ("phaseAlign", 0.0f); setParam ("roomDeMud", 1.0f);
            setMics (-0.92f, 0.10f, 0.96f, 0.0f, 0.45f, 0.0f, -0.80f, 0.50f, 0.0f, 0.92f, 0.62f, 0.92f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.30f);
            setParam ("eqHpf", 90.0f); setParam ("eqMidFreq", 2.0f); setParam ("eqMid", 1.4f);
            setParam ("compType", 0.0f); setParam ("compThresh", -17.0f); setParam ("compMix", 0.70f);
            break;

        case 27: // 28. Guitar - Distance Comb / Hollow Phase
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f);
            setParam ("phaseAlign", 0.0f); setParam ("roomDeMud", 1.0f);
            setMics (0.0f, 0.12f, 0.94f, 0.18f, 0.24f, 0.74f, -0.50f, 0.60f, 0.0f, 0.50f, 0.60f, 0.0f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.26f);
            setParam ("eqHpf", 95.0f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.4f);
            setParam ("compType", 0.0f); setParam ("compThresh", -17.5f); setParam ("compMix", 0.75f);
            break;

        case 28: // 29. Guitar - Out-of-Phase Indie / Funk
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f);
            setParam ("phaseAlign", 0.0f); setParam ("phaseInvert", 1.0f); setParam ("fanSpeed", 2.0f); setParam ("fanTarget", 1.0f); setParam ("fanDepth", 0.50f); setParam ("roomDeMud", 1.0f);
            setMics (0.0f, 0.10f, 0.90f, -0.18f, 0.22f, 0.62f, -0.68f, 0.42f, 0.34f, 0.68f, 0.48f, 0.34f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 3.0f); setParam ("consoleDrive", 0.18f);
            setParam ("eqHpf", 110.0f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 2.0f);
            setParam ("compType", 0.0f); setParam ("compThresh", -20.0f);
            break;

        case 29: // 30. Guitar Stereo - Dual Cab Studio Wall
            setParam ("chainOrder", 2.0f); setParam ("source", 5.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("roomDeMud", 1.0f); setParam ("pairSpread", 1.25f); setParam ("roomAirTail", 0.48f);
            setMics (0.0f, 0.18f, 0.96f, 0.0f, 0.52f, 0.38f, -0.78f, 0.80f, 0.32f, 0.78f, 0.80f, 0.32f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.18f); setParam ("chamberWidth", 1.25f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.28f);
            setParam ("eqHpf", 80.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.6f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.4f);
            setFarEq (3, 175.0f, 2, 0.0f, 0, -1.8f, 1, 1.2f);
            setParam ("compType", 1.0f); setParam ("compThresh", -16.0f); setParam ("compScFilter", 1.0f);
            break;

        case 30: // 31. Guitar Stereo - Shoegaze Fan Bloom
            setParam ("chainOrder", 2.0f); setParam ("source", 5.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("roomDeMud", 1.0f); setParam ("fanSpeed", 2.0f); setParam ("fanDepth", 0.44f); setParam ("roomAttack", 0.65f);
            setParam ("pairSpread", 1.32f); setParam ("roomAirTail", 0.64f);
            setMics (0.0f, 0.24f, 0.88f, 0.0f, 0.56f, 0.48f, -0.82f, 0.86f, 0.44f, 0.82f, 0.86f, 0.44f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.34f); setParam ("chamberDecay", 0.86f); setParam ("chamberWidth", 1.32f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.26f);
            setParam ("eqHpf", 85.0f); setParam ("eqMidFreq", 1.0f); setParam ("eqMid", -1.8f); setParam ("eqHighFreq", 3.0f); setParam ("eqHigh", 1.8f);
            setFarEq (1, 190.0f, 2, 0.0f, 2, -1.6f, 3, 2.2f);
            setParam ("compType", 1.0f); setParam ("compThresh", -16.5f); setParam ("compScFilter", 1.0f);
            break;

        // =====================================================================
        // E. DRUMS & PERCUSSION — CLASICAS & CREATIVAS (32..38)
        // =====================================================================
        case 31: // 32. Drums - Studio A Room Punch
            setParam ("chainOrder", 2.0f); setParam ("source", 1.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("pairSpread", 1.15f); setParam ("roomAirTail", 0.34f);
            setMics (0.0f, 0.20f, 0.95f, 0.0f, 0.52f, 0.48f, -0.74f, 0.82f, 0.38f, 0.74f, 0.82f, 0.38f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.28f);
            setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.2f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.8f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.4f);
            setMicEq (2, 2, 110.0f, 1, 1.2f, 0, -2.0f, 1, -1.4f);
            setFarEq (0, 125.0f, 1, 1.5f, 0, -2.2f, 0, -1.8f);
            setParam ("compType", 0.0f); setParam ("compThresh", -20.0f); setParam ("compMix", 0.85f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 1.0f); setParam ("parCompAmt", 0.40f);
            break;

        case 32: // 33. Drums - Studio B 70s Dead Booth
            setParam ("chainOrder", 2.0f); setParam ("source", 1.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f);
            setParam ("mainStereo", 1.0f); setParam ("roomAirTail", 0.22f);
            setMics (0.0f, 0.16f, 1.0f, 0.0f, 0.44f, 0.38f, -0.56f, 0.72f, 0.22f, 0.56f, 0.72f, 0.22f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.30f);
            setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.0f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.6f);
            setParam ("compType", 0.0f); setParam ("compThresh", -21.0f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 0.0f); setParam ("parCompAmt", 0.34f);
            break;

        case 33: // 34. Drums - Volcano Bonham Epic Hall
            setParam ("chainOrder", 2.0f); setParam ("source", 1.0f); setParam ("room", 2.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("phaseAlign", 0.0f); setParam ("pairSpread", 1.22f); setParam ("roomAirTail", 0.56f);
            setMics (0.0f, 0.18f, 0.92f, 0.0f, 0.54f, 0.48f, -0.82f, 0.88f, 0.50f, 0.82f, 0.88f, 0.50f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 2.0f); setParam ("chamberMix", 0.16f); setParam ("chamberDecay", 0.82f); setParam ("chamberPreDelay", 30.0f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.28f);
            setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.2f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.5f);
            setMicEq (2, 0, 95.0f, 1, 1.8f, 0, -2.0f, 0, -1.6f);
            setFarEq (0, 115.0f, 1, 2.2f, 0, -2.4f, 0, -2.0f);
            setParam ("compType", 0.0f); setParam ("compThresh", -21.0f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 1.0f); setParam ("parCompAmt", 0.48f);
            break;

        case 34: // 35. Drums - Glyn Johns Asymmetric Kit
            setParam ("chainOrder", 2.0f); setParam ("source", 1.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("phaseAlign", 0.0f); setParam ("roomAirTail", 0.42f);
            setMics (0.0f, 0.24f, 0.92f, -0.18f, 0.46f, 0.34f, -0.58f, 0.42f, 0.46f, 0.82f, 0.72f, 0.44f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.26f);
            setParam ("eqLowFreq", 2.0f); setParam ("eqLow", 1.8f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 1.2f);
            setParam ("compType", 2.0f); setParam ("compThresh", -16.0f); setParam ("compScFilter", 1.0f);
            break;

        case 35: // 36. Drums - Transient-Safe Room Bloom
            setParam ("chainOrder", 2.0f); setParam ("source", 1.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("roomAttack", 0.50f); setParam ("pairSpread", 1.24f); setParam ("roomAirTail", 0.48f);
            setMics (0.0f, 0.14f, 0.98f, 0.0f, 0.56f, 0.56f, -0.78f, 0.84f, 0.46f, 0.78f, 0.84f, 0.46f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.24f);
            setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 1.8f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.6f);
            setFarEq (3, 130.0f, 2, 0.0f, 0, -2.0f, 1, -1.5f);
            setParam ("compType", 0.0f); setParam ("compThresh", -18.5f); setParam ("compMix", 0.75f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 1.0f); setParam ("parCompAmt", 0.42f);
            break;

        case 36: // 37. Creative - Drums Thru Mono Guitar Cab
            setParam ("chainOrder", 2.0f); setParam ("source", 4.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f);
            setMics (0.0f, 0.14f, 0.96f, 0.0f, 0.44f, 0.42f, -0.58f, 0.70f, 0.22f, 0.58f, 0.70f, 0.22f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.62f);
            setParam ("eqHpf", 110.0f); setParam ("eqMidFreq", 2.0f); setParam ("eqMid", 2.8f);
            setParam ("compType", 0.0f); setParam ("compThresh", -26.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 0.0f); setParam ("parCompAmt", 0.52f);
            break;

        case 37: // 38. Creative - Psych Fan Drum Room
            setParam ("chainOrder", 2.0f); setParam ("source", 1.0f); setParam ("room", 2.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("phaseAlign", 0.0f); setParam ("fanSpeed", 2.0f); setParam ("fanTarget", 2.0f); setParam ("fanReverse", 1.0f); setParam ("fanDepth", 0.55f); setParam ("roomAttack", 0.25f);
            setParam ("pairSpread", 1.32f); setParam ("roomAirTail", 0.58f);
            setMics (0.0f, 0.18f, 0.90f, 0.0f, 0.54f, 0.58f, -0.80f, 0.84f, 0.48f, 0.80f, 0.84f, 0.48f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.28f);
            setParam ("compType", 0.0f); setParam ("compThresh", -19.0f); setParam ("compScFilter", 1.0f);
            break;

        // =====================================================================
        // F. AUX 100% WET BUS (39)
        // =====================================================================
        case 38: // 39. Aux 100% Wet - Abbey Road Chamber 3
            setParam ("mode", 0.0f); setParam ("chainOrder", 0.0f); setParam ("roomOn", 0.0f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 1.0f);
            setParam ("chamberDecay", 0.78f); setParam ("chamberPreDelay", 32.0f); setParam ("chamberWidth", 1.15f);
            setParam ("eqOn", 1.0f); setParam ("eqType", 3.0f); setParam ("eqTubeModel", 3.0f); setParam ("consoleDrive", 0.0f);
            setParam ("eqHpf", 280.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -3.0f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", -3.5f);
            setParam ("compOn", 0.0f);
            break;

        default: break;
    }

    const int finalSrc = pSource != nullptr ? static_cast<int> (pSource->load (std::memory_order_relaxed)) : 0;
    sourceBox.setSelectedItemIndex (finalSrc, juce::dontSendNotification);
    const int  finalFan = pFanSpeed   != nullptr ? static_cast<int> (pFanSpeed->load (std::memory_order_relaxed))  : 0;
    const int  finalTgt = pFanTarget  != nullptr ? static_cast<int> (pFanTarget->load (std::memory_order_relaxed)) : 0;
    const bool finalRev = pFanReverse != nullptr && pFanReverse->load (std::memory_order_relaxed) >= 0.5f;
    updateFanButtonUI  (finalFan);
    updateFanTargetUI  (finalTgt, finalFan);
    updateFanReverseUI (finalRev, finalFan);
    const auto eqSlotU = static_cast<size_t> (std::clamp (activeEqSlot, 0, 3));
    const int finalEq = pEqSlotType[eqSlotU] != nullptr ? static_cast<int> (pEqSlotType[eqSlotU]->load (std::memory_order_relaxed)) : 0;
    lastEqModelIdx = -1;
    updateEqFreqLabelsForModel (finalEq);
    updateMonitorBoxForSource (finalSrc);
    updateChamberDecayFormatting (pChamberType != nullptr ? static_cast<int> (pChamberType->load (std::memory_order_relaxed)) : 1);
}

void BenBocazStudioProEditor::rebuildPresetMenu (const juce::String& selectPathOrEmpty, int selectFactoryIdx)
{
    static const juce::StringArray factoryNames {
        "01. Default - Blank Canvas",
        "02. Vocal - Studio A Lead Pro",
        "03. Vocal - Studio B Intimate Dry",
        "04. Vocal - Mod SM7B to Sony C-800G",
        "05. Vocal - Tight Haas Doubler (L/R)",
        "06. Vocal - Wide Chorus + Room Bloom",
        "07. Vocal - El Rayo 76 Vocal Slam",
        "08. Vocal - Backing Vocals Bus Spread",
        "09. Creative - Vocal Thru Mono Guitar Cab",
        "10. Synth - Analog Room Depth (Ensemble)",
        "11. Synth - Pad Ceiling Fan Swirl (Drift)",
        "12. Synth/Keys - Rhodes Leslie Fan (Fast)",
        "13. Synth - Arpeggio Haas 3D Widener",
        "14. Synth - Distance Phaser / Comb Room",
        "15. Synth - Swedien Altec 604 Re-Mic",
        "16. Synth - Swedien NS-10M Punch",
        "17. Piano - Creative Fan Drift Chamber",
        "18. Bass Synth - Sub Anchor + Wide Top",
        "19. Bass Synth - Re-Amped Bass Cab Grit",
        "20. Bass Synth - Club Wedge (Volcano)",
        "21. Bass Guitar - Warm Motown (El Gringo NY)",
        "22. Bass Guitar - Rock Growl & Wood",
        "23. Guitar - On-Axis Cone Center (Bite)",
        "24. Guitar - Off-Axis Edge (Smooth)",
        "25. Guitar - Close + Room Blend (70s)",
        "26. Guitar - Jimmy Page Distance (Volcano)",
        "27. Guitar - Mono to Stereo Haas Wall",
        "28. Guitar - Distance Comb / Hollow Phase",
        "29. Guitar - Out-of-Phase Indie / Funk",
        "30. Guitar Stereo - Dual Cab Studio Wall",
        "31. Guitar Stereo - Shoegaze Fan Bloom",
        "32. Drums - Studio A Room Punch",
        "33. Drums - Studio B 70s Dead Booth",
        "34. Drums - Volcano Bonham Epic Hall",
        "35. Drums - Glyn Johns Asymmetric Kit",
        "36. Drums - Transient-Safe Room Bloom",
        "37. Creative - Drums Thru Mono Guitar Cab",
        "38. Creative - Psych Fan Drum Room",
        "39. Aux 100% Wet - Abbey Road Chamber 3"
    };

    presetEntries.clear();
    presetBox.clear (juce::dontSendNotification);

    presetBox.addSectionHeading ("FACTORY (39)");
    for (int i = 0; i < factoryNames.size(); ++i)
    {
        const int id = i + 1;
        presetBox.addItem (factoryNames[i], id);
        PresetEntry e;
        e.menuId      = id;
        e.isFactory   = true;
        e.factoryIdx  = i;
        e.bankName    = "Factory";
        e.displayName = factoryNames[i];
        presetEntries.push_back (e);
    }

    int nextId = 100;
    const auto rootDir = BenBocazStudioProProcessor::getPresetsRootFolder();
    if (rootDir.isDirectory())
    {
        // Presets sueltos en la raiz (si existen)
        juce::Array<juce::File> rootFiles;
        rootDir.findChildFiles (rootFiles, juce::File::findFiles, false, "*.shpreset;*.xml");
        rootFiles.sort();
        if (! rootFiles.isEmpty())
        {
            presetBox.addSeparator();
            presetBox.addSectionHeading ("CUSTOM");
            for (const auto& f : rootFiles)
            {
                const int id = nextId++;
                const auto name = f.getFileNameWithoutExtension();
                presetBox.addItem (name, id);
                PresetEntry e;
                e.menuId      = id;
                e.isFactory   = false;
                e.bankName    = "Custom";
                e.displayName = name;
                e.file        = f;
                presetEntries.push_back (e);
            }
        }

        // Subcarpetas = Bancos / Packs (User primero, luego Packs alfabeticos)
        juce::Array<juce::File> bankDirs;
        rootDir.findChildFiles (bankDirs, juce::File::findDirectories, false);
        bankDirs.sort();

        std::vector<juce::File> orderedDirs;
        for (const auto& d : bankDirs)
            if (d.getFileName().equalsIgnoreCase ("User"))
                orderedDirs.push_back (d);
        for (const auto& d : bankDirs)
            if (! d.getFileName().equalsIgnoreCase ("User"))
                orderedDirs.push_back (d);

        for (const auto& dir : orderedDirs)
        {
            juce::Array<juce::File> files;
            dir.findChildFiles (files, juce::File::findFiles, false, "*.shpreset;*.xml");
            files.sort();
            if (files.isEmpty()) continue;

            presetBox.addSeparator();
            presetBox.addSectionHeading (dir.getFileName().toUpperCase());
            for (const auto& f : files)
            {
                const int id = nextId++;
                const auto name = f.getFileNameWithoutExtension();
                presetBox.addItem ("[" + dir.getFileName() + "] " + name, id);
                PresetEntry e;
                e.menuId      = id;
                e.isFactory   = false;
                e.bankName    = dir.getFileName();
                e.displayName = name;
                e.file        = f;
                presetEntries.push_back (e);
            }
        }
    }

    int targetMenuId = 1;
    bool matched = false;
    if (selectPathOrEmpty.isNotEmpty())
    {
        for (const auto& e : presetEntries)
        {
            if (! e.isFactory && e.file.getFullPathName() == selectPathOrEmpty)
            {
                targetMenuId = e.menuId;
                matched = true;
                break;
            }
        }
    }
    if (! matched && selectFactoryIdx >= 0 && selectFactoryIdx < factoryNames.size())
        targetMenuId = selectFactoryIdx + 1;

    activePresetMenuId = targetMenuId;
    presetBox.setSelectedId (targetMenuId, juce::dontSendNotification);
}

void BenBocazStudioProEditor::syncPresetBoxSelectionOnly (const juce::String& selectPathOrEmpty, int selectFactoryIdx)
{
    if (presetEntries.empty())
    {
        rebuildPresetMenu (selectPathOrEmpty, selectFactoryIdx);
        return;
    }

    int targetMenuId = 1;
    bool matched = false;
    if (selectPathOrEmpty.isNotEmpty())
    {
        for (const auto& e : presetEntries)
        {
            if (! e.isFactory && e.file.getFullPathName() == selectPathOrEmpty)
            {
                targetMenuId = e.menuId;
                matched = true;
                break;
            }
        }
    }
    if (! matched && selectFactoryIdx >= 0 && selectFactoryIdx < 40)
        targetMenuId = selectFactoryIdx + 1;

    activePresetMenuId = targetMenuId;
    presetBox.setSelectedId (targetMenuId, juce::dontSendNotification);
}

void BenBocazStudioProEditor::selectPresetByMenuId (int menuId)
{
    for (const auto& e : presetEntries)
    {
        if (e.menuId != menuId) continue;

        activePresetMenuId = menuId;
        if (e.isFactory)
        {
            audioProcessor.apvts.state.setProperty ("currentPreset", e.factoryIdx, nullptr);
            audioProcessor.apvts.state.removeProperty ("currentPresetPath", nullptr);
            applyFactoryPreset (e.factoryIdx);
        }
        else if (e.file.existsAsFile())
        {
            if (audioProcessor.loadPresetFromFile (e.file, ioLockBtn.getToggleState()))
            {
                lastStateRevision = audioProcessor.getStateRevision();
                const int finalSrc = pSource != nullptr ? static_cast<int> (pSource->load (std::memory_order_relaxed)) : 0;
                updateMonitorBoxForSource (finalSrc);
                const int finalCh = pChamberType != nullptr ? static_cast<int> (pChamberType->load (std::memory_order_relaxed)) : 1;
                updateChamberDecayFormatting (finalCh);
                updateUndoRedoButtonsUI();
                roomPad.invalidateStage();
            }
        }
        return;
    }
}

void BenBocazStudioProEditor::stepPreset (int delta)
{
    if (presetEntries.empty()) return;
    int curPos = 0;
    for (size_t i = 0; i < presetEntries.size(); ++i)
    {
        if (presetEntries[i].menuId == activePresetMenuId)
        {
            curPos = static_cast<int> (i);
            break;
        }
    }
    const int n = static_cast<int> (presetEntries.size());
    const int nextPos = (curPos + delta + n) % n;
    const int nextId = presetEntries[static_cast<size_t> (nextPos)].menuId;
    presetBox.setSelectedId (nextId, juce::sendNotificationSync);
}

void BenBocazStudioProEditor::showPresetPackMenu()
{
    bool canDeleteCurrent = false;
    juce::File currentUserFile;
    for (const auto& e : presetEntries)
    {
        if (e.menuId == activePresetMenuId && ! e.isFactory && e.file.existsAsFile())
        {
            canDeleteCurrent = true;
            currentUserFile = e.file;
            break;
        }
    }

    juce::PopupMenu menu;
    menu.addItem (1, "Save Preset As (.shpreset)...");
    menu.addItem (2, "Import Preset Pack (.zip / .shpreset)...");
    menu.addSeparator();
    menu.addItem (3, "Delete Current User Preset", canDeleteCurrent);
    menu.addItem (4, "Refresh Banks");
    menu.addItem (5, "Open Presets Folder in Finder");

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetMenuBtn),
                        [this, currentUserFile] (int result)
    {
        if (result == 1)      openSavePresetDialog();
        else if (result == 2) openImportPackDialog();
        else if (result == 3 && currentUserFile.existsAsFile())
        {
            currentUserFile.moveToTrash();
            audioProcessor.apvts.state.removeProperty ("currentPresetPath", nullptr);
            rebuildPresetMenu ({}, static_cast<int> (audioProcessor.apvts.state.getProperty ("currentPreset", 0)));
        }
        else if (result == 4)
        {
            rebuildPresetMenu (audioProcessor.apvts.state.getProperty ("currentPresetPath").toString(),
                               static_cast<int> (audioProcessor.apvts.state.getProperty ("currentPreset", 0)));
        }
        else if (result == 5)
        {
            auto dir = BenBocazStudioProProcessor::getPresetsRootFolder().getChildFile ("User");
            dir.createDirectory();
            dir.getParentDirectory().revealToUser();
        }
    });
}

void BenBocazStudioProEditor::openSavePresetDialog()
{
    auto userDir = BenBocazStudioProProcessor::getPresetsRootFolder().getChildFile ("User");
    userDir.createDirectory();
    auto defaultFile = userDir.getChildFile ("My Shangrila Preset.shpreset");

    fileChooser = std::make_unique<juce::FileChooser> ("Save Shangrila Studios Preset (.shpreset)", defaultFile, "*.shpreset");
    auto flags = juce::FileBrowserComponent::saveMode
               | juce::FileBrowserComponent::canSelectFiles
               | juce::FileBrowserComponent::warnAboutOverwriting;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        auto target = fc.getResult();
        if (target == juce::File()) return;
        if (! target.hasFileExtension (".shpreset"))
            target = target.withFileExtension (".shpreset");

        if (audioProcessor.savePresetToFile (target))
        {
            audioProcessor.apvts.state.setProperty ("currentPresetPath", target.getFullPathName(), nullptr);
            rebuildPresetMenu (target.getFullPathName(), -1);
        }
    });
}

void BenBocazStudioProEditor::openImportPackDialog()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Import Preset Pack (.zip or .shpreset)", juce::File{}, "*.zip;*.shpreset");
    auto flags = juce::FileBrowserComponent::openMode
               | juce::FileBrowserComponent::canSelectFiles
               | juce::FileBrowserComponent::canSelectMultipleItems;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        const auto results = fc.getResults();
        if (results.isEmpty()) return;

        auto rootDir = BenBocazStudioProProcessor::getPresetsRootFolder();
        rootDir.createDirectory();
        juce::String firstImportedPath;

        for (const auto& f : results)
        {
            if (! f.existsAsFile()) continue;

            if (f.hasFileExtension (".zip"))
            {
                juce::ZipFile zip (f);
                auto bankDir = rootDir.getChildFile (f.getFileNameWithoutExtension());
                bankDir.createDirectory();

                for (int i = 0; i < zip.getNumEntries(); ++i)
                {
                    if (const auto* entry = zip.getEntry (i))
                    {
                        if (entry->isSymbolicLink || entry->filename.endsWithChar ('/')) continue;
                        if (entry->filename.contains ("__MACOSX") || entry->filename.startsWithChar ('.')) continue;

                        const juce::String rawName  = entry->filename.replaceCharacter ('\\', '/');
                        const juce::String safeName = rawName.fromLastOccurrenceOf ("/", false, false);
                        if (safeName.isEmpty() || safeName.startsWithChar ('.')) continue;
                        if (! safeName.endsWithIgnoreCase (".shpreset") && ! safeName.endsWithIgnoreCase (".xml"))
                            continue;

                        auto destFile = bankDir.getChildFile (safeName);
                        if (auto stream = std::unique_ptr<juce::InputStream> (zip.createStreamForEntry (i)))
                        {
                            destFile.deleteFile();
                            if (auto out = destFile.createOutputStream())
                            {
                                out->writeFromInputStream (*stream, -1);
                                out->flush();
                                if (firstImportedPath.isEmpty())
                                    firstImportedPath = destFile.getFullPathName();
                            }
                        }
                    }
                }
            }
            else if (f.hasFileExtension (".shpreset") || f.hasFileExtension (".xml"))
            {
                auto userDir = rootDir.getChildFile ("User");
                userDir.createDirectory();
                auto destFile = userDir.getChildFile (f.getFileName());
                if (f.copyFileTo (destFile) && firstImportedPath.isEmpty())
                    firstImportedPath = destFile.getFullPathName();
            }
        }

        rebuildPresetMenu (firstImportedPath.isNotEmpty()
                               ? firstImportedPath
                               : audioProcessor.apvts.state.getProperty ("currentPresetPath").toString(),
                           static_cast<int> (audioProcessor.apvts.state.getProperty ("currentPreset", 0)));
    });
}

void BenBocazStudioProEditor::updateAbButtonsUI()
{
    lastAbSlotUi = audioProcessor.getActiveAbSlot();
    abABtn.setToggleState (lastAbSlotUi == 0, juce::dontSendNotification);
    abBBtn.setToggleState (lastAbSlotUi == 1, juce::dontSendNotification);
    abCopyBtn.setButtonText (lastAbSlotUi == 0 ? "A>B" : "B>A");
}

void BenBocazStudioProEditor::updateUndoRedoButtonsUI()
{
    lastCanUndo = audioProcessor.canUndo();
    lastCanRedo = audioProcessor.canRedo();
    undoBtn.setEnabled (lastCanUndo);
    redoBtn.setEnabled (lastCanRedo);
    undoBtn.repaint();
    redoBtn.repaint();
}

void BenBocazStudioProEditor::updateChamberDecayFormatting (int chamberIdx)
{
    lastChamberTypeIdx = std::clamp (chamberIdx, 0, 4);
    static constexpr std::array<float, 4> naturalRt60 { 1.9f, 3.8f, 5.6f, 3.4f };

    if (lastChamberTypeIdx == 4)
    {
        chDecayLbl.setText ("DECAY (IR)", juce::dontSendNotification);
        chDecaySlider.textFromValueFunction = [] (double val)
        {
            return juce::String (static_cast<int> (std::round (val * 100.0))) + "%";
        };
    }
    else
    {
        const float maxSec = naturalRt60[static_cast<size_t> (lastChamberTypeIdx)];
        const float minSec = maxSec * 0.15f;
        chDecayLbl.setText ("DECAY (" + juce::String (minSec, 1) + "-" + juce::String (maxSec, 1) + "s)",
                            juce::dontSendNotification);
        chDecaySlider.textFromValueFunction = [maxSec] (double val)
        {
            const float sec = static_cast<float> (val) * maxSec;
            return juce::String (sec, sec < 1.0f ? 2 : 1) + " s";
        };
    }
    chDecaySlider.updateText();
}

void BenBocazStudioProEditor::openIRFileChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Select Studio or Chamber IR (.wav)", juce::File{}, "*.wav;*.aiff;*.aif");
    auto flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;

    fileChooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
    {
        auto file = fc.getResult();
        if (file.existsAsFile())
        {
            audioProcessor.loadCustomIR (file);
            lastIrName = audioProcessor.getLoadedIRName();
            irNameLbl.setText (lastIrName, juce::dontSendNotification);
            chamberBox.setSelectedItemIndex (4, juce::sendNotification);
        }
    });
}

void BenBocazStudioProEditor::setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text,
                                         StudioKnobStyle style, int dragSensitivityPx)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 14);
    slider.setNumDecimalPlacesToDisplay (2);
    slider.setMouseDragSensitivity (std::max (160, dragSensitivityPx));
    slider.setVelocityBasedMode (false);
    slider.getProperties().set ("knobStyle", static_cast<int> (style));
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xfff2e8d6));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    canvasRoot.addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, juce::Colour (0xffeae0ce));
    label.setFont (juce::Font (juce::FontOptions (8.8f).withStyle ("Bold")));
    canvasRoot.addAndMakeVisible (label);
}

void BenBocazStudioProEditor::setupStandKnob (juce::Slider& slider, juce::TextButton& selectBtn, const juce::String& text, int standIdx)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 14);
    slider.setNumDecimalPlacesToDisplay (2);
    slider.setMouseDragSensitivity (350);
    slider.setVelocityBasedMode (false);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffe0d1b8));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.onDragStart = [this, standIdx] { roomPad.setSelectedStand (standIdx); };
    canvasRoot.addAndMakeVisible (slider);

    selectBtn.setButtonText (text);
    selectBtn.setClickingTogglesState (false);
    selectBtn.getProperties().set ("consoleKeycap", true);
    selectBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffc9bba6));
    selectBtn.setColour (juce::TextButton::textColourOnId,  juce::Colour (0xfffff3dc));
    selectBtn.onClick = [this, standIdx] { roomPad.setSelectedStand (standIdx); };
    canvasRoot.addAndMakeVisible (selectBtn);
}

void BenBocazStudioProEditor::setupCombo (juce::ComboBox& box, const juce::StringArray& items, juce::Label& label, const juce::String& text)
{
    box.addItemList (items, 1);
    canvasRoot.addAndMakeVisible (box);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setColour (juce::Label::textColourId, juce::Colour (0xffc9b89e));
    label.setFont (juce::Font (juce::FontOptions (8.9f).withStyle ("Bold")));
    canvasRoot.addAndMakeVisible (label);
}

void BenBocazStudioProEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff120e0b));
}

void BenBocazStudioProEditor::setViewMode (EditorViewMode nextMode)
{
    if (viewMode == nextMode) return;
    const bool wasRack = (viewMode == EditorViewMode::Rack);
    viewMode = nextMode;
    const bool isRack = (viewMode == EditorViewMode::Rack);

    // En Modo Rack siempre refleja el MAIN CONSOLE EQ para cero ambiguedad
    if (isRack && activeEqSlot != 0)
        setActiveEqSlot (0);

    updateViewModeButtonsUI();
    updateRackRoomStatusUI();

    const int logH = isRack ? 470 : 790;

    // Pre-hornea el fondo 2x y acomoda controles ANTES de redimensionar la ventana -> 0 sobresaltos!
    (void) assets->getOrCreateEditorBg (1260, logH, viewMode);
    canvasRoot.setBounds (0, 0, 1260, logH);
    layoutControls();

    if (wasRack != isRack)
    {
        const juce::ScopedValueSetter<bool> switchGuard (isSwitchingViewMode, true);
        const float sc = std::clamp (uiScaleDirty ? pendingUiScale : lastSavedUiScale, 0.75f, 1.35f);
        const int targetW = static_cast<int> (std::round (1260.0f * sc));
        const int targetH = static_cast<int> (std::round (static_cast<float> (logH) * sc));

        canvasRoot.setTransform (juce::AffineTransform::scale (sc));

        if (auto* c = getConstrainer())
            c->setFixedAspectRatio (0.0);
        setResizeLimits (945, static_cast<int> (std::round (logH * 0.75f)),
                         1701, static_cast<int> (std::round (logH * 1.35f)));
        setSize (targetW, targetH);
        if (auto* c = getConstrainer())
            c->setFixedAspectRatio (1260.0 / static_cast<double> (logH));
    }

    repaint();
    canvasRoot.repaint();
}

void BenBocazStudioProEditor::updateViewModeButtonsUI()
{
    viewRackBtn.setToggleState   (viewMode == EditorViewMode::Rack,   juce::dontSendNotification);
    viewStudioBtn.setToggleState (viewMode == EditorViewMode::Studio, juce::dontSendNotification);
    viewStageBtn.setToggleState  (viewMode == EditorViewMode::Stage,  juce::dontSendNotification);
}

void BenBocazStudioProEditor::updateRackRoomStatusUI()
{
    lastRoomOnUi  = (pRoomOn == nullptr) || (pRoomOn->load (std::memory_order_relaxed) >= 0.5f);
    lastRoomIdxUi = pRoom != nullptr ? std::clamp (static_cast<int> (pRoom->load (std::memory_order_relaxed)), 0, 2) : 0;
    static constexpr std::array<const char*, 3> rmNames { "STUDIO A", "STUDIO B", "VOLCANO" };
    rackRoomBtn.setToggleState (lastRoomOnUi, juce::dontSendNotification);
    rackRoomBtn.setButtonText  (lastRoomOnUi ? (juce::String ("ROOM ON: ") + rmNames[static_cast<size_t> (lastRoomIdxUi)])
                                             : "ROOM: BYPASSED");
}

void BenBocazStudioProEditor::resized()
{
    const float scaleX = static_cast<float> (getWidth()) / 1260.0f;
    const float scale  = std::clamp (scaleX, 0.75f, 1.35f);
    const float offX   = std::max (0.0f, (static_cast<float> (getWidth()) - 1260.0f * scale) * 0.5f);
    // Anclado arriba (offY = 0) y escalado por ancho: cero salto/encogimiento mientras Logic ajusta la ventana AU!
    canvasRoot.setTransform (juce::AffineTransform::scale (scale).translated (offX, 0.0f));

    if (! isSwitchingViewMode && std::abs (scale - pendingUiScale) > 0.003f)
    {
        pendingUiScale = scale;
        uiScaleDirty   = true;
    }
}

void BenBocazStudioProEditor::layoutControls()
{
    modeLbl.setBounds       (390, 10, 96, 13);  modeBox.setBounds       (390, 25, 100, 25);
    chainLbl.setBounds      (500, 10, 165, 13); chainBox.setBounds      (500, 25, 176, 25);
    phaseAlignBtn.setBounds (688, 9,  112, 23);
    phaseInvBtn.setBounds   (688, 36, 112, 23);
    vuMeter.setBounds       (812, 6,  312, 56);
    vuModeBtn.setBounds     (1134, 20, 94, 26);

    presetLbl.setBounds     (26,  73, 48,  22);
    prevPresetBtn.setBounds (76,  73, 22,  22);
    presetBox.setBounds     (100, 73, 212, 22);
    nextPresetBtn.setBounds (314, 73, 22,  22);
    presetMenuBtn.setBounds (340, 73, 44,  22);

    abABtn.setBounds        (394, 73, 23,  22);
    abBBtn.setBounds        (419, 73, 23,  22);
    abCopyBtn.setBounds     (444, 73, 34,  22);
    undoBtn.setBounds       (484, 73, 23,  22);
    redoBtn.setBounds       (509, 73, 23,  22);

    snapCenterBtn.setBounds (546, 73, 104, 22);
    link34Btn.setBounds     (656, 73, 82,  22);
    centerSelBtn.setBounds  (744, 73, 92,  22);
    rackRoomBtn.setBounds   (546, 73, 168, 22);

    hqModeBtn.setBounds     (890,  73, 130, 22);
    tipsBtn.setBounds       (1026, 73, 66,  22);
    viewRackBtn.setBounds   (1098, 73, 42,  22);
    viewStudioBtn.setBounds (1142, 73, 48,  22);
    viewStageBtn.setBounds  (1192, 73, 44,  22);

    const bool isRack   = (viewMode == EditorViewMode::Rack);
    const bool isStage  = (viewMode == EditorViewMode::Stage);
    const bool isStudio = (viewMode == EditorViewMode::Studio);

    loadIRBtn.setButtonText (isRack ? "IR" : "LOAD IR (.WAV)");

    // Visibilidad limpia por modo
    snapCenterBtn.setVisible (! isRack);
    link34Btn.setVisible     (! isRack);
    centerSelBtn.setVisible  (! isRack);
    rackRoomBtn.setVisible   (isRack);

    for (auto* c : std::initializer_list<juce::Component*> {
        &roomPad, &fanControlPill, &fanTargetBtn, &fanRevBtn, &roomDeMudBtn, &mainStereoBtn, &roomOnBtn,
        &mic1SelBtn, &mic1GainSlider, &solo1Btn,
        &mic2SelBtn, &mic2GainSlider, &solo2Btn,
        &mic3SelBtn, &mic3GainSlider, &solo3Btn,
        &mic4SelBtn, &mic4GainSlider, &solo4Btn,
        &pairWidthLbl, &pairWidthSlider, &roomAttackLbl, &roomAttackSlider, &deccaWidthLbl, &deccaWidthSlider
    })
    {
        c->setVisible (! isRack);
    }

    // Controles visibles en RACK y STUDIO (ocultos en STAGE)
    for (auto* c : std::initializer_list<juce::Component*> {
        &vocalModBtn, &eqTubeBox, &inGainLbl, &inGainSlider, &driveLbl, &driveSlider,
        &eqOnBtn, &eqTypeBox, &eqHpfKnob, &eqLowDualKnob, &eqMidDualKnob, &eqHighDualKnob,
        &compOnBtn, &compBox, &parCompOnBtn, &compThreshLbl, &compThreshSlider, &compMixLbl, &compMixSlider,
        &chamberOnBtn, &chamberBox, &chMixLbl, &chMixSlider, &chDecayLbl, &chDecaySlider,
        &outGainLbl, &outGainSlider, &monoCheckBtn, &ioLockBtn
    })
    {
        c->setVisible (! isStage);
    }

    // Controles exclusivos de STUDIO (ocultos en RACK para mantenerlo limpio y despejado, y ocultos en STAGE)
    for (auto* c : std::initializer_list<juce::Component*> {
        &vocalSrcLbl, &vocalSrcBox, &vocalTgtLbl, &vocalTgtBox,
        &vocalInLbl, &vocalInSlider, &vocalOutLbl, &vocalOutSlider, &eqTubeLbl,
        &eqSlotMainBtn, &eqSlotMic2Btn, &eqSlotMic3Btn, &eqSlotMic4Btn, &eqSlotInfoLbl, &eqTypeLbl,
        &compLbl, &compScLinkBtn, &compScFiltBtn, &parAmtLbl, &parAmtSlider, &parRouteLbl, &parRouteBox,
        &chamberLbl, &loadIRBtn, &irNameLbl, &chPreLbl, &chPreSlider, &chWidthLbl, &chWidthSlider,
        &sourceLbl, &monitorLbl, &roomLbl, &wallsLbl
    })
    {
        c->setVisible (isStudio);
    }

    // Selectores de Stage visibles en STUDIO y tambien en STAGE (Expanded)!
    for (auto* c : std::initializer_list<juce::Component*> { &sourceBox, &monitorBox, &roomBox, &wallsBox })
        c->setVisible (! isRack);

    if (isRack)
    {
        vocalModBtn.setButtonText ("VOCAL MOD");

        // 1. PREAMP (x=24..200, y=108..458) — limpio, 2 perillas grandes apiladas
        vocalModBtn.setBounds    (36,  144, 152, 20);
        eqTubeBox.setBounds      (36,  172, 152, 23);
        inGainLbl.setBounds      (64,  214, 96,  12); inGainSlider.setBounds   (74,  228, 76, 88);
        driveLbl.setBounds       (64,  330, 96,  12); driveSlider.setBounds    (74,  344, 76, 88);

        // 2. ANALOG CONSOLE EQ (MAIN) (x=210..696, y=108..458) — amplio al centro, 4 perillas Neve generosas!
        eqOnBtn.setBounds        (224, 144, 76,  20);
        eqTypeBox.setBounds      (326, 168, 254, 24);
        eqHpfKnob.setBounds      (221, 218, 116, 174);
        eqLowDualKnob.setBounds  (337, 218, 116, 174);
        eqMidDualKnob.setBounds  (453, 218, 116, 174);
        eqHighDualKnob.setBounds (569, 218, 116, 174);

        // 3. COMPRESSOR (x=706..896, y=108..458) — grafito estriado, 2 perillas grandes apiladas
        compOnBtn.setBounds      (718, 144, 80,  20);
        parCompOnBtn.setBounds   (804, 144, 80,  20);
        compBox.setBounds        (718, 172, 166, 23);
        compThreshLbl.setBounds  (753, 214, 96,  12); compThreshSlider.setBounds (763, 228, 76, 88);
        compMixLbl.setBounds     (753, 330, 96,  12); compMixSlider.setBounds    (763, 344, 76, 88);

        // 4. ECHO CHAMBERS (x=906..1096, y=108..458) — cobre estriado, 2 perillas grandes apiladas
        chamberOnBtn.setBounds   (918, 144, 68,  20);
        chamberBox.setBounds     (918, 172, 166, 23);
        chMixLbl.setBounds       (953, 214, 96,  12); chMixSlider.setBounds      (963, 228, 76, 88);
        chDecayLbl.setBounds     (945, 330, 112, 12); chDecaySlider.setBounds    (963, 344, 76, 88);

        // 5. MASTER (x=1106..1236, y=108..458) — perilla grande OUTPUT + MONO e IN/OUT LOCK
        outGainLbl.setBounds     (1127, 206, 88, 12); outGainSlider.setBounds    (1128, 220, 86, 100);
        monoCheckBtn.setBounds   (1118, 370, 106, 22);
        ioLockBtn.setBounds      (1118, 400, 106, 22);
        return;
    }

    vocalModBtn.setButtonText ("VOCAL MIC MOD");

    if (isStage)
    {
        // Selectores directos de Source, Monitor, Room y Walls en la barra superior de Expanded Stage!
        sourceBox.setBounds      (200, 113, 124, 20);
        monitorBox.setBounds     (330, 113, 124, 20);
        roomBox.setBounds        (460, 113, 112, 20);
        wallsBox.setBounds       (578, 113, 118, 20);

        fanControlPill.setBounds (718, 113, 122, 20);
        fanTargetBtn.setBounds   (843, 113, 48,  20);
        fanRevBtn.setBounds      (894, 113, 22,  20);
        roomDeMudBtn.setBounds   (928,  113, 80,  20);
        mainStereoBtn.setBounds  (1016, 113, 114, 20);
        roomOnBtn.setBounds      (1138, 113, 86,  20);
        roomPad.setBounds        (36,   138, 1188, 534);

        const int yBtn = 678, yKnb = 698;
        mic1SelBtn.setBounds     (72,  yBtn, 76, 17); mic1GainSlider.setBounds   (76,  yKnb, 68, 68); solo1Btn.setBounds (146, yKnb + 18, 22, 22);
        mic2SelBtn.setBounds     (228, yBtn, 76, 17); mic2GainSlider.setBounds   (232, yKnb, 68, 68); solo2Btn.setBounds (302, yKnb + 18, 22, 22);
        mic3SelBtn.setBounds     (384, yBtn, 76, 17); mic3GainSlider.setBounds   (388, yKnb, 68, 68); solo3Btn.setBounds (458, yKnb + 18, 22, 22);
        mic4SelBtn.setBounds     (540, yBtn, 76, 17); mic4GainSlider.setBounds   (544, yKnb, 68, 68); solo4Btn.setBounds (614, yKnb + 18, 22, 22);
        pairWidthLbl.setBounds   (696, yBtn + 2, 92, 13); pairWidthSlider.setBounds  (708, yKnb, 68, 68);
        roomAttackLbl.setBounds  (850, yBtn + 2, 96, 13); roomAttackSlider.setBounds (864, yKnb, 68, 68);
        deccaWidthLbl.setBounds  (1012,yBtn + 2, 92, 13); deccaWidthSlider.setBounds (1024,yKnb, 68, 68);
        return;
    }

    // STUDIO (Vista normal completa 1260x790)
    vocalModBtn.setBounds    (36,  132, 232, 22);
    vocalSrcLbl.setBounds    (36,  158, 112, 12); vocalSrcBox.setBounds    (36,  171, 112, 22);
    vocalTgtLbl.setBounds    (156, 158, 112, 12); vocalTgtBox.setBounds    (156, 171, 112, 22);
    vocalInLbl.setBounds     (46,  198, 92,  12); vocalInSlider.setBounds  (56,  211, 70,  68);
    vocalOutLbl.setBounds    (166, 198, 92,  12); vocalOutSlider.setBounds (176, 211, 70,  68);

    sourceLbl.setBounds   (36,  294, 112, 12); sourceBox.setBounds   (36,  307, 112, 22);
    monitorLbl.setBounds  (156, 294, 112, 12); monitorBox.setBounds  (156, 307, 112, 22);
    roomLbl.setBounds     (36,  337, 112, 12); roomBox.setBounds     (36,  350, 112, 22);
    wallsLbl.setBounds    (156, 337, 112, 12); wallsBox.setBounds    (156, 350, 112, 22);

    eqTubeLbl.setBounds   (54,  404, 196, 12); eqTubeBox.setBounds   (54,  417, 196, 22);
    inGainLbl.setBounds   (46,  446, 92,  12); inGainSlider.setBounds (56,  460, 70, 82);
    driveLbl.setBounds    (166, 446, 92,  12); driveSlider.setBounds  (176, 460, 70, 82);

    fanControlPill.setBounds (432, 113, 122, 20);
    fanTargetBtn.setBounds   (557, 113, 48,  20);
    fanRevBtn.setBounds      (608, 113, 22,  20);
    roomDeMudBtn.setBounds  (640, 113, 80,  20);
    mainStereoBtn.setBounds (728, 113, 114, 20);
    roomOnBtn.setBounds     (850, 113, 86,  20);
    roomPad.setBounds       (304, 136, 632, 326);

    mic1SelBtn.setBounds    (306, 467, 68, 16); mic1GainSlider.setBounds   (308, 485, 60, 65); solo1Btn.setBounds (370, 501, 18, 18);
    mic2SelBtn.setBounds    (398, 467, 72, 16); mic2GainSlider.setBounds   (402, 485, 60, 65); solo2Btn.setBounds (464, 501, 18, 18);
    mic3SelBtn.setBounds    (494, 467, 68, 16); mic3GainSlider.setBounds   (496, 485, 60, 65); solo3Btn.setBounds (558, 501, 18, 18);
    mic4SelBtn.setBounds    (588, 467, 68, 16); mic4GainSlider.setBounds   (590, 485, 60, 65); solo4Btn.setBounds (652, 501, 18, 18);
    pairWidthLbl.setBounds  (680, 469, 78, 13); pairWidthSlider.setBounds  (689, 485, 60, 65);
    roomAttackLbl.setBounds (766, 469, 84, 13); roomAttackSlider.setBounds (778, 485, 60, 65);
    deccaWidthLbl.setBounds (858, 469, 76, 13); deccaWidthSlider.setBounds (866, 485, 60, 65);

    chamberOnBtn.setBounds (1154, 113, 70, 20);
    chamberLbl.setBounds   (972, 140, 160, 13); chamberBox.setBounds (972, 154, 252, 24);
    loadIRBtn.setBounds    (972, 186, 114, 24); irNameLbl.setBounds  (1092, 186, 132, 24);

    chMixLbl.setBounds   (990,  238, 96, 13); chMixSlider.setBounds   (998,  253, 80, 88);
    chDecayLbl.setBounds (1102, 238, 112, 13); chDecaySlider.setBounds (1118, 253, 80, 88);
    chPreLbl.setBounds   (990,  384, 96, 13); chPreSlider.setBounds   (998,  399, 80, 88);
    chWidthLbl.setBounds (1110, 384, 96, 13); chWidthSlider.setBounds (1118, 399, 80, 88);

    eqSlotMainBtn.setBounds  (178, 573, 54,  20);
    eqSlotMic2Btn.setBounds  (236, 573, 60,  20);
    eqSlotMic3Btn.setBounds  (300, 573, 62,  20);
    eqSlotMic4Btn.setBounds  (366, 573, 62,  20);
    eqOnBtn.setBounds        (516, 573, 72,  21);
    eqTypeLbl.setBounds      (38,  596, 80,  12); eqTypeBox.setBounds (124, 594, 210, 21);
    eqSlotInfoLbl.setBounds  (342, 595, 246, 20);
    eqHpfKnob.setBounds      (36,  620, 134, 148);
    eqLowDualKnob.setBounds  (174, 620, 134, 148);
    eqMidDualKnob.setBounds  (312, 620, 134, 148);
    eqHighDualKnob.setBounds (450, 620, 134, 148);

    compOnBtn.setBounds     (998, 573, 78, 21);
    compLbl.setBounds       (626, 595, 140, 12); compBox.setBounds       (626, 608, 152, 21);
    compScLinkBtn.setBounds (786, 595, 114, 19);
    compScFiltBtn.setBounds (786, 617, 114, 19);

    compThreshLbl.setBounds (632, 648, 86, 13); compThreshSlider.setBounds (638, 662, 74, 84);
    compMixLbl.setBounds    (762, 648, 86, 13); compMixSlider.setBounds    (768, 662, 74, 84);

    parCompOnBtn.setBounds  (930, 598, 144, 20);
    parAmtLbl.setBounds     (958, 624, 88,  12); parAmtSlider.setBounds (966, 637, 72, 78);
    parRouteLbl.setBounds   (934, 722, 136, 12); parRouteBox.setBounds  (934, 735, 136, 21);

    outGainLbl.setBounds    (1124, 598, 88,  13); outGainSlider.setBounds (1130, 612, 76, 88);
    monoCheckBtn.setBounds  (1114, 710, 108, 22);
    ioLockBtn.setBounds     (1114, 738, 108, 22);
}
