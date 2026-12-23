#pragma once
#include <algorithm>

namespace workspaceLayout
{
    // All measurements except the Win32 tracking limit are in effective pixels.
    constexpr int minWidth = 480, minHeight = 420;
    constexpr int minPane = 310, maxPane = 640;
    constexpr int pixels(int value, int dpi)
    {
        return (value * dpi + 48) / 96;
    }
    constexpr double details(double available, int preferred)
    {
        // Keep the composer and the session toolbar usable even at the rail breakpoint.
        double limit = std::clamp(available - 420., double(minPane), double(maxPane));
        return std::clamp(double(preferred ? preferred : (available < 935 ? minPane : 348)),
                          double(minPane), limit);
    }
}
