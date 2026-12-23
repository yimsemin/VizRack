#pragma once

#include "builtin/draw_list.h"

#include <windows.h>
#include <d2d1.h>
#include <wrl/client.h>
#include <array>

namespace vizrack {

// Hardware-only. The view replays the same frame through GDI+ on failure.
class GpuDrawListRenderer {
public:
    explicit GpuDrawListRenderer(D2D1_PRESENT_OPTIONS options = D2D1_PRESENT_OPTIONS_NONE)
        : options_(options) {}
    bool begin(HWND window, UINT width, UINT height, const builtin::DrawList& list, float scale = 1.0f);
    HDC beginOverlay();
    bool end();

private:
    bool prepare(HWND window, D2D1_SIZE_U size);
    bool drawArc(const builtin::DrawCommand& command);
    bool draw(const builtin::DrawList& list);
    ID2D1LinearGradientBrush* verticalBrush(builtin::Color top, builtin::Color bottom);
    ID2D1RadialGradientBrush* radialBrush(builtin::Color center, builtin::Color edge);

    template<class Brush>
    struct Gradient {
        Microsoft::WRL::ComPtr<Brush> brush;
        uint32_t start{};
        uint32_t finish{};
    };

    D2D1_PRESENT_OPTIONS options_;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap> bitmap_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1GdiInteropRenderTarget> overlay_;
    std::array<Gradient<ID2D1LinearGradientBrush>, 2> verticals_{};
    size_t nextVertical_{};
    std::array<Gradient<ID2D1RadialGradientBrush>, 12> radials_{};
    size_t nextRadial_{};
};

} // namespace vizrack
