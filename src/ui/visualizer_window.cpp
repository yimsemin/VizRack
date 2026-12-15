#include "ui/visualizer_window.h"

#include "core/utf.h"

#include <algorithm>
#include <utility>

namespace vizrack {

HWND createVisualizerWindow(HINSTANCE instance, HWND parent, const wchar_t* className,
                            WNDPROC proc, void* view, std::string_view name, std::string& error,
                            DWORD extraStyle) {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = proc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = className;
    if (!RegisterClassExW(&windowClass)) {
        const DWORD code = GetLastError();
        if (code != ERROR_CLASS_ALREADY_EXISTS) {
            error = "Failed to register the built-in " + std::string(name) + " window: " +
                    formatWindowsError(code);
            return nullptr;
        }
    }

    RECT client{};
    GetClientRect(parent, &client);
    constexpr DWORD childStyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS;
    const HWND window = CreateWindowExW(0, className, nullptr, childStyle | extraStyle,
                                       0, 0, client.right, client.bottom, parent, nullptr,
                                       instance, view);
    if (!window) {
        const DWORD code = GetLastError();
        error = "Failed to create the built-in " + std::string(name) + " window: " +
                formatWindowsError(code);
    }
    return window;
}

void resizeVisualizerWindow(HWND window, int width, int height) {
    if (!window) return;
    SetWindowPos(window, nullptr, 0, 0, std::max(0, width), std::max(0, height),
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

UINT trackVisualizerOptions(HWND window, HMENU menu, POINT point) {
    if (point.x == -1 && point.y == -1) {
        RECT rect{};
        GetWindowRect(window, &rect);
        point = {rect.left + 24, rect.top + 48};
    }
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                        point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    return command;
}

float elapsedFrameSeconds(std::chrono::steady_clock::time_point& lastUpdate) noexcept {
    const auto now = std::chrono::steady_clock::now();
    const auto previous = std::exchange(lastUpdate, now);
    return previous.time_since_epoch().count() == 0
        ? 1.0f / 60.0f : std::chrono::duration<float>(now - previous).count();
}

float boundedFrameSeconds(std::chrono::steady_clock::time_point& lastUpdate) noexcept {
    return std::clamp(elapsedFrameSeconds(lastUpdate), 1.0f / 240.0f, 1.0f / 15.0f);
}

} // namespace vizrack
