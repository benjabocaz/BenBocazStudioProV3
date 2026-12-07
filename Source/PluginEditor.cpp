#include "PluginEditor.h"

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
SharedStudioAssets::SharedStudioAssets()
{
#if HAS_CUSTOM_ASSETS
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        juce::String resName (BinaryData::namedResourceList[i]);
        int dataSize = 0;
        if (const char* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], dataSize))
        {
            auto img = juce::ImageFileFormat::loadFrom (data, static_cast<size_t> (dataSize));
            if (! img.isValid()) continue;

            if (resName.containsIgnoreCase ("neon_studios"))
            {
                auto n = fitImageToMax (img, 600, 200);
                removeBlackBackground (n);
                neonTitleImg = n;
            }
            else if (resName.containsIgnoreCase ("logo") || resName.containsIgnoreCase ("pte"))
            {
                logoImage = fitImageToMax (img, 720, 240);
            }
            else if (resName.containsIgnoreCase ("volcano"))
            {
                auto scaled = fitImageToMax (img, 1400, 700);
                if (resName.containsIgnoreCase ("closed"))
                    volcanoClosedImg = scaled;
                else
                    volcanoOpenImg = scaled;
            }
            else if (resName.containsIgnoreCase ("canyon"))
                canyonImg = fitImageToMax (img, 1400, 700);
            else if (resName.containsIgnoreCase ("shangri"))
                shangriLaImg = fitImageToMax (img, 1400, 700);
            else if (resName.containsIgnoreCase ("chassis") || resName.containsIgnoreCase ("wood"))
                chassisImage = fitImageToMax (img, 1600, 1000);
            else if (resName.containsIgnoreCase ("vocals"))
            {
                auto s = fitImageToMax (img, 520, 520); removeGreenScreen (s, false); sourceImgs[0] = s;
            }
            else if (resName.containsIgnoreCase ("drums"))
            {
                auto s = fitImageToMax (img, 520, 520); removeGreenScreen (s, false); sourceImgs[1] = s;
            }
            else if (resName.containsIgnoreCase ("ensemble"))
            {
                auto s = fitImageToMax (img, 520, 520); removeGreenScreen (s, false); sourceImgs[2] = s;
            }
            else if (resName.containsIgnoreCase ("monitors"))
            {
                auto s = fitImageToMax (img, 520, 520); removeGreenScreen (s, false); sourceImgs[3] = s;
            }
            else if (resName.containsIgnoreCase ("guitar_mono"))
            {
                auto s = fitImageToMax (img, 480, 480); removeGreenScreen (s, false); sourceImgs[4] = s;
            }
            else if (resName.containsIgnoreCase ("guitar_stereo"))
            {
                auto s = fitImageToMax (img, 480, 480); removeGreenScreen (s, true); sourceImgs[5] = s;
            }
            else if (resName.containsIgnoreCase ("bass"))
            {
                auto s = fitImageToMax (img, 480, 480); removeGreenScreen (s, false); sourceImgs[6] = s;
            }
            else if (resName.containsIgnoreCase ("far_l"))
            {
                auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); farMicImgs[0] = m;
            }
            else if (resName.containsIgnoreCase ("far_r"))
            {
                auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); farMicImgs[1] = m;
            }
            else if (resName.containsIgnoreCase ("main_mono"))
            {
                auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[0] = m;
            }
            else if (resName.containsIgnoreCase ("main_xy"))
            {
                auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[1] = m;
            }
            else if (resName.containsIgnoreCase ("stereo_pair"))
            {
                auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[2] = m;
            }
            else if (resName.containsIgnoreCase ("decca"))
            {
                auto m = fitImageToMax (img, 460, 460); removeGreenScreen (m, false); micImgs[3] = m;
            }
            else if (resName.containsIgnoreCase ("room"))
                shangriLaImg = fitImageToMax (img, 1400, 700);
        }
    }
#endif
}

const juce::Image& SharedStudioAssets::getOrCreateKnobCapCache (int diameterPx)
{
    const int d = std::clamp (diameterPx, 16, 160);
    auto it = knobCapCache.find (d);
    if (it != knobCapCache.end())
        return it->second;

    constexpr int scale = 2;
    const int pad = 6 * scale;
    const int imgSize = d * scale + pad * 2;
    juce::Image img (juce::Image::ARGB, imgSize, imgSize, true);

    const float cx = static_cast<float> (imgSize) * 0.5f;
    const float cy = static_cast<float> (imgSize) * 0.5f;
    const float R  = static_cast<float> (d * scale) * 0.5f;
    const float capR = R * 0.70f;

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

        // Falda exterior en baquelita vintage oscura
        juce::ColourGradient skirt (juce::Colour (0xff3c332c), cx - R * 0.55f, cy - R * 0.55f,
                                    juce::Colour (0xff0d0a08), cx + R * 0.65f, cy + R * 0.65f, true);
        g.setGradientFill (skirt);
        g.fillEllipse (cx - R, cy - R, R * 2.0f, R * 2.0f);

        g.setColour (juce::Colour (0xff7a6448).withAlpha (0.68f));
        g.drawEllipse (cx - R + 1.0f, cy - R + 1.0f, R * 2.0f - 2.0f, R * 2.0f - 2.0f, 1.5f);
    }

    // Tapa central de bronce torneado con reflejo anisotropico conico real + micro-surcos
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

                float lum = 0.56f + 0.28f * c2 + 0.10f * c1 + rings;
                if (rNorm > 0.88f)
                    lum += (rNorm - 0.88f) * 1.25f * (0.4f + 0.6f * std::max (0.0f, c1));

                lum = std::clamp (lum, 0.18f, 0.96f);

                const auto rCol = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (lum * 238.0f)), 0, 255));
                const auto gCol = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (lum * 184.0f)), 0, 255));
                const auto bCol = static_cast<juce::uint8> (std::clamp (static_cast<int> (std::round (lum * 108.0f)), 0, 255));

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
        g.setColour (juce::Colour (0xffd9ab62).withAlpha (0.68f));
        g.drawEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, 1.5f);
    }

    auto res = knobCapCache.emplace (d, std::move (img));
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

    g.fillAll (juce::Colour (0xff120e0b));

    auto r = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (w), static_cast<float> (h)).reduced (1.0f);
    g.setColour (juce::Colour (0xff120e0b));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (juce::Colour (0xff786043));
    g.drawRoundedRectangle (r, 5.0f, 1.5f);

    auto glass = r.reduced (3.5f);
    juce::ColourGradient lamp (juce::Colour (0xfff8db96), glass.getCentreX(), glass.getBottom(),
                               juce::Colour (0xffb88130), glass.getCentreX(), glass.getY(), true);
    g.setGradientFill (lamp);
    g.fillRoundedRectangle (glass, 3.0f);

    const float pivotX = glass.getCentreX();
    const float pivotY = glass.getBottom() + 14.0f;
    const float rad = glass.getHeight() + 5.0f;

    juce::Path scaleArc;
    scaleArc.addCentredArc (pivotX, pivotY, rad * 0.86f, rad * 0.86f, 0.0f, -0.75f, 0.75f, true);
    g.setColour (juce::Colour (0xff2b1e0d));
    g.strokePath (scaleArc, juce::PathStrokeType (1.4f));

    juce::Path redArc;
    redArc.addCentredArc (pivotX, pivotY, rad * 0.86f, rad * 0.86f, 0.0f, 0.35f, 0.75f, true);
    g.setColour (juce::Colour (0xffb52318));
    g.strokePath (redArc, juce::PathStrokeType (2.4f));

    g.setColour (juce::Colour (0xff2b1e0d));
    g.setFont (juce::Font (juce::FontOptions (9.2f).withStyle ("Bold")));
    g.drawText (showGR ? "GR  dB" : "VU  OUT", glass.reduced (6.0f, 2.0f), juce::Justification::bottomLeft);
    g.drawText ("-20    -10    -5    0   +3", glass.reduced (8.0f, 3.0f), juce::Justification::centredTop);

    cachedW = w;
    cachedH = h;
    return target;
}

