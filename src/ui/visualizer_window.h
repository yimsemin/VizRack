#pragma once

#include <chrono>
#include <string>
#include <string_view>
#include <windows.h>

namespace vizrack {

HWND createVisualizerWindow(HINSTANCE instance, HWND parent, const wchar_t* className,
                            WNDPROC proc, void* view, std::string_view name, std::string& error,
                            DWORD extraStyle = WS_CLIPCHILDREN);
void resizeVisualizerWindow(HWND window, int width, int height);

// Takes ownership of the popup. Menu resources supplied by the caller, such
// as palette swatches, must stay alive until tracking ends.
UINT trackVisualizerOptions(HWND window, HMENU menu, POINT screenPoint);

float elapsedFrameSeconds(std::chrono::steady_clock::time_point& lastUpdate) noexcept;
float boundedFrameSeconds(std::chrono::steady_clock::time_point& lastUpdate) noexcept;

} // namespace vizrack
