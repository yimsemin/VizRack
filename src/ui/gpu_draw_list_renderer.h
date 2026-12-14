#pragma once

#include "builtin/draw_list.h"

#include <windows.h>
#include <d2d1.h>
#include <wrl/client.h>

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

    D2D1_PRESENT_OPTIONS options_;
    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1GdiInteropRenderTarget> overlay_;
};

} // namespace vizrack