const juce::Image& SharedStudioAssets::getOrCreateEditorBg (int width, int height, bool stageExpanded)
{
    const int w = std::max (1, width);
    const int h = std::max (1, height);

    juce::Image& target = stageExpanded ? bgExpanded : bgNormal;
    int& cachedW = stageExpanded ? bgExpW : bgNormW;
    int& cachedH = stageExpanded ? bgExpH : bgNormH;

    if (target.isValid() && cachedW == w && cachedH == h)
        return target;

    constexpr int retinaScale = 2;
    target = juce::Image (juce::Image::RGB, w * retinaScale, h * retinaScale, true);
    juce::Graphics g (target);
    g.addTransform (juce::AffineTransform::scale (static_cast<float> (retinaScale)));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    juce::Rectangle<int> bounds (0, 0, w, h);

    if (chassisImage.isValid())
    {
        g.drawImage (chassisImage, bounds.toFloat(), juce::RectanglePlacement::fillDestination);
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
                                               static_cast<float> (header.getY()) + 7.0f,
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
                                                   static_cast<float> (header.getY()) + 6.0f,
                                                   156.0f, 38.0f);
            g.drawImage (neonTitleImg, neonRect,
                         juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid | juce::RectanglePlacement::onlyReduceInSize);
        }
        else
        {
            g.setColour (juce::Colour (0xfff6ead4));
            g.setFont (juce::Font (juce::FontOptions (21.5f).withStyle ("Bold")));
            g.drawText ("STUDIOS",
                        juce::Rectangle<int> (header.getX() + 190, header.getY() + 12, 160, 28),
                        juce::Justification::centredLeft);
        }

        g.setColour (juce::Colour (0xffe5a94c));
        g.setFont (juce::Font (juce::FontOptions (9.0f).withStyle ("Bold")));
        g.drawText ("RUSTIC ANALOG ROOMS  |  3D 4-STAND RE-MIC  |  VOCAL MIC MOD",
                    juce::Rectangle<int> (header.getX() + 14, header.getY() + 50, 358, 14),
                    juce::Justification::centredLeft);
    }
    else
    {
        g.setColour (juce::Colour (0xfff6ead4));
        g.setFont (juce::Font (juce::FontOptions (21.0f).withStyle ("Bold")));
        g.drawText ("SHANGRILA STUDIOS", header.reduced (14, 8).removeFromTop (26), juce::Justification::centredLeft);

        g.setColour (juce::Colour (0xffe5a94c));
        g.setFont (juce::Font (juce::FontOptions (9.6f).withStyle ("Bold")));
        g.drawText ("RUSTIC ANALOG ROOMS  |  3D 4-STAND RE-MIC  |  VOCAL MIC MOD",
                    header.reduced (14, 0).withTrimmedTop (38), juce::Justification::centredLeft);
    }

    auto presetBar = bounds.removeFromTop (32);
    g.setColour (juce::Colour (0xff18120e).withAlpha (0.88f));
    g.fillRect (presetBar);
    g.setColour (juce::Colour (0xff5c4935).withAlpha (0.7f));
    g.drawHorizontalLine (presetBar.getBottom() - 1, static_cast<float> (presetBar.getX()), static_cast<float> (presetBar.getRight()));

    auto drawPanel = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (juce::Colour (0xff1a1511).withAlpha (0.78f));
        g.fillRoundedRectangle (r.toFloat(), 6.0f);
        g.setColour (juce::Colour (0xff785f44).withAlpha (0.85f));
        g.drawRoundedRectangle (r.toFloat(), 6.0f, 1.15f);

        g.setColour (juce::Colour (0xffa6885f));
        g.fillEllipse (static_cast<float> (r.getX() + 6), static_cast<float> (r.getY() + 6), 5.5f, 5.5f);
        g.fillEllipse (static_cast<float> (r.getRight() - 12), static_cast<float> (r.getY() + 6), 5.5f, 5.5f);

        g.setColour (juce::Colour (0xffe6ab50));
        g.setFont (juce::Font (juce::FontOptions (10.2f).withStyle ("Bold")));
        g.drawText (title, r.reduced (18, 5).removeFromTop (16), juce::Justification::centredLeft);
    };

    if (stageExpanded)
    {
        drawPanel ({ 24, 108, 1212, 668 }, "LIVE ROOM 3D STAGE  (EXPANDED VIEW)");
    }
    else
    {
        drawPanel ({ 24,   108, 256, 450 }, "VOCAL MIC MOD & SOURCE");
        drawPanel ({ 292,  108, 656, 450 }, "LIVE ROOM 3D STAGE");
        drawPanel ({ 960,  108, 276, 450 }, "ECHO CHAMBERS & IR");
        drawPanel ({ 24,   568, 576, 208 }, "ANALOG CONSOLE EQ");
        drawPanel ({ 612,  568, 476, 208 }, "OUTBOARD & PARALLEL COMP");
        drawPanel ({ 1100, 568, 136, 208 }, "MASTER");

        g.setColour (juce::Colour (0xff614e39).withAlpha (0.55f));
        g.drawHorizontalLine (286, 36.0f, 268.0f);
        g.drawHorizontalLine (394, 36.0f, 268.0f);
        g.drawVerticalLine (916, 598.0f, 766.0f);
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
            activeRoom = volcanoOpenImg.isValid() ? volcanoOpenImg : volcanoClosedImg;
        else
            activeRoom = volcanoClosedImg.isValid() ? volcanoClosedImg : volcanoOpenImg;
    }
    else if (rIdx == 1)
    {
        activeRoom = canyonImg.isValid() ? canyonImg : shangriLaImg;
    }
    else
    {
        activeRoom = shangriLaImg.isValid() ? shangriLaImg : canyonImg;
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
                                                juce::Slider&)
{
    auto bounds = juce::Rectangle<float> (static_cast<float> (x), static_cast<float> (y),
                                          static_cast<float> (width), static_cast<float> (height)).reduced (7.0f);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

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
        g.setColour (lit ? juce::Colour (0xffe5b05c) : juce::Colour (0xff594a3a));
        g.fillEllipse (tx - dotR, ty - dotR, dotR * 2.0f, dotR * 2.0f);
    }

    const int diamInt = std::max (16, static_cast<int> (std::round (radius * 2.0f)));
    const auto& capImg = assets->getOrCreateKnobCapCache (diamInt);
    const float drawSize = static_cast<float> (diamInt) + 12.0f;
    g.drawImage (capImg,
                 juce::Rectangle<float> (cx - drawSize * 0.5f, cy - drawSize * 0.5f, drawSize, drawSize),
                 juce::RectanglePlacement::stretchToFit);

    juce::Path pointer;
    pointer.addRoundedRectangle (-1.5f, -radius * 0.86f, 3.0f, radius * 0.48f, 1.3f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (juce::Colour (0xff1a130c));
    g.fillPath (pointer);

    juce::Path tip;
    tip.addRoundedRectangle (-0.75f, -radius * 0.82f, 1.5f, radius * 0.28f, 0.7f);
    tip.applyTransform (juce::AffineTransform::rotation (angle).translated (cx, cy));
    g.setColour (juce::Colour (0xfffdf3df));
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

    g.setColour (isOn ? juce::Colour (0xff3b2b18) : (isHighlighted ? juce::Colour (0xff29221c) : juce::Colour (0xff171310)));
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (isOn ? juce::Colour (0xffe8ab4c) : juce::Colour (0xff544535));
    g.drawRoundedRectangle (area, 4.0f, isOn ? 1.4f : 1.0f);

    const float ledR = 3.8f;
    const float ledX = area.getX() + 9.0f;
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

    g.setColour (isOn ? juce::Colour (0xfffaf0dc) : juce::Colour (0xff9c8e7d));
    g.setFont (juce::Font (juce::FontOptions (9.1f).withStyle ("Bold")));
    g.drawText (button.getButtonText(), area.withTrimmedLeft (16.0f).reduced (2.0f, 0.0f), juce::Justification::centredLeft);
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

    auto glass = getLocalBounds().toFloat().reduced (4.5f);
    const float pivotX = glass.getCentreX();
    const float pivotY = glass.getBottom() + 14.0f;
    const float rad = glass.getHeight() + 5.0f;
    const float needleAngle = juce::jmap (smoothedNeedle, 0.0f, 1.0f, -0.75f, 0.75f);

    g.saveState();
    g.reduceClipRegion (glass.toNearestInt());
    g.setColour (juce::Colour (0xff1a1209));
    g.drawLine (pivotX, pivotY,
                pivotX + std::sin (needleAngle) * (rad * 0.92f),
                pivotY - std::cos (needleAngle) * (rad * 0.92f),
                1.8f);
    g.restoreState();
}

