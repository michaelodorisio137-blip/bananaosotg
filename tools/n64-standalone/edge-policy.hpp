#pragma once

namespace edge {
struct Rect { float left, top, right, bottom; };
constexpr float absf(float a) { return a < 0 ? -a : a; }

// Progressive, centered main-scene guards only. Coordinates are N64 pixels
// before any scaling. Reject split-screen and off-axis windows.
constexpr bool outer(Rect r, Rect view) {
    return r.left >= 0 && r.top >= 0 && r.right <= 320 && r.bottom <= 240 &&
           r.right - r.left >= 272 && r.bottom - r.top >= 176 &&
           absf(r.left + r.right - 320) <= 3 &&
           absf(r.top + r.bottom - 240) <= 3 &&
           (r.left > 0 || r.top > 0 || r.right < 320 || r.bottom < 240) &&
           view.right - view.left >= 264 && view.bottom - view.top >= 170 &&
           absf(view.left + view.right - 320) <= 12 &&
           absf(view.top + view.bottom - 240) <= 12;
}
constexpr bool exact(int srcW, int srcH, int dstW, int dstH) {
    return dstW == 640 && dstH == 480 &&
           ((srcW == 320 && srcH == 240) || (srcW == 640 && srcH == 480));
}
}
