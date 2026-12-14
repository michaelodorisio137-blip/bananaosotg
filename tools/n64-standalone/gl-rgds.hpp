#pragma once

#include <cstdint>

namespace azn64 {
// Wave Race US rev 1: match the exact known display-list and framebuffer layout.
constexpr bool waveRace(std::uint32_t crc1, std::uint32_t crc2)
{
    return crc1 == 0x492F4B61 && crc2 == 0x04E5146A;
}
constexpr bool waveRaceMainColor(std::uint32_t address)
{
    return address == 0x38F800 || address == 0x3B5000 || address == 0x3DA800;
}
constexpr bool waveRaceOverscan(float x0, float y0, float x1, float y1)
{
    return x0 == 8 && ((y0 == 20 && x1 == 311 && y1 == 219) ||
                       (y0 == 12 && x1 == 311 && y1 == 229));
}
constexpr bool waveRaceBackdrop(int x0, int y0, int x1, int y1, int sx1, int sy1)
{
    // Fill-cycle lower-right coordinates have already been made exclusive.
    return x0 == 8 && y0 == 20 && x1 == 311 && y1 == 220 && sx1 == 310 && sy1 == 218;
}
constexpr bool exactScanout(int width, int height, int outputWidth, int outputHeight)
{
    return ((width == 320 && height == 240) || (width == 640 && height == 480)) &&
           outputWidth == 640 && outputHeight == 480;
}
}
