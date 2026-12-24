#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>

namespace radiogaga::ui
{
    struct Metrics
    {
        bool isMobileTouch = false;
        bool isCompactWidth = false;
        bool isPortrait = false;

        int outerPadding = 12;
        int sectionGap = 10;
        int controlGap = 8;
        int minTouchSize = 28;
        int headerHeight = 40;
        float fontScale = 1.0f;

        int scaled (int basePx) const noexcept
        {
            return std::max (1, juce::roundToInt (static_cast<float> (basePx) * fontScale));
        }

        int buttonHeight (int availableHeight, int minTouchOverride = -1) const noexcept
        {
            const int floorPx = minTouchOverride > 0 ? minTouchOverride : minTouchSize;
            const int ratioPx = juce::roundToInt (static_cast<float> (availableHeight) * (isMobileTouch ? 0.72f : 0.65f));
            const int capPx   = isMobileTouch ? 64 : 44;
            return std::clamp (ratioPx, floorPx, capPx);
        }

        int buttonWidthForRow (int rowWidth, int count, int gap) const noexcept
        {
            if (count <= 0) return 0;
            const int usable = std::max (0, rowWidth - gap * (count - 1));
            return usable / count;
        }
    };

    inline Metrics computeMetrics (juce::Rectangle<int> bounds, float displayScale = 1.0f) noexcept
    {
        Metrics m;
        const int w = std::max (1, bounds.getWidth());
        const int h = std::max (1, bounds.getHeight());

#if JUCE_ANDROID || JUCE_IOS
        m.isMobileTouch = true;
#else
        m.isMobileTouch = false;
#endif

        m.isPortrait = h > w;
        m.isCompactWidth = w < 720;

        if (m.isMobileTouch)
        {
            m.outerPadding = m.isCompactWidth ? 10 : 14;
            m.sectionGap   = m.isCompactWidth ? 8  : 12;
            m.controlGap   = m.isCompactWidth ? 6  : 10;
            m.minTouchSize = 44;
            m.headerHeight = m.isPortrait ? (m.isCompactWidth ? 48 : 52)
                                          : (m.isCompactWidth ? 40 : 46);
            m.fontScale    = std::clamp (displayScale * (m.isCompactWidth ? 1.08f : 1.15f), 1.0f, 1.45f);
        }
        else
        {
            m.outerPadding = 12;
            m.sectionGap   = 10;
            m.controlGap   = 8;
            m.minTouchSize = 28;
            m.headerHeight = 40;
            m.fontScale    = std::clamp (displayScale, 0.9f, 1.35f);
        }

        return m;
    }
} // namespace radiogaga::ui
