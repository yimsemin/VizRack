#pragma once

// Shared font rule for every built-in visualizer's overlay text (title +
// status/hint captions). One family and one size pair, so a new built-in
// visualizer never has to invent its own — see AGENTS.md ▸ UI conventions.
//
// "Segoe UI" is the Windows system UI font (Vista+): no bundling, no license
// to track, and Uniscribe/DirectWrite font-linking substitutes Malgun Gothic
// glyphs for Korean text automatically, so both languages render correctly
// through the same Gdiplus::Font.

#include <gdiplus.h>

#include <cwctype>
#include <string>

namespace vizrack {

constexpr wchar_t kOverlayFontFamily[] = L"Segoe UI";
// Logical pixels at 96 DPI. 16 px at 96 DPI is 12 pt.
constexpr float kOverlayTitleSize = 18.0f;
constexpr float kOverlaySmallSize = 16.0f;

inline float overlayScale(HWND window) {
    return static_cast<float>(GetDpiForWindow(window)) / 96.0f;
}

inline void scaleOverlay(Gdiplus::Graphics& graphics, float scale) {
    graphics.SetPageUnit(Gdiplus::UnitPixel);
    graphics.ScaleTransform(scale, scale);
}

inline Gdiplus::Font overlayTitleFont() {
    return Gdiplus::Font(kOverlayFontFamily, kOverlayTitleSize, Gdiplus::FontStyleBold,
                          Gdiplus::UnitPixel);
}

inline Gdiplus::Font overlaySmallFont() {
    return Gdiplus::Font(kOverlayFontFamily, kOverlaySmallSize, Gdiplus::FontStyleRegular,
                          Gdiplus::UnitPixel);
}

inline float overlayTextWidth(Gdiplus::Graphics& graphics, const std::wstring& text,
                              const Gdiplus::Font& font) {
    Gdiplus::RectF bounds;
    graphics.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF{}, &bounds);
    return bounds.Width;
}

inline float drawOverlayFooter(Gdiplus::Graphics& graphics, const Gdiplus::Font& font,
                               const Gdiplus::Brush& brush, float width, float height,
                               const std::wstring& tagline, const std::wstring& hint) {
    constexpr float margin = 18.0f;
    const float line = font.GetHeight(&graphics) + 2.0f;
    const float hintY = height - line - 6.0f;
    const float hintWidth = overlayTextWidth(graphics, hint, font);
    const bool fits = overlayTextWidth(graphics, tagline, font) + hintWidth + 12.0f <= width - 2 * margin;
    Gdiplus::StringFormat caption;
    caption.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    const float taglineWidth = width - 2 * margin - (fits ? hintWidth + 12.0f : 0.0f);
    Gdiplus::RectF bounds;
    graphics.MeasureString(tagline.c_str(), -1, &font, {0.0f, 0.0f, taglineWidth, 2 * line},
                           &caption, &bounds);
    const float taglineHeight = fits ? line : bounds.Height + 2.0f;
    const float taglineY = fits ? hintY : hintY - taglineHeight;
    graphics.DrawString(tagline.c_str(), -1, &font, {margin, taglineY, taglineWidth, taglineHeight},
                        &caption, &brush);
    caption.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    caption.SetAlignment(Gdiplus::StringAlignmentFar);
    graphics.DrawString(hint.c_str(), -1, &font, {margin, hintY, width - 2 * margin, line},
                        &caption, &brush);
    return taglineY;
}

inline void drawOverlayInspiration(Gdiplus::Graphics& graphics, const Gdiplus::Font& font,
                                   const Gdiplus::Brush& brush, const std::wstring& text,
                                   float width, float y) {
    Gdiplus::StringFormat caption;
    caption.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    graphics.DrawString(text.c_str(), -1, &font,
                        {18.0f, y, width - 36.0f, 2 * font.GetHeight(&graphics) + 2.0f},
                        &caption, &brush);
}

// Built-in overlay titles are stylized in all caps (matching the engine-owned
// scene/style names, which are authored in caps already). Uppercasing a
// translated string is a no-op for Hangul, so this keeps the look in both
// languages.
inline std::wstring overlayCaps(std::wstring text) {
    for (wchar_t& character : text) character = static_cast<wchar_t>(std::towupper(character));
    return text;
}

} // namespace vizrack
