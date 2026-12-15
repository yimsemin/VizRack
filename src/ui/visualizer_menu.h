#pragma once

#include "core/i18n.h"
#include "core/utf.h"
#include "ui/draw_list_presenter.h"
#include "builtin/visualizer_palette.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <format>
#include <numeric>
#include <string>

namespace vizrack {

inline constexpr UINT kRestoreVisualizerDefaults = 1020;

inline void appendVisualizerMenuFooter(HMENU menu, const DrawListPresenter& presenter) {
    presenter.appendMenu(menu);
    AppendMenuW(menu, MF_STRING, kRestoreVisualizerDefaults,
                trw(Str::MenuRestoreVisualizerDefaults).c_str());
}

template <class Restore>
bool selectVisualizerMenuFooter(DrawListPresenter& presenter, UINT command, Restore restoreOptions) {
    if (command != kRestoreVisualizerDefaults) return presenter.select(command);
    presenter.setGpu(true);
    restoreOptions();
    return true;
}

template <class Engine>
std::array<int, Engine::kPaletteCount> paletteMenuOrder() {
    std::array<int, Engine::kPaletteCount> order{};
    std::iota(order.begin(), order.end(), 0);
    std::ranges::sort(order, {}, [](int index) { return Engine::palette(index).name; });
    return order;
}

template <class Engine>
int adjacentPalette(int selected, int offset) {
    const auto order = paletteMenuOrder<Engine>();
    const auto position = std::ranges::find(order, selected) - order.begin();
    return order[(position + offset + Engine::kPaletteCount) % Engine::kPaletteCount];
}

class PaletteSwatches {
public:
    PaletteSwatches() = default;
    PaletteSwatches(const PaletteSwatches&) = delete;
    PaletteSwatches& operator=(const PaletteSwatches&) = delete;
    ~PaletteSwatches() {
        for (const auto bitmap : bitmaps_) {
            if (bitmap) DeleteObject(bitmap);
        }
    }

    HBITMAP create(HWND window, int index, const builtin::VisualizerPalette& palette) {
        const UINT dpi = GetDpiForWindow(window);
        const int stripeWidth = std::max(1, MulDiv(9, dpi, 96));
        const int width = 3 * stripeWidth;
        const int height = std::max(1, MulDiv(12, dpi, 96));
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = width;
        info.bmiHeader.biHeight = -height;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* pixels = nullptr;
        auto& bitmap = bitmaps_[index];
        bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (bitmap && pixels) {
            auto* row = static_cast<uint32_t*>(pixels);
            const std::array colors{palette.primary, palette.secondary, palette.tertiary};
            for (int y = 0; y < height; ++y) {
                for (const auto color : colors) {
                    row = std::fill_n(row, stripeWidth, color | 0xff000000u);
                }
            }
        }
        return bitmap;
    }

private:
    std::array<HBITMAP, builtin::kVisualizerPaletteCount> bitmaps_{};
};

template <class Engine>
void appendPaletteMenu(HWND window, HMENU menu, UINT commandBase, int selected,
                       PaletteSwatches& swatches) {
    HMENU palettes = CreatePopupMenu();
    if (!palettes) return;
    for (const int index : paletteMenuOrder<Engine>()) {
        const auto& palette = Engine::palette(index);
        auto label = fromUtf8(std::string(palette.name));
        if (index == selected) {
            // A native menu can use the checkmark column for the swatch.
            label = std::vformat(trw(Str::MenuSelectedPalette), std::make_wformat_args(label));
        }
        MENUITEMINFOW item{};
        item.cbSize = sizeof(item);
        item.fMask = MIIM_ID | MIIM_STATE | MIIM_STRING | MIIM_BITMAP;
        item.fState = index == selected ? MFS_CHECKED : MFS_UNCHECKED;
        item.wID = commandBase + index;
        item.dwTypeData = label.data();
        item.hbmpItem = swatches.create(window, index, palette);
        InsertMenuItemW(palettes, GetMenuItemCount(palettes), TRUE, &item);
    }
    if (!AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(palettes),
                     trw(Str::MenuColorPalette).c_str())) {
        DestroyMenu(palettes);
    }
}

inline void appendValueMenu(HMENU parent, const wchar_t* label, UINT commandBase,
                            int currentValue) {
    HMENU values = CreatePopupMenu();
    if (!values) return;
    for (int value = 0; value <= 100; value += 10) {
        AppendMenuW(values, MF_STRING | (value == currentValue ? MF_CHECKED : 0),
                    commandBase + static_cast<UINT>(value / 10), std::to_wstring(value).c_str());
    }
    const auto caption = std::vformat(trw(Str::MenuSettingValue),
                                      std::make_wformat_args(label, currentValue));
    if (!AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(values), caption.c_str())) {
        DestroyMenu(values);
    }
}

} // namespace vizrack