//==============================================================================
// Studio4MicStagePad (Opaco + Punteros cacheados + 15 Hz + pausa si esta oculto)
//==============================================================================
Studio4MicStagePad::Studio4MicStagePad (BenBocazStudioProProcessor& proc)
    : processor (proc), apvts (proc.apvts)
{
    setOpaque (true);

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
    if (! isShowing())
        return;

    const auto cur = captureSnapshot();
    if (cur.modeIdx == 0 && selectedStand == 0)
        setSelectedStand (1);

    if (! snapshotInitialized || cur.differsFrom (lastSnapshot))
    {
        lastSnapshot = cur;
        snapshotInitialized = true;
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
    const float tagW = (idx == 0) ? 102.0f : 86.0f;
    const float tagY = std::max (area.getY() + 26.0f, base.y - vh - 14.0f);
    return { base.x - tagW * 0.5f, tagY, tagW, 15.0f };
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

void Studio4MicStagePad::drawAmpFallback (juce::Graphics& g, float cx, float floorY, int sourceIdx, float scale, float alpha) const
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

    if (sourceIdx == 4)
        drawCabinet (cx, floorY, 64.0f * scale, 54.0f * scale, juce::Colour (0xff241c16), juce::Colour (0xff8a7152), 1);
    else if (sourceIdx == 5)
    {
        drawCabinet (cx - 42.0f * scale, floorY, 58.0f * scale, 48.0f * scale, juce::Colour (0xff241c16), juce::Colour (0xff8a7152), 1);
        drawCabinet (cx + 42.0f * scale, floorY, 58.0f * scale, 48.0f * scale, juce::Colour (0xff241c16), juce::Colour (0xff8a7152), 1);
    }
    else
    {
        drawCabinet (cx, floorY, 72.0f * scale, 66.0f * scale, juce::Colour (0xff191716), juce::Colour (0xff3a3836), 2);
        g.setColour (juce::Colour (0xff2b2927).withAlpha (alpha));
        g.fillRoundedRectangle (cx - 32.0f * scale, floorY - 82.0f * scale, 64.0f * scale, 16.0f * scale, 2.0f);
        g.setColour (juce::Colour (0xffe5a94c).withAlpha (0.85f * alpha));
        g.drawRect (cx - 27.0f * scale, floorY - 77.0f * scale, 54.0f * scale, 6.0f * scale, 1.0f);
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

    static const std::array<juce::String, 7> titles {
        "TIPS: VOCALS (3 TECHNIQUES)",
        "TIPS: DRUMS (3 TECHNIQUES)",
        "TIPS: ENSEMBLE (3 TECHNIQUES)",
        "TIPS: MONITORS (3 TECHNIQUES)",
        "TIPS: GUITAR MONO (3 TECHNIQUES)",
        "TIPS: GUITAR STEREO (3 TECHNIQUES)",
        "TIPS: BASS AMP (3 TECHNIQUES)"
    };

    static const std::array<juce::String, 7> bodies {
        "1. Single Mic Anchor: 1:MAIN Mono centered close, ROOM PAIR & FAR at 0.\n"
        "2. Room & Depth: 1:MAIN close + 2:ROOM PAIR at mid distance for natural air.\n"
        "3. Wide Hall Depth: Move 1:MAIN back + enable LINK 3+4 with FAR L/R.",

        "1. Coincident Overhead: 1:MAIN X-Y centered for punchy kit focus.\n"
        "2. Studio Room Punch: 2:ROOM PAIR with PAIR WIDE open for cymbals.\n"
        "3. Huge Live Room: Add LINK 3+4 (FAR L/R) + Parallel Crush on Room Mics.",

        "1. Single Acoustic Photo: 1:MAIN X-Y centered at medium distance.\n"
        "2. Wood Width: 1:MAIN anchor + 2:ROOM PAIR spaced for warmth.\n"
        "3. Deep Hall Tail: 1:MAIN + LINK 3+4 (FAR L/R) wide at the sides.",

        "1. Reference Focus: 1:MAIN centered to capture direct speaker punch.\n"
        "2. Controlled Room: 1:MAIN X-Y + 2:ROOM PAIR low for natural wall bounce.\n"
        "3. Wide Stage: Push 2:ROOM PAIR + LINK 3+4 (FAR L/R) for lush spread.",

        "1. Cone Edge Bite: 1:MAIN Mono close & centered for tight riffs.\n"
        "2. Cab + Room Air: 1:MAIN close + 2:ROOM PAIR for organic wood body.\n"
        "3. Symmetrical Depth: Enable LINK 3+4 with FAR L/R mirrored.",

        "1. Stereo Cab Capture: 1:MAIN X-Y centered to preserve chorus/delay.\n"
        "2. Wide Pair Stage: 2:ROOM PAIR with PAIR WIDE open on both cabs.\n"
        "3. Huge Live Wall: Add LINK 3+4 (FAR L/R) + Chamber 3 for 3D width.",

        "1. Sub Core Anchor: 1:MAIN Mono close/center, ambient mics low.\n"
        "2. Growl + Wood Body: 1:MAIN + 2:ROOM PAIR with EQ HPF around 40-50Hz.\n"
        "3. Warm Room Weight: Subtle LINK 3+4 (FAR L/R) with PHASE SAFE locked."
    };

    const size_t idx = static_cast<size_t> (std::clamp (sourceIdx, 0, 6));
    auto inner = card.reduced (9.0f, 7.0f);

    g.setColour (juce::Colour (0xfff4c370));
    g.setFont (juce::Font (juce::FontOptions (9.4f).withStyle ("Bold")));
    g.drawText (titles[idx], inner.removeFromTop (15.0f), juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xffe8dcc6));
    g.setFont (juce::Font (juce::FontOptions (8.7f)));
    g.drawFittedText (bodies[idx], inner.toNearestInt(), juce::Justification::topLeft, 9);
}

void Studio4MicStagePad::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1a1511));

    auto area = getLocalBounds().toFloat().reduced (2.0f);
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

    g.setColour (juce::Colours::black.withAlpha (0.48f * stageAlpha));
    g.fillEllipse (srcFloorX - 66.0f * roomScale, srcFloorY - 7.0f, 132.0f * roomScale, 16.0f);

    const size_t sIdx = static_cast<size_t> (std::clamp (sourceIdx, 0, 6));
    const auto& srcImg = assets->sourceImgs[sIdx];
    if (srcImg.isValid())
    {
        static constexpr std::array<float, 7> srcHeightRatios { 0.33f, 0.36f, 0.37f, 0.31f, 0.17f, 0.23f, 0.29f };
        const float drawH  = area.getHeight() * srcHeightRatios[sIdx] * roomScale;
        const float aspect = static_cast<float> (srcImg.getWidth()) / std::max (1.0f, static_cast<float> (srcImg.getHeight()));
        const float drawW  = drawH * aspect;
        float yNudge = isCabinetSource ? 6.0f : 8.0f;
        if (sourceIdx == 5)
            yNudge += drawH * 0.16f;

        juce::Rectangle<float> srcDest (srcFloorX - drawW * 0.5f, srcFloorY - drawH + yNudge, drawW, drawH);
        g.setOpacity (stageAlpha);
        g.drawImage (srcImg, srcDest, juce::RectanglePlacement::stretchToFit);
        g.setOpacity (1.0f);
    }
    else if (sourceIdx >= 4)
    {
        drawAmpFallback (g, srcFloorX, srcFloorY + 12.0f, sourceIdx, roomScale, stageAlpha);
    }

    static const std::array<juce::String, 7> srcLabels {
        "SOURCE: VOCALS", "SOURCE: DRUMS", "SOURCE: ENSEMBLE", "MONITORS",
        "GUITAR CAB (MONO)", "GUITAR CAB (STEREO)", "BASS AMP (LOW END)"
    };
    juce::String srcLbl = srcLabels[sIdx];
    if (sourceIdx == 3)
        srcLbl = (monitorIdx == 0 ? "MONITORS: ALTEC" : (monitorIdx == 1 ? "MONITORS: NS-10" : "MONITORS: JBL PA"));

    g.setColour (juce::Colour (0xff120d09).withAlpha (0.86f * stageAlpha));
    g.fillRoundedRectangle (srcFloorX - 70.0f, area.getY() + 28.0f, 140.0f, 15.5f, 3.5f);
    g.setColour (juce::Colour (0xfff2e6d0).withAlpha (0.92f * stageAlpha));
    g.drawRoundedRectangle (srcFloorX - 70.0f, area.getY() + 28.0f, 140.0f, 15.5f, 3.5f, 0.9f);
    g.setFont (juce::Font (juce::FontOptions (8.5f).withStyle ("Bold")));
    g.drawText (srcLbl, static_cast<int> (srcFloorX - 70), static_cast<int> (area.getY() + 28), 140, 16, juce::Justification::centred);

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
        const float headX = base.x;
        const float headY = base.y - vh * 0.84f;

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

        const float ringR = (idx >= 2 ? 15.0f : 16.0f) * sc;
        g.setColour (col.withAlpha ((active ? 0.26f : 0.14f) * alpha));
        g.fillEllipse (headX - ringR, headY - ringR, ringR * 2.0f, ringR * 2.0f);
        g.setColour (col.withAlpha ((active ? 0.92f : 0.65f) * alpha));
        g.drawEllipse (headX - ringR, headY - ringR, ringR * 2.0f, ringR * 2.0f, active ? 1.7f : 1.1f);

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

        const auto tagRect = getStandTagRect (idx, area);
        g.setColour (juce::Colour (0xff120d0a).withAlpha (0.92f * stageAlpha));
        g.fillRoundedRectangle (tagRect, 3.0f);
        g.setColour (col.withAlpha (active ? 1.0f : 0.90f * alpha));
        g.drawRoundedRectangle (tagRect, 3.0f, active ? 1.4f : 0.85f);
        g.setFont (juce::Font (juce::FontOptions (8.5f).withStyle ("Bold")));
        g.drawText (tag, tagRect.toNearestInt(), juce::Justification::centred);
    }

    if (roomIsOn)
    {
        const int hudStand = (modeIdx == 0 && selectedStand == 0) ? 1 : selectedStand;
        const auto uHud = static_cast<size_t> (hudStand);
        const float selX = loadP (pMicX[uHud]);
        const float selY = loadP (pMicY[uHud]);
        const float selDist = AcousticEngine::computeStandDistanceMeters (roomIdx, selX, selY);

        juce::String panStr = "CENTER (0.00)";
        if (selX < -0.02f) panStr = juce::String (std::abs (selX) * 100.0f, 0) + "% L";
        else if (selX > 0.02f) panStr = juce::String (selX * 100.0f, 0) + "% R";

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

void Studio4MicStagePad::mouseMove (const juce::MouseEvent& e)
{
    auto area = getLocalBounds().toFloat().reduced (2.0f);
    float dist = 0.0f;
    const int nearest = findTargetStand (e.position, area, dist, true);
    const int newHover = (dist < 40.0f) ? nearest : -1;

    if (newHover != hoveredStand)
    {
        hoveredStand = newHover;
        setMouseCursor (hoveredStand >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void Studio4MicStagePad::mouseExit (const juce::MouseEvent&)
{
    hoveredStand = -1;
    if (! isDragging) setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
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
    if (dist < 48.0f)
        dragOffset = currentBase - e.position;
    else
    {
        dragOffset = { 0.0f, 0.0f };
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
    updateStandFromBasePoint (selectedStand, e.position + dragOffset, area);
}

void Studio4MicStagePad::mouseUp (const juce::MouseEvent& e)
{
    isDragging = false;
    endDragGesture();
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
}

//==============================================================================
// BenBocazStudioProEditor
//==============================================================================
BenBocazStudioProEditor::BenBocazStudioProEditor (BenBocazStudioProProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p), vuMeter (p), roomPad (p)
{
    setOpaque (true);
    setLookAndFeel (&rusticLAF);
    setSize (1260, 790);

    pMode   = audioProcessor.apvts.getRawParameterValue ("mode");
    pSource = audioProcessor.apvts.getRawParameterValue ("source");

    addAndMakeVisible (vuMeter);
    addAndMakeVisible (roomPad);

    roomPad.onSelectedStandChanged = [this] (int selIdx) { updateSelectedStandButtonsUI (selIdx); };

    presetLbl.setText ("PRESETS", juce::dontSendNotification);
    presetLbl.setColour (juce::Label::textColourId, juce::Colour (0xffe5a94c));
    presetLbl.setFont (juce::Font (juce::FontOptions (9.6f).withStyle ("Bold")));
    addAndMakeVisible (presetLbl);

    presetBox.addItemList ({
        "01. Studio A - Lead Vocal Pro",
        "02. Studio A - Drum Room Punch",
        "03. Studio A - Live Ensemble",
        "04. Studio B - Intimate Dry Vocal",
        "05. Studio B - Tight Drum Booth",
        "06. Studio B - NS-10 Swedien Re-Mic",
        "07. Studio A - Altec 604 Re-Mic",
        "08. Volcano - Epic Arena Drums",
        "09. Volcano - Cinematic Choir / Strings",
        "10. Guitar Cab Mono - Vintage Crunch",
        "11. Guitar Cab Stereo - Wide Shoegaze",
        "12. Bass Amp - Warm Studio Low End",
        "13. Vocal Tight Doubler (Haas L/R)",
        "14. Chorus Wide Loose (Organic Room)"
    }, 1);
    const int savedPreset = static_cast<int> (audioProcessor.apvts.state.getProperty ("currentPreset", 0));
    presetBox.setSelectedItemIndex (std::clamp (savedPreset, 0, presetBox.getNumItems() - 1), juce::dontSendNotification);
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        audioProcessor.apvts.state.setProperty ("currentPreset", idx, nullptr);
        applyFactoryPreset (idx);
    };
    addAndMakeVisible (presetBox);

    snapCenterBtn.setToggleState (true, juce::dontSendNotification);
    snapCenterBtn.onClick = [this] { roomPad.setSnapToCenter (snapCenterBtn.getToggleState()); };
    addAndMakeVisible (snapCenterBtn);

    link34Btn.setToggleState (true, juce::dontSendNotification);
    link34Btn.onClick = [this] { roomPad.setLinkAirDecca (link34Btn.getToggleState()); };
    addAndMakeVisible (link34Btn);

    centerSelBtn.onClick = [this] { roomPad.centerStand (roomPad.getSelectedStand()); };
    addAndMakeVisible (centerSelBtn);

    hqModeBtn.onClick = [this] { updateHqModeButtonText(); };
    addAndMakeVisible (hqModeBtn);

    tipsBtn.setClickingTogglesState (true);
    tipsBtn.onClick = [this] { roomPad.setShowTipsOverlay (tipsBtn.getToggleState()); };
    addAndMakeVisible (tipsBtn);

    expandStageBtn.setClickingTogglesState (true);
    expandStageBtn.onClick = [this]
    {
        stageExpanded = expandStageBtn.getToggleState();
        expandStageBtn.setButtonText (stageExpanded ? "SHOW RACKS" : "EXPAND STAGE");
        resized();
        repaint();
    };
    addAndMakeVisible (expandStageBtn);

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
            roomPad.repaint();
        };
        addAndMakeVisible (b);
    };
    setupSolo (solo1Btn, 0);
    setupSolo (solo2Btn, 1);
    setupSolo (solo3Btn, 2);
    setupSolo (solo4Btn, 3);

    addAndMakeVisible (phaseAlignBtn);
    addAndMakeVisible (phaseInvBtn);
    addAndMakeVisible (vocalModBtn);
    addAndMakeVisible (roomDeMudBtn);
    addAndMakeVisible (mainStereoBtn);
    addAndMakeVisible (roomOnBtn);
    addAndMakeVisible (chamberOnBtn);
    addAndMakeVisible (eqOnBtn);
    addAndMakeVisible (compOnBtn);
    addAndMakeVisible (compScLinkBtn);
    addAndMakeVisible (compScFiltBtn);
    addAndMakeVisible (parCompOnBtn);

    vuModeBtn.onClick = [this]
    {
        const bool next = ! vuMeter.isShowingGainReduction();
        vuMeter.setShowGainReduction (next);
        vuModeBtn.setButtonText (next ? "VU: GR" : "VU: OUT");
    };
    addAndMakeVisible (vuModeBtn);

    loadIRBtn.onClick = [this] { openIRFileChooser(); };
    addAndMakeVisible (loadIRBtn);

    lastIrName = audioProcessor.getLoadedIRName();
    irNameLbl.setText (lastIrName, juce::dontSendNotification);
    irNameLbl.setJustificationType (juce::Justification::centredLeft);
    irNameLbl.setColour (juce::Label::textColourId, juce::Colour (0xffc9b99e));
    irNameLbl.setFont (juce::Font (juce::FontOptions (9.5f)));
    addAndMakeVisible (irNameLbl);

    setupCombo (modeBox,      { "Reverb", "Re-Mic" }, modeLbl, "MODE");
    setupCombo (chainBox,     { "EQ-Comp -> Room/Ch", "Comp-EQ -> Room/Ch", "Room -> EQ-Comp-Ch", "Room -> Comp-EQ-Ch", "Room/Ch -> Comp-EQ" }, chainLbl, "ROUTING");
    setupCombo (vocalSrcBox,  { "Shure SM27", "Shure SM57", "Shure SM7B", "Generic LDC" }, vocalSrcLbl, "YOUR INPUT MIC");
    setupCombo (vocalTgtBox,  { "Sony C-800G", "Neumann TLM 103", "Aston Origin" }, vocalTgtLbl, "TARGET VOCAL MIC");
    setupCombo (sourceBox,    { "Vocals", "Drums", "Ensemble", "Monitors (Swedien)", "Guitar Cab (Mono)", "Guitar Cab (Stereo)", "Bass Amp (Low End)" }, sourceLbl, "ROOM SOURCE");
    setupCombo (monitorBox,   { "Altec Main", "NS-10 Nearfield", "JBL PA Wedge" }, monitorLbl, "MONITOR SPEAKER");
    setupCombo (roomBox,      { "Studio A (Shangri-La)", "Studio B (Canyon)", "Volcano" }, roomLbl, "STUDIO ROOM");
    setupCombo (wallsBox,     { "Tight / Damped", "Live / Cedar Wood" }, wallsLbl, "ROOM WALLS");
    setupCombo (eqTubeBox,    { "Neve Class-A", "Pultec 12AX7", "API 2520", "SSL Clean" }, eqTubeLbl, "TUBE CIRCUIT");
    setupCombo (chamberBox,   { "Chamber 1 (Bright)", "Chamber 3 (Classic)", "Chamber 5 (Deep)", "Chamber 8 (Dense)", "Custom WAV IR" }, chamberLbl, "ECHO CHAMBER");
    setupCombo (eqTypeBox,    { "Neve 1073 (British)", "Pultec EQP-1A (Tube)", "API 550A (Punch)", "SSL 4000E (Clean)" }, eqTypeLbl, "EQ MODEL");
    setupCombo (compBox,      { "1176LN (FET)", "LA-2A (Opto)", "Mastering (Tube)" }, compLbl, "COMP MODEL");
    setupCombo (parRouteBox,  { "All Bus", "Room Mics", "Chamber" }, parRouteLbl, "PAR ROUTE");

    eqLowFreqBox.addItemList  ({ "60 Hz", "110 Hz", "220 Hz" }, 1);
    eqMidFreqBox.addItemList  ({ "350 Hz", "700 Hz", "1.6 kHz", "3.2 kHz", "4.8 kHz" }, 1);
    eqHighFreqBox.addItemList ({ "10 kHz", "12 kHz", "16 kHz" }, 1);
    addAndMakeVisible (eqLowFreqBox);
    addAndMakeVisible (eqMidFreqBox);
    addAndMakeVisible (eqHighFreqBox);

    setupKnob (vocalInSlider,    vocalInLbl,    "MIC IN");
    setupKnob (vocalOutSlider,   vocalOutLbl,   "MIC OUT");
    setupKnob (inGainSlider,     inGainLbl,     "INPUT");
    setupKnob (driveSlider,      driveLbl,      "TUBE DRIVE");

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

    setupKnob (pairWidthSlider,  pairWidthLbl,  "PAIR WIDE");
    setupKnob (deccaWidthSlider, deccaWidthLbl, "AIR / TAIL");
    setupKnob (chMixSlider,      chMixLbl,      "SEND");
    setupKnob (chDecaySlider,    chDecayLbl,    "DECAY");
    setupKnob (chPreSlider,      chPreLbl,      "PRE-DELAY");
    setupKnob (chWidthSlider,    chWidthLbl,    "WIDTH");

    setupKnob (eqHpfSlider,      eqHpfLbl,      "HPF");
    setupKnob (eqLowSlider,      eqLowLbl,      "LOW");
    setupKnob (eqMidSlider,      eqMidLbl,      "MID");
    setupKnob (eqHighSlider,     eqHighLbl,     "HIGH");

    setupKnob (compThreshSlider, compThreshLbl, "THRESHOLD");
    setupKnob (compMixSlider,    compMixLbl,    "MIX");
    setupKnob (parAmtSlider,     parAmtLbl,     "PAR BLEND");
    setupKnob (outGainSlider,    outGainLbl,    "OUTPUT");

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
    eqLowFreqAtt  = std::make_unique<ComboAtt> (v, "eqLowFreq", eqLowFreqBox);
    eqMidFreqAtt  = std::make_unique<ComboAtt> (v, "eqMidFreq", eqMidFreqBox);
    eqHighFreqAtt = std::make_unique<ComboAtt> (v, "eqHighFreq", eqHighFreqBox);
    compAtt       = std::make_unique<ComboAtt> (v, "compType", compBox);
    parRouteAtt   = std::make_unique<ComboAtt> (v, "parCompRoute", parRouteBox);

    sourceBox.onUserPopupOpened = [this]
    {
        sourcePopupWasActive = true;
        sourceGraceTicks = 4;
    };

    sourceBox.onChange = [this]
    {
        if (! isApplyingPreset && (sourceBox.isPopupActive() || sourcePopupWasActive))
        {
            sourcePopupWasActive = false;
            sourceGraceTicks = 0;
            const int srcIdx = sourceBox.getSelectedItemIndex();
            const bool isMonoSource = (srcIdx == 0 || srcIdx == 4 || srcIdx == 6);
            if (auto* pMainSt = audioProcessor.apvts.getParameter ("mainStereo"))
            {
                pMainSt->beginChangeGesture();
                pMainSt->setValueNotifyingHost (isMonoSource ? 0.0f : 1.0f);
                pMainSt->endChangeGesture();
            }
        }
        roomPad.repaint();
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
    deccaWidthAtt = std::make_unique<SliderAtt> (v, "roomAirTail", deccaWidthSlider);
    chMixAtt      = std::make_unique<SliderAtt> (v, "chamberMix", chMixSlider);
    chDecayAtt    = std::make_unique<SliderAtt> (v, "chamberDecay", chDecaySlider);
    chPreAtt      = std::make_unique<SliderAtt> (v, "chamberPreDelay", chPreSlider);
    chWidthAtt    = std::make_unique<SliderAtt> (v, "chamberWidth", chWidthSlider);
    eqHpfAtt      = std::make_unique<SliderAtt> (v, "eqHpf", eqHpfSlider);
    eqLowAtt      = std::make_unique<SliderAtt> (v, "eqLow", eqLowSlider);
    eqMidAtt      = std::make_unique<SliderAtt> (v, "eqMid", eqMidSlider);
    eqHighAtt     = std::make_unique<SliderAtt> (v, "eqHigh", eqHighSlider);
    compThreshAtt = std::make_unique<SliderAtt> (v, "compThresh", compThreshSlider);
    compMixAtt    = std::make_unique<SliderAtt> (v, "compMix", compMixSlider);
    parAmtAtt     = std::make_unique<SliderAtt> (v, "parCompAmt", parAmtSlider);
    outGainAtt    = std::make_unique<SliderAtt> (v, "outputGain", outGainSlider);

    updateSoloButtonsUI();
    updateModeVisuals (pMode != nullptr ? static_cast<int> (pMode->load (std::memory_order_relaxed)) : 1);
    startTimerHz (12);
}

BenBocazStudioProEditor::~BenBocazStudioProEditor()
{
    endLinkedFarGesture();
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

void BenBocazStudioProEditor::timerCallback()
{
    if (! isShowing())
        return;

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

    audioProcessor.setSoloMask (0);
    updateSoloButtonsUI();
    setParam ("vocalModOn", 0.0f);
    setParam ("vocalInGain", 0.0f);
    setParam ("vocalOutGain", 0.0f);
    setParam ("roomOn", 1.0f);
    setParam ("roomDeMud", 0.0f);
    setParam ("mode", 1.0f);
    setParam ("chainOrder", 0.0f);
    setParam ("phaseAlign", 1.0f);
    setParam ("phaseInvert", 0.0f);
    setParam ("mainStereo", 0.0f);
    setParam ("monitorType", 0.0f);
    setParam ("pairSpread", 1.0f);
    setParam ("roomAirTail", 0.35f);
    setParam ("chamberType", 1.0f);
    setParam ("chamberMix", 0.20f);
    setParam ("chamberDecay", 0.72f);
    setParam ("chamberPreDelay", 22.0f);
    setParam ("chamberWidth", 1.0f);
    setParam ("parCompOn", 0.0f);
    setParam ("parCompAmt", 0.35f);
    setParam ("parCompRoute", 1.0f);
    setParam ("eqOn", 1.0f);
    setParam ("eqHpf", 20.0f);
    setParam ("eqLowFreq", 1.0f);  setParam ("eqLow", 0.0f);
    setParam ("eqMidFreq", 2.0f);  setParam ("eqMid", 0.0f);
    setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 0.0f);
    setParam ("compOn", 1.0f);
    setParam ("compMix", 1.0f);
    setParam ("compScLink", 1.0f);
    setParam ("compScFilter", 0.0f);
    setParam ("inputGain", 0.0f);
    setParam ("outputGain", 0.0f);

    switch (idx)
    {
        case 0: // 01. Studio A - Lead Vocal Pro (LA-2A T4B + 350 Hz Clean + 2x Air + 3D ER)
            setParam ("chainOrder", 0.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("pairSpread", 1.05f); setParam ("roomAirTail", 0.44f);
            setMics (0.0f, 0.14f, 1.0f, -0.26f, 0.50f, 0.24f, -0.62f, 0.78f, 0.14f, 0.62f, 0.78f, 0.14f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.20f); setParam ("chamberDecay", 0.72f); setParam ("chamberPreDelay", 28.0f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.16f);
            setParam ("eqHpf", 85.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.8f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 2.4f);
            setParam ("compType", 1.0f); setParam ("compThresh", -19.0f); setParam ("compMix", 0.90f); setParam ("compScFilter", 1.0f);
            break;

        case 1: // 02. Studio A - Drum Room Punch (3D Per-Stand Depth + 350 Hz Box Clean + Par Crush)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 1.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("pairSpread", 1.15f); setParam ("roomAirTail", 0.34f);
            setMics (0.0f, 0.20f, 0.95f, 0.0f, 0.52f, 0.48f, -0.74f, 0.82f, 0.38f, 0.74f, 0.82f, 0.38f);
            setParam ("chamberOn", 0.0f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.28f);
            setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.2f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.8f); setParam ("eqHighFreq", 0.0f); setParam ("eqHigh", 1.4f);
            setParam ("compType", 0.0f); setParam ("compThresh", -20.0f); setParam ("compMix", 0.85f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 1.0f); setParam ("parCompAmt", 0.40f);
            break;

        case 2: // 03. Studio A - Live Ensemble (Neve 1073 + 16 kHz 2x Air + Mastering Tube)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 2.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("pairSpread", 1.10f); setParam ("roomAirTail", 0.52f);
            setMics (0.0f, 0.26f, 0.92f, 0.0f, 0.58f, 0.44f, -0.68f, 0.84f, 0.32f, 0.68f, 0.84f, 0.32f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.18f); setParam ("chamberDecay", 0.76f); setParam ("chamberPreDelay", 24.0f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.16f);
            setParam ("eqHpf", 40.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.2f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 1.6f);
            setParam ("compType", 2.0f); setParam ("compThresh", -14.5f); setParam ("compScFilter", 1.0f);
            break;

        case 3: // 04. Studio B - Intimate Dry Vocal (LA-2A T4B + Canyon Tight + 350 Hz Scoop)
            setParam ("chainOrder", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 0.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f);
            setParam ("roomAirTail", 0.28f);
            setMics (0.0f, 0.10f, 1.02f, -0.22f, 0.44f, 0.18f, -0.52f, 0.72f, 0.0f, 0.52f, 0.72f, 0.0f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 0.0f); setParam ("chamberMix", 0.13f); setParam ("chamberDecay", 0.50f); setParam ("chamberPreDelay", 18.0f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqHpf", 95.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.2f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 1.8f);
            setParam ("compType", 1.0f); setParam ("compThresh", -17.0f); setParam ("compScFilter", 1.0f);
            break;

        case 4: // 05. Studio B - Tight Drum Booth (Canyon Tight 70s Punch + 350 Hz Clean)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 1.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f);
            setParam ("mainStereo", 1.0f); setParam ("roomAirTail", 0.24f);
            setMics (0.0f, 0.16f, 1.0f, 0.0f, 0.46f, 0.40f, -0.56f, 0.74f, 0.24f, 0.56f, 0.74f, 0.24f);
            setParam ("chamberOn", 0.0f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.30f);
            setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.0f); setParam ("eqHighFreq", 0.0f); setParam ("eqHigh", 1.6f);
            setParam ("compType", 0.0f); setParam ("compThresh", -21.0f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 0.0f); setParam ("parCompAmt", 0.34f);
            break;

        case 5: // 06. Studio B - NS-10 Swedien Re-Mic (Canyon Live + SSL 4000E Clean)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 3.0f); setParam ("monitorType", 1.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("roomAirTail", 0.36f);
            setMics (0.0f, 0.18f, 0.95f, 0.0f, 0.50f, 0.36f, -0.62f, 0.78f, 0.24f, 0.62f, 0.78f, 0.24f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.15f); setParam ("chamberDecay", 0.66f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 3.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.5f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 1.2f);
            setParam ("compType", 0.0f); setParam ("compThresh", -16.0f); setParam ("compMix", 0.70f);
            break;

        case 6: // 07. Studio A - Altec 604 Re-Mic (Big Monitors + Neve + Mastering Tube)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 3.0f); setParam ("monitorType", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("roomAirTail", 0.46f);
            setMics (0.0f, 0.22f, 0.95f, 0.0f, 0.56f, 0.40f, -0.70f, 0.84f, 0.30f, 0.70f, 0.84f, 0.30f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.18f); setParam ("chamberDecay", 0.74f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.22f);
            setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.2f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 1.4f);
            setParam ("compType", 2.0f); setParam ("compThresh", -15.0f); setParam ("compScFilter", 1.0f);
            break;

        case 7: // 08. Volcano - Epic Arena Drums (20m 3D Depth + 0.42 Floor Calibrated)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 1.0f); setParam ("room", 2.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("pairSpread", 1.22f); setParam ("roomAirTail", 0.56f);
            setMics (0.0f, 0.18f, 0.92f, 0.0f, 0.54f, 0.48f, -0.82f, 0.88f, 0.48f, 0.82f, 0.88f, 0.48f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 2.0f); setParam ("chamberMix", 0.16f); setParam ("chamberDecay", 0.82f); setParam ("chamberPreDelay", 30.0f);
            setParam ("eqType", 2.0f); setParam ("eqTubeModel", 2.0f); setParam ("consoleDrive", 0.26f);
            setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.2f); setParam ("eqHighFreq", 0.0f); setParam ("eqHigh", 1.5f);
            setParam ("compType", 0.0f); setParam ("compThresh", -21.0f); setParam ("compScFilter", 1.0f);
            setParam ("parCompOn", 1.0f); setParam ("parCompRoute", 1.0f); setParam ("parCompAmt", 0.46f);
            break;

        case 8: // 09. Volcano - Cinematic Choir / Strings (16 kHz 2x Shimmer + Deep Chamber 5)
            setParam ("chainOrder", 0.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 2.0f); setParam ("room", 2.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("pairSpread", 1.28f); setParam ("roomAirTail", 0.72f);
            setMics (0.0f, 0.30f, 0.86f, 0.0f, 0.62f, 0.46f, -0.86f, 0.90f, 0.46f, 0.86f, 0.90f, 0.46f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 2.0f); setParam ("chamberMix", 0.30f); setParam ("chamberDecay", 0.88f); setParam ("chamberPreDelay", 36.0f); setParam ("chamberWidth", 1.25f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqHpf", 55.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.5f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 2.2f);
            setParam ("compType", 2.0f); setParam ("compThresh", -12.5f); setParam ("compScFilter", 1.0f);
            break;

        case 9: // 10. Guitar Cab Mono - Vintage Crunch (Canyon Live + Neve 1.6 kHz Bite + De-Mud)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 4.0f); setParam ("room", 1.0f); setParam ("walls", 1.0f);
            setParam ("roomAirTail", 0.32f);
            setMics (0.06f, 0.14f, 1.02f, -0.32f, 0.48f, 0.28f, -0.60f, 0.76f, 0.16f, 0.60f, 0.76f, 0.16f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 1.0f); setParam ("chamberMix", 0.12f); setParam ("chamberDecay", 0.56f);
            setParam ("eqType", 0.0f); setParam ("eqTubeModel", 0.0f); setParam ("consoleDrive", 0.36f);
            setParam ("eqHpf", 80.0f); setParam ("eqMidFreq", 2.0f); setParam ("eqMid", 1.8f); setParam ("eqHighFreq", 0.0f); setParam ("eqHigh", 1.0f);
            setParam ("compType", 0.0f); setParam ("compThresh", -17.5f); setParam ("compMix", 0.80f);
            break;

        case 10: // 11. Guitar Cab Stereo - Wide Shoegaze (350 Hz Clean + LA-2A T4B + Dense Chamber 8)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 5.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("mainStereo", 1.0f); setParam ("pairSpread", 1.25f); setParam ("roomAirTail", 0.60f);
            setMics (0.0f, 0.22f, 0.94f, 0.0f, 0.54f, 0.38f, -0.78f, 0.84f, 0.36f, 0.78f, 0.84f, 0.36f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.32f); setParam ("chamberDecay", 0.84f); setParam ("chamberWidth", 1.30f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.26f);
            setParam ("eqHpf", 80.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.8f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 1.8f);
            setParam ("compType", 1.0f); setParam ("compThresh", -16.5f); setParam ("compScFilter", 1.0f);
            break;

        case 11: // 12. Bass Amp - Warm Studio Low End (Pultec 60 Hz + 350 Hz Clean + LA-2A T4B)
            setParam ("chainOrder", 2.0f); setParam ("roomDeMud", 0.0f);
            setParam ("source", 6.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f);
            setParam ("roomAirTail", 0.20f);
            setMics (0.0f, 0.14f, 1.04f, -0.24f, 0.46f, 0.20f, -0.48f, 0.70f, 0.0f, 0.48f, 0.70f, 0.0f);
            setParam ("chamberOn", 0.0f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.32f);
            setParam ("eqHpf", 32.0f); setParam ("eqLowFreq", 0.0f); setParam ("eqLow", 2.6f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -1.8f);
            setParam ("compType", 1.0f); setParam ("compThresh", -18.5f); setParam ("compScFilter", 1.0f);
            break;

        case 12: // 13. Vocal Tight Doubler (Haas L/R + 350 Hz Clean + LA-2A T4B)
            setParam ("chainOrder", 1.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 0.0f); setParam ("room", 1.0f); setParam ("walls", 0.0f);
            setParam ("phaseAlign", 0.0f);
            setParam ("roomAirTail", 0.44f);
            setMics (0.0f, 0.10f, 1.0f, 0.0f, 0.45f, 0.0f, -0.78f, 0.44f, 0.46f, 0.78f, 0.62f, 0.46f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 0.0f); setParam ("chamberMix", 0.12f); setParam ("chamberDecay", 0.44f); setParam ("chamberPreDelay", 16.0f);
            setParam ("eqType", 3.0f); setParam ("eqTubeModel", 3.0f); setParam ("consoleDrive", 0.0f);
            setParam ("eqHpf", 95.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.0f); setParam ("eqHighFreq", 1.0f); setParam ("eqHigh", 1.5f);
            setParam ("compType", 1.0f); setParam ("compThresh", -18.0f); setParam ("compMix", 0.65f); setParam ("compScFilter", 1.0f);
            break;

        case 13: // 14. Chorus Wide Loose (3D Organic Room + 16 kHz 2x Air + LA-2A T4B)
            setParam ("chainOrder", 0.0f); setParam ("roomDeMud", 1.0f);
            setParam ("source", 0.0f); setParam ("room", 0.0f); setParam ("walls", 1.0f);
            setParam ("phaseAlign", 0.0f);
            setParam ("pairSpread", 1.32f); setParam ("roomAirTail", 0.66f);
            setMics (0.0f, 0.16f, 0.76f, 0.0f, 0.52f, 0.36f, -0.92f, 0.68f, 0.56f, 0.92f, 0.86f, 0.56f);
            setParam ("chamberOn", 1.0f); setParam ("chamberType", 3.0f); setParam ("chamberMix", 0.22f); setParam ("chamberDecay", 0.70f); setParam ("chamberWidth", 1.35f);
            setParam ("eqType", 1.0f); setParam ("eqTubeModel", 1.0f); setParam ("consoleDrive", 0.14f);
            setParam ("eqHpf", 110.0f); setParam ("eqMidFreq", 0.0f); setParam ("eqMid", -2.2f); setParam ("eqHighFreq", 2.0f); setParam ("eqHigh", 2.2f);
            setParam ("compType", 1.0f); setParam ("compThresh", -16.5f); setParam ("compMix", 0.55f); setParam ("compScFilter", 1.0f);
            break;

        default: break;
    }

    const int finalSrc = pSource != nullptr ? static_cast<int> (pSource->load (std::memory_order_relaxed)) : 0;
    sourceBox.setSelectedItemIndex (finalSrc, juce::dontSendNotification);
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

void BenBocazStudioProEditor::setupKnob (juce::Slider& slider, juce::Label& label, const juce::String& text)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 14);
    slider.setNumDecimalPlacesToDisplay (2);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffe0d1b8));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setColour (juce::Label::textColourId, juce::Colour (0xffe5b05c));
    label.setFont (juce::Font (juce::FontOptions (9.0f).withStyle ("Bold")));
    addAndMakeVisible (label);
}

