#pragma once

#include "builtin/draw_list.h"

#include <windows.h>
#include <d2d1.h>
#include <wrl/client.h>

namespace vizrack {

// Hardware-only. The view replays the same frame through GDI+ on failure.
class GpuDrawListRenderer {
public:
    bool begin(HWND window, UINT width, UINT height, const builtin::DrawList& list);
    HDC beginOverlay();
    bool end();

private:
    bool prepare(HWND window, D2D1_SIZE_U size);
    bool drawArc(const builtin::DrawCommand& command);
    bool draw(const builtin::DrawList& list);

    Microsoft::WRL::ComPtr<ID2D1Factory> factory_;
    Microsoft::WRL::ComPtr<ID2D1HwndRenderTarget> target_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> brush_;
    Microsoft::WRL::ComPtr<ID2D1GdiInteropRenderTarget> overlay_;
};

} // namespace vizrack
