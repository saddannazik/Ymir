#include "scanline_overlay.hpp"

#include <algorithm>
#include <cmath>

namespace app::ui::widgets {

namespace {

    // How dark a point is, given its distance to the center of the band (in fractions of a line).
    // halfBand is half the band thickness; edge is the width of the fade on each side of the band edge.
    float BandDarkness(float distance, float halfBand, float edge) {
        if (edge <= 0.0f) {
            return distance < halfBand ? 1.0f : 0.0f;
        }
        const float lo = halfBand - edge;
        const float hi = halfBand + edge;
        if (distance <= lo) {
            return 1.0f;
        }
        if (distance >= hi) {
            return 0.0f;
        }
        // Smoothstep from 1 (inside the band) to 0 (outside)
        const float t = (distance - lo) / (hi - lo);
        return 1.0f - t * t * (3.0f - 2.0f * t);
    }

} // namespace

void DrawScanlines(ImDrawList *drawList, ImVec2 center, ImVec2 unrotatedSize, Settings::Video::DisplayRotation rotation,
                   uint32 sourceLines, const Settings::Video::Scanlines &config) {
    if (drawList == nullptr || !config.enabled || sourceLines == 0) {
        return;
    }
    const float intensity = std::clamp(config.intensity, 0.0f, 1.0f);
    if (intensity <= 0.0f) {
        return;
    }
    if (unrotatedSize.x <= 1.0f || unrotatedSize.y <= 1.0f) {
        return;
    }

    using Rot = Settings::Video::DisplayRotation;

    // With a horizontal display, the Saturn lines run horizontally on screen and stack from top to bottom.
    // With a vertical display (rotated 90 degrees), they run vertically and stack along the X axis.
    const bool horzDisplay = rotation == Rot::Normal || rotation == Rot::_180;

    // Rotations that make the first Saturn line end up at the bottom (180) or at the right side (90 CW)
    const bool reversed = rotation == Rot::_180 || rotation == Rot::_90CW;

    // Length of the display along the direction the lines stack, and its extent across the lines
    const float along = unrotatedSize.y;
    const float across = unrotatedSize.x;

    // Screen coordinates where the display starts and ends on each axis.
    // The start is snapped to the pixel grid: the display is always drawn at whole-pixel positions, and the center
    // can lose half a pixel when the display size is odd. Being half a pixel off would blur every band.
    const float alongStart = std::floor((horzDisplay ? center.y : center.x) - along * 0.5f + 0.5f);
    const float alongEnd = alongStart + along;
    const float acrossStart = horzDisplay ? center.x - across * 0.5f : center.y - across * 0.5f;
    const float acrossEnd = acrossStart + across;

    // Distance between two Saturn lines on screen
    const float pitch = along / (float)sourceLines;

    // Band shape, in fractions of a line. The band sits at the bottom of each line, like the dark gap below each
    // line on a CRT. (Centering it on the boundary between two lines would split it evenly between two pixels when
    // each line is two pixels tall, turning the stripes into a flat dark tint.)
    const float thickness = std::clamp(config.thickness, 0.1f, 0.9f);
    const float softness = std::clamp(config.softness, 0.0f, 1.0f);
    const float halfBand = thickness * 0.5f;
    const float bandCenter = 1.0f - halfBand;
    const float edge = halfBand * softness;

    // The overlay is drawn one screen pixel row (or column) at a time. Each row gets the average darkness of the
    // band over that row, sampled a few times per pixel. This keeps lines even when the display is scaled by a
    // fractional amount, and lets the soft edges show up even when each line is only a few pixels tall.
    constexpr int kSamples = 8;

    const int firstPixel = (int)std::floor(alongStart);
    const int lastPixel = (int)std::ceil(alongEnd);

    for (int pixel = firstPixel; pixel < lastPixel; ++pixel) {
        float sum = 0.0f;
        int count = 0;
        for (int s = 0; s < kSamples; ++s) {
            const float screenPos = (float)pixel + ((float)s + 0.5f) / (float)kSamples;
            if (screenPos < alongStart || screenPos >= alongEnd) {
                continue;
            }
            float pos = screenPos - alongStart;
            if (reversed) {
                pos = along - pos;
            }
            const float linePos = pos / pitch;
            const float frac = linePos - std::floor(linePos);
            float distance = std::abs(frac - bandCenter); // distance to the band center, wrapping around lines
            distance = std::min(distance, 1.0f - distance);
            sum += BandDarkness(distance, halfBand, edge);
            ++count;
        }
        if (count == 0) {
            continue;
        }

        // Partial pixels at the display edges are weighted by how much of them is covered
        const float darkness = sum / (float)kSamples;
        const int alpha = (int)std::lround(darkness * intensity * 255.0f);
        if (alpha <= 0) {
            continue;
        }
        const ImU32 color = IM_COL32(0, 0, 0, alpha);

        const float p0 = (float)pixel;
        const float p1 = (float)(pixel + 1);
        if (horzDisplay) {
            drawList->AddRectFilled(ImVec2(acrossStart, p0), ImVec2(acrossEnd, p1), color);
        } else {
            drawList->AddRectFilled(ImVec2(p0, acrossStart), ImVec2(p1, acrossEnd), color);
        }
    }
}

void DrawCrtMask(ImDrawList *drawList, ImVec2 center, ImVec2 unrotatedSize, Settings::Video::DisplayRotation rotation) {
    if (drawList == nullptr || unrotatedSize.x <= 1.0f || unrotatedSize.y <= 1.0f) {
        return;
    }
    // Stripes run along the Saturn's vertical axis, so they follow the rotation of the image
    const bool sideways = rotation == Settings::Video::DisplayRotation::_90CW ||
                          rotation == Settings::Video::DisplayRotation::_90CCW;
    const ImVec2 size = sideways ? ImVec2(unrotatedSize.y, unrotatedSize.x) : unrotatedSize;
    const ImVec2 min(std::floor(center.x - size.x * 0.5f), std::floor(center.y - size.y * 0.5f));
    const ImVec2 max(min.x + size.x, min.y + size.y);

    static constexpr float kPitch = 3.0f;          // one stripe every 3 screen pixels
    const ImU32 dark = IM_COL32(0, 0, 0, 72);      // the gap between phosphors
    const ImU32 tint = IM_COL32(255, 255, 255, 10); // a faint glow on the middle phosphor
    drawList->PushClipRect(min, max, true);
    if (!sideways) {
        for (float x = min.x; x < max.x; x += kPitch) {
            drawList->AddRectFilled(ImVec2(x, min.y), ImVec2(x + 1.0f, max.y), dark);
            drawList->AddRectFilled(ImVec2(x + 1.0f, min.y), ImVec2(x + 2.0f, max.y), tint);
        }
    } else {
        for (float y = min.y; y < max.y; y += kPitch) {
            drawList->AddRectFilled(ImVec2(min.x, y), ImVec2(max.x, y + 1.0f), dark);
            drawList->AddRectFilled(ImVec2(min.x, y + 1.0f), ImVec2(max.x, y + 2.0f), tint);
        }
    }
    drawList->PopClipRect();
}

} // namespace app::ui::widgets