void BenBocazStudioProEditor::setupStandKnob (juce::Slider& slider, juce::TextButton& selectBtn, const juce::String& text, int standIdx)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 54, 14);
    slider.setNumDecimalPlacesToDisplay (2);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffe0d1b8));
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.onDragStart = [this, standIdx] { roomPad.setSelectedStand (standIdx); };
    addAndMakeVisible (slider);

    selectBtn.setButtonText (text);
    selectBtn.setClickingTogglesState (false);
    selectBtn.onClick = [this, standIdx] { roomPad.setSelectedStand (standIdx); };
    addAndMakeVisible (selectBtn);
}

void BenBocazStudioProEditor::setupCombo (juce::ComboBox& box, const juce::StringArray& items, juce::Label& label, const juce::String& text)
{
    box.addItemList (items, 1);
    addAndMakeVisible (box);

    label.setText (text, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centredLeft);
    label.setColour (juce::Label::textColourId, juce::Colour (0xffc9b89e));
    label.setFont (juce::Font (juce::FontOptions (8.9f).withStyle ("Bold")));
    addAndMakeVisible (label);
}

void BenBocazStudioProEditor::paint (juce::Graphics& g)
{
    const auto& bgImg = assets->getOrCreateEditorBg (getWidth(), getHeight(), stageExpanded);
    g.drawImage (bgImg, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}

void BenBocazStudioProEditor::resized()
{
    modeLbl.setBounds       (390, 10, 96, 13);  modeBox.setBounds       (390, 25, 100, 25);
    chainLbl.setBounds      (500, 10, 165, 13); chainBox.setBounds      (500, 25, 176, 25);
    phaseAlignBtn.setBounds (688, 9,  112, 23);
    phaseInvBtn.setBounds   (688, 36, 112, 23);
    vuMeter.setBounds       (812, 6,  312, 56);
    vuModeBtn.setBounds     (1134, 20, 94, 26);

    presetLbl.setBounds     (32,  73, 58,  22);
    presetBox.setBounds     (92,  73, 250, 22);
    snapCenterBtn.setBounds (362, 73, 106, 22);
    link34Btn.setBounds     (476, 73, 86,  22);
    centerSelBtn.setBounds  (570, 73, 92,  22);
    hqModeBtn.setBounds     (896, 73, 132, 22);
    tipsBtn.setBounds       (1038, 73, 74,  22);
    expandStageBtn.setBounds(1120, 73, 110, 22);

    const bool showRacks = ! stageExpanded;
    for (auto* c : std::initializer_list<juce::Component*> {
        &vocalModBtn, &vocalSrcLbl, &vocalSrcBox, &vocalTgtLbl, &vocalTgtBox,
        &vocalInLbl, &vocalInSlider, &vocalOutLbl, &vocalOutSlider,
        &sourceLbl, &sourceBox, &monitorLbl, &monitorBox, &roomLbl, &roomBox, &wallsLbl, &wallsBox,
        &eqTubeLbl, &eqTubeBox, &inGainLbl, &inGainSlider, &driveLbl, &driveSlider,
        &chamberOnBtn, &chamberLbl, &chamberBox, &loadIRBtn, &irNameLbl,
        &chMixLbl, &chMixSlider, &chDecayLbl, &chDecaySlider, &chPreLbl, &chPreSlider, &chWidthLbl, &chWidthSlider,
        &eqOnBtn, &eqTypeLbl, &eqTypeBox,
        &eqHpfLbl, &eqHpfSlider, &eqLowLbl, &eqLowSlider, &eqLowFreqBox,
        &eqMidLbl, &eqMidSlider, &eqMidFreqBox, &eqHighLbl, &eqHighSlider, &eqHighFreqBox,
        &compOnBtn, &compLbl, &compBox, &compScLinkBtn, &compScFiltBtn,
        &compThreshLbl, &compThreshSlider, &compMixLbl, &compMixSlider,
        &parCompOnBtn, &parAmtLbl, &parAmtSlider, &parRouteLbl, &parRouteBox,
        &outGainLbl, &outGainSlider
    })
    {
        c->setVisible (showRacks);
    }

    if (stageExpanded)
    {
        roomDeMudBtn.setBounds  (928,  113, 80,  20);
        mainStereoBtn.setBounds (1016, 113, 114, 20);
        roomOnBtn.setBounds     (1138, 113, 86,  20);
        roomPad.setBounds       (36,   138, 1188, 534);

        const int yBtn = 678, yKnb = 698;
        mic1SelBtn.setBounds (130, yBtn, 76, 17); mic1GainSlider.setBounds (134, yKnb, 68, 68); solo1Btn.setBounds (204, yKnb + 18, 22, 22);
        mic2SelBtn.setBounds (310, yBtn, 76, 17); mic2GainSlider.setBounds (314, yKnb, 68, 68); solo2Btn.setBounds (384, yKnb + 18, 22, 22);
        mic3SelBtn.setBounds (490, yBtn, 76, 17); mic3GainSlider.setBounds (494, yKnb, 68, 68); solo3Btn.setBounds (564, yKnb + 18, 22, 22);
        mic4SelBtn.setBounds (670, yBtn, 76, 17); mic4GainSlider.setBounds (674, yKnb, 68, 68); solo4Btn.setBounds (744, yKnb + 18, 22, 22);
        pairWidthLbl.setBounds  (840, yBtn + 2, 96, 13); pairWidthSlider.setBounds  (854, yKnb, 68, 68);
        deccaWidthLbl.setBounds (1010,yBtn + 2, 96, 13); deccaWidthSlider.setBounds (1024,yKnb, 68, 68);
        return;
    }

    vocalModBtn.setBounds    (36,  132, 232, 22);
    vocalSrcLbl.setBounds    (36,  158, 112, 12); vocalSrcBox.setBounds    (36,  171, 112, 22);
    vocalTgtLbl.setBounds    (156, 158, 112, 12); vocalTgtBox.setBounds    (156, 171, 112, 22);
    vocalInLbl.setBounds     (46,  198, 92,  12); vocalInSlider.setBounds  (56,  211, 70,  68);
    vocalOutLbl.setBounds    (166, 198, 92,  12); vocalOutSlider.setBounds (176, 211, 70,  68);

    sourceLbl.setBounds   (36,  294, 112, 12); sourceBox.setBounds   (36,  307, 112, 22);
    monitorLbl.setBounds  (156, 294, 112, 12); monitorBox.setBounds  (156, 307, 112, 22);
    roomLbl.setBounds     (36,  337, 112, 12); roomBox.setBounds     (36,  350, 112, 22);
    wallsLbl.setBounds    (156, 337, 112, 12); wallsBox.setBounds    (156, 350, 112, 22);

    eqTubeLbl.setBounds   (54,  402, 196, 12); eqTubeBox.setBounds   (54,  415, 196, 22);
    inGainLbl.setBounds   (46,  444, 92,  12); inGainSlider.setBounds (56,  458, 70, 82);
    driveLbl.setBounds    (166, 444, 92,  12); driveSlider.setBounds  (176, 458, 70, 82);

    roomDeMudBtn.setBounds  (640, 113, 80,  20);
    mainStereoBtn.setBounds (728, 113, 114, 20);
    roomOnBtn.setBounds     (850, 113, 86,  20);
    roomPad.setBounds       (304, 136, 632, 326);

    mic1SelBtn.setBounds (308, 467, 72, 16); mic1GainSlider.setBounds (310, 484, 68, 66); solo1Btn.setBounds (379, 501, 20, 20);
    mic2SelBtn.setBounds (414, 467, 72, 16); mic2GainSlider.setBounds (416, 484, 68, 66); solo2Btn.setBounds (485, 501, 20, 20);
    mic3SelBtn.setBounds (520, 467, 72, 16); mic3GainSlider.setBounds (522, 484, 68, 66); solo3Btn.setBounds (591, 501, 20, 20);
    mic4SelBtn.setBounds (626, 467, 72, 16); mic4GainSlider.setBounds (628, 484, 68, 66); solo4Btn.setBounds (697, 501, 20, 20);
    pairWidthLbl.setBounds  (728, 469, 98, 13); pairWidthSlider.setBounds  (742, 484, 68, 66);
    deccaWidthLbl.setBounds (834, 469, 98, 13); deccaWidthSlider.setBounds (848, 484, 68, 66);

    chamberOnBtn.setBounds (1154, 113, 70, 20);
    chamberLbl.setBounds   (972, 140, 160, 13); chamberBox.setBounds (972, 154, 252, 24);
    loadIRBtn.setBounds    (972, 186, 114, 24); irNameLbl.setBounds  (1092, 186, 132, 24);

    chMixLbl.setBounds   (990,  238, 96, 13); chMixSlider.setBounds   (998,  253, 80, 88);
    chDecayLbl.setBounds (1110, 238, 96, 13); chDecaySlider.setBounds (1118, 253, 80, 88);
    chPreLbl.setBounds   (990,  384, 96, 13); chPreSlider.setBounds   (998,  399, 80, 88);
    chWidthLbl.setBounds (1110, 384, 96, 13); chWidthSlider.setBounds (1118, 399, 80, 88);

    eqOnBtn.setBounds       (516, 573, 72, 21);
    eqTypeLbl.setBounds     (38,  596, 80, 12); eqTypeBox.setBounds (124, 594, 210, 21);

    eqHpfLbl.setBounds  (48,  628, 86, 13); eqHpfSlider.setBounds  (54,  642, 74, 82);
    eqLowLbl.setBounds  (184, 628, 86, 13); eqLowSlider.setBounds  (190, 642, 74, 82); eqLowFreqBox.setBounds  (187, 738, 80, 20);
    eqMidLbl.setBounds  (320, 628, 86, 13); eqMidSlider.setBounds  (326, 642, 74, 82); eqMidFreqBox.setBounds  (323, 738, 80, 20);
    eqHighLbl.setBounds (456, 628, 86, 13); eqHighSlider.setBounds (462, 642, 74, 82); eqHighFreqBox.setBounds (459, 738, 80, 20);

    compOnBtn.setBounds     (998, 573, 78, 21);
    compLbl.setBounds       (626, 595, 140, 12); compBox.setBounds       (626, 608, 152, 21);
    compScLinkBtn.setBounds (786, 595, 114, 19);
    compScFiltBtn.setBounds (786, 617, 114, 19);

    compThreshLbl.setBounds (632, 648, 86, 13); compThreshSlider.setBounds (638, 662, 74, 84);
    compMixLbl.setBounds    (762, 648, 86, 13); compMixSlider.setBounds    (768, 662, 74, 84);

    parCompOnBtn.setBounds  (930, 598, 144, 20);
    parAmtLbl.setBounds     (958, 624, 88,  12); parAmtSlider.setBounds (966, 637, 72, 78);
    parRouteLbl.setBounds   (934, 722, 136, 12); parRouteBox.setBounds  (934, 735, 136, 21);

    outGainLbl.setBounds    (1124, 636, 88, 13); outGainSlider.setBounds (1130, 650, 76, 94);
}
