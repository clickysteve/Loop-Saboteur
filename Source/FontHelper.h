#pragma once

#include <JuceHeader.h>
#include "BinaryData.h"

// The headline font. We ship Anton (SIL Open Font License, see
// Resources/fonts/OFL.txt) inside the plugin instead of asking the system for
// Impact, so the interface looks the same on macOS, Windows and Linux.
namespace FontHelper
{
    struct Face
    {
        juce::Typeface::Ptr typeface = juce::Typeface::createSystemTypefaceFor (
            BinaryData::AntonRegular_ttf, (size_t) BinaryData::AntonRegular_ttfSize);
    };

    inline juce::Font impact (float size, int style = juce::Font::plain)
    {
        // Shared by every open editor, and released before JUCE shuts down.
        const juce::SharedResourcePointer<Face> face;

        // Anton's capitals fill less of the line height than Impact's did.
        constexpr float kMatchImpactCaps = 1.135f;

        juce::Font f (juce::FontOptions (face->typeface)
                          .withMetricsKind (juce::TypefaceMetricsKind::portable)
                          .withHeight (size * kMatchImpactCaps));
        f.setUnderline ((style & juce::Font::underlined) != 0);
        return f;
    }
}
