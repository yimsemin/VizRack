#include "ui/oscilloscope_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "core/utf.h"
#include "ui/borderless_strip.h"
#include "ui/overlay_font.h"

#include <algorithm>
#include <string>
#include <windowsx.h>
#include <mmsystem.h>

namespace vizrack {
namespace {

constexpr wchar_t kWindowClass[] = L"VizRack.Oscilloscope";
constexpr UINT_PTR kRefreshTimer = 0x4f53;
constexpr UINT kModeWaveform = 100;
constexpr UINT kModeHistory = 101;
constexpr UINT kScaleSmall = 200;
constexpr UINT kScaleNormal = 201;
constexpr UINT kScaleLarge = 202;
constexpr UINT kSmoothingOff = 300;
constexpr UINT kSmoothingLight = 301;
constexpr UINT kSmoothingStrong = 302;
constexpr UINT kFps15 = 415;
constexpr UINT kFps30 = 430;
constexpr UINT kFps60 = 460;
constexpr UINT kFps120 = 4120;

int timerInterval(int fps) {
    return fps == 15 ? 67 : (fps == 30 ? 33 : (fps == 120 ? 8 : 16));
}

void checkMenu(HMENU menu, UINT command, bool checked) {
    CheckMenuItem(menu, command, MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
}

} // namespace

OscilloscopeView::OscilloscopeView(StereoFrameRing& ring) : ring_(ring) {}

OscilloscopeView::~OscilloscopeView() {
    detach();
}

void OscilloscopeView::configure(OscilloscopeOptions options,
                                  OptionsChangedCallback callback) {
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    applyTimer();
}

bool OscilloscopeView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!renderer_.available()) {
        error = "Failed to initialize built-in oscilloscope graphics.";
        return false;
    }
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "Failed to register the built-in oscilloscope window: " +
                formatWindowsError(GetLastError());
        return false;
    }
    RECT client{};
    GetClientRect(parent, &client);
    hwnd_ = CreateWindowExW(0, kWindowClass, nullptr,
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                            0, 0, client.right, client.bottom, parent, nullptr, instance, this);
    if (!hwnd_) {
        error = "Failed to create the built-in oscilloscope window: " +
                formatWindowsError(GetLastError());
        return false;
    }
    if (engine_.options().fps == 120) {
        highResTimer_ = timeBeginPeriod(1) == TIMERR_NOERROR;
    }
    if (!SetTimer(hwnd_, kRefreshTimer, timerInterval(engine_.options().fps), nullptr)) {
        error = "Failed to start the built-in oscilloscope refresh timer.";
        if (highResTimer_) { timeEndPeriod(1); highResTimer_ = false; }
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

void OscilloscopeView::detach() {
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (highResTimer_) { timeEndPeriod(1); highResTimer_ = false; }
    backBuffer_.reset();
    engine_.reset();
}

void OscilloscopeView::resize(int width, int height) {
    if (!hwnd_) return;
    SetWindowPos(hwnd_, nullptr, 0, 0, std::max(0, width), std::max(0, height),
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void OscilloscopeView::setSampleRate(uint32_t sampleRate) noexcept {
    engine_.setSampleRate(sampleRate);
}

void OscilloscopeView::setShowOverlay(bool show) {
    if (showOverlay_ == show) return;
    showOverlay_ = show;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void OscilloscopeView::applyTimer() {
    if (!hwnd_) return;
    KillTimer(hwnd_, kRefreshTimer);
    const bool wantHighRes = engine_.options().fps == 120;
    if (wantHighRes != highResTimer_) {
        if (highResTimer_) timeEndPeriod(1);
        highResTimer_ = wantHighRes && timeBeginPeriod(1) == TIMERR_NOERROR;
    }
    SetTimer(hwnd_, kRefreshTimer, timerInterval(engine_.options().fps), nullptr);
}

void OscilloscopeView::updateSamples() {
    ring_.discardOlderThan(builtin::OscilloscopeEngine::kMaxSamples);
    auto left = engine_.inputLeft();
    auto right = engine_.inputRight();
    const size_t count = ring_.popPlanar(left.data(), right.data(), left.size());
    engine_.update(count);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void OscilloscopeView::drawOverlay(HDC dc, const RECT& client) const {
    const auto info = engine_.frameInfo();
    const float scale = overlayScale(hwnd_);
    const float width = static_cast<float>(client.right) / scale;
    const float height = static_cast<float>(client.bottom) / scale;
    Gdiplus::Graphics graphics(dc);
    scaleOverlay(graphics, scale);
    Gdiplus::Font titleFont = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    Gdiplus::SolidBrush muted(Gdiplus::Color(145, 168, 174));
    const std::wstring title =
        trw(info.options.historyMode ? Str::ScopeTitleHistory : Str::ScopeTitleWaveform);
    graphics.DrawString(title.c_str(), -1, &titleFont, {12.0f, 10.0f}, &muted);
    const std::wstring status = std::to_wstring(info.sampleRate) + L" Hz  |  " +
                                std::to_wstring(info.options.fps) + L" FPS";
    const bool statusFits = overlayTextWidth(graphics, title, titleFont) +
                            overlayTextWidth(graphics, status, smallFont) + 36.0f <= width;
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    graphics.DrawString(status.c_str(), -1, &smallFont,
                        {width - 12.0f, statusFits ? 12.0f : 34.0f}, &right, &muted);
    const std::wstring hint = trw(Str::ScopeHintRightClick);
    graphics.DrawString(hint.c_str(), -1, &smallFont,
                        {width - 12.0f, height - smallFont.GetHeight(&graphics) - 5.0f}, &right, &muted);
    Gdiplus::SolidBrush leftChannel(Gdiplus::Color(58, 214, 174));
    Gdiplus::SolidBrush rightChannel(Gdiplus::Color(85, 168, 255));
    graphics.DrawString(L"L", 1, &smallFont, {12.0f, std::max(34.0f, height / 4 - 20.0f)}, &leftChannel);
    graphics.DrawString(L"R", 1, &smallFont, {12.0f, std::max(34.0f, height * 3 / 4 - 20.0f)}, &rightChannel);
    if (!info.options.historyMode && !info.hasSignalTrace) {
        Gdiplus::StringFormat center;
        center.SetAlignment(Gdiplus::StringAlignmentCenter);
        center.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        graphics.DrawString(trw(Str::ScopePlaySomeAudio).c_str(), -1, &smallFont,
                            {12.0f, 0.0f, width - 24.0f, height}, &center, &muted);
    }
}

void OscilloscopeView::paint() {
    PAINTSTRUCT paint{};
    HDC target = BeginPaint(hwnd_, &paint);
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = client.right;
    const int height = client.bottom;
    if (width <= 0 || height <= 0) {
        EndPaint(hwnd_, &paint);
        return;
    }
    const bool buffered = backBuffer_.ensure(target, width, height);
    HDC dc = buffered ? backBuffer_.dc() : target;
    engine_.buildFrame(static_cast<float>(width), static_cast<float>(height), drawList_);
    renderer_.render(dc, drawList_);
    if (showOverlay_) drawOverlay(dc, client);
    if (buffered) backBuffer_.present(target, width, height);
    EndPaint(hwnd_, &paint);
}

void OscilloscopeView::notifyOptionsChanged() {
    if (optionsChanged_) optionsChanged_(engine_.options());
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void OscilloscopeView::showOptionsMenu(POINT point) {
    if (point.x == -1 && point.y == -1) {
        RECT rect{};
        GetWindowRect(hwnd_, &rect);
        point = {rect.left + 24, rect.top + 48};
    }
    auto options = engine_.options();
    HMENU menu = CreatePopupMenu();
    HMENU mode = CreatePopupMenu();
    HMENU scale = CreatePopupMenu();
    HMENU smoothing = CreatePopupMenu();
    HMENU fps = CreatePopupMenu();
    AppendMenuW(mode, MF_STRING, kModeWaveform, trw(Str::ScopeMenuModeWaveform).c_str());
    AppendMenuW(mode, MF_STRING, kModeHistory, trw(Str::ScopeMenuModeHistory).c_str());
    AppendMenuW(scale, MF_STRING, kScaleSmall, trw(Str::ScopeMenuScaleSmall).c_str());
    AppendMenuW(scale, MF_STRING, kScaleNormal, trw(Str::ScopeMenuScaleNormal).c_str());
    AppendMenuW(scale, MF_STRING, kScaleLarge, trw(Str::ScopeMenuScaleLarge).c_str());
    AppendMenuW(smoothing, MF_STRING, kSmoothingOff, trw(Str::ScopeMenuSmoothingOff).c_str());
    AppendMenuW(smoothing, MF_STRING, kSmoothingLight, trw(Str::ScopeMenuSmoothingLight).c_str());
    AppendMenuW(smoothing, MF_STRING, kSmoothingStrong, trw(Str::ScopeMenuSmoothingStrong).c_str());
    AppendMenuW(fps, MF_STRING, kFps15, L"15 FPS");
    AppendMenuW(fps, MF_STRING, kFps30, L"30 FPS");
    AppendMenuW(fps, MF_STRING, kFps60, L"60 FPS");
    AppendMenuW(fps, MF_STRING, kFps120, L"120 FPS");
    checkMenu(mode, options.historyMode ? kModeHistory : kModeWaveform, true);
    checkMenu(scale, options.scalePercent == 50 ? kScaleSmall :
                     (options.scalePercent == 100 ? kScaleLarge : kScaleNormal), true);
    checkMenu(smoothing, kSmoothingOff + static_cast<UINT>(options.smoothing), true);
    checkMenu(fps, options.fps == 15 ? kFps15 :
                   (options.fps == 30 ? kFps30 : (options.fps == 120 ? kFps120 : kFps60)),
              true);
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(mode), trw(Str::ScopeMenuDisplayMode).c_str());
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(scale), trw(Str::ScopeMenuWaveformSize).c_str());
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(smoothing),
                trw(Str::ScopeMenuLineStability).c_str());
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(fps), trw(Str::ScopeMenuFrameRate).c_str());
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                        point.x, point.y, 0, hwnd_, nullptr);
    if (command == kModeWaveform || command == kModeHistory) {
        options.historyMode = command == kModeHistory;
    }
    if (command >= kScaleSmall && command <= kScaleLarge) {
        options.scalePercent = command == kScaleSmall ? 50 : (command == kScaleLarge ? 100 : 70);
    }
    if (command >= kSmoothingOff && command <= kSmoothingStrong) {
        options.smoothing = static_cast<int>(command - kSmoothingOff);
    }
    const bool fpsChanged =
        command == kFps15 || command == kFps30 || command == kFps60 || command == kFps120;
    if (fpsChanged) {
        options.fps = command == kFps15 ? 15 :
                      (command == kFps30 ? 30 : (command == kFps120 ? 120 : 60));
    }
    DestroyMenu(menu);
    if (command) {
        engine_.setOptions(options);
        if (fpsChanged) applyTimer();
        notifyOptionsChanged();
    }
}

LRESULT CALLBACK OscilloscopeView::windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                              LPARAM lParam) {
    auto* self = reinterpret_cast<OscilloscopeView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<OscilloscopeView*>(create->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->proc(message, wParam, lParam)
                : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT OscilloscopeView::proc(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kRefreshTimer) { updateSamples(); return 0; }
            break;
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_CONTEXTMENU:
            showOptionsMenu({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_NCHITTEST:
            if (isInBorderlessDragStrip(hwnd_, lParam)) return HTTRANSPARENT;
            break;
        case WM_NCDESTROY: {
            const HWND destroyed = hwnd_;
            SetWindowLongPtrW(destroyed, GWLP_USERDATA, 0);
            hwnd_ = nullptr;
            return DefWindowProcW(destroyed, message, wParam, lParam);
        }
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

} // namespace vizrack
