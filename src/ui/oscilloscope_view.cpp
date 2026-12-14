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
constexpr UINT kFastFrame = WM_APP + 1;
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
    return fps == 15 ? 67 : (fps == 30 ? 33 : 16);
}

void checkMenu(HMENU menu, UINT command, bool checked) {
    CheckMenuItem(menu, command, MF_BYCOMMAND | (checked ? MF_CHECKED : MF_UNCHECKED));
}

} // namespace

OscilloscopeView::OscilloscopeView(StereoFrameRing& ring) : ring_(ring) {}

OscilloscopeView::~OscilloscopeView() {
    detach();
}

void OscilloscopeView::configure(OscilloscopeOptions options, bool gpu, OptionsChangedCallback callback) {
    presenter_.setGpu(gpu);
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    applyTimer();
}

bool OscilloscopeView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!presenter_.available()) {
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
    if (!applyTimer()) {
        error = "Failed to start the built-in oscilloscope refresh timer.";
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

void OscilloscopeView::detach() {
    if (hwnd_) {
        stopTimer();
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    presenter_.reset();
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

void OscilloscopeView::stopTimer() {
    if (hwnd_) KillTimer(hwnd_, kRefreshTimer);
    fastTimer_ = {};
    framePending_ = false;
}

bool OscilloscopeView::applyTimer() {
    if (!hwnd_) return true;
    stopTimer();
    const int fps = engine_.options().fps;
    if (fps != 120) return SetTimer(hwnd_, kRefreshTimer, timerInterval(fps), nullptr) != 0;

    // SetTimer clamps intervals below 10 ms. Only the UI thread consumes audio and paints.
    try {
        fastTimer_ = std::jthread([this, window = hwnd_](std::stop_token stop) {
            using Clock = std::chrono::steady_clock;
            constexpr auto period = std::chrono::nanoseconds(1'000'000'000 / 120);
            const bool precise = timeBeginPeriod(1) == TIMERR_NOERROR;
            auto next = Clock::now();
            while (!stop.stop_requested()) {
                next += period;
                std::this_thread::sleep_until(next);
                if (stop.stop_requested()) break;
                if (!framePending_.exchange(true) && !PostMessageW(window, kFastFrame, 0, 0)) {
                    framePending_ = false;
                }
                const auto now = Clock::now();
                if (now - next >= period) next = now;
            }
            if (precise) timeEndPeriod(1);
        });
        return true;
    } catch (const std::system_error&) {
        return SetTimer(hwnd_, kRefreshTimer, USER_TIMER_MINIMUM, nullptr) != 0;
    }
}

void OscilloscopeView::updateSamples() {
    ring_.discardOlderThan(builtin::OscilloscopeEngine::kMaxSamples);
    auto left = engine_.inputLeft();
    auto right = engine_.inputRight();
    const size_t count = ring_.popPlanar(left.data(), right.data(), left.size());
    engine_.update(count);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void OscilloscopeView::drawOverlay(HDC dc, float width, float height) const {
    const auto info = engine_.frameInfo();
    const float scale = overlayScale(hwnd_);
    width /= scale;
    height /= scale;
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
    presenter_.paint(hwnd_, engine_, showOverlay_, [this](HDC dc, float width, float height) {
        drawOverlay(dc, width, height);
    });
}

void OscilloscopeView::notifyOptionsChanged() {
    if (optionsChanged_) optionsChanged_(engine_.options(), presenter_.prefersGpu());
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
    presenter_.appendMenu(menu);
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
    if (presenter_.select(command)) {
        notifyOptionsChanged();
        return;
    }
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
        case kFastFrame:
            // Posted frames take priority over input. Yield a tick if a slow paint backed up input.
            if (framePending_.exchange(false) && !HIWORD(GetQueueStatus(QS_INPUT)) &&
                !IsIconic(GetAncestor(hwnd_, GA_ROOT))) {
                updateSamples();
                UpdateWindow(hwnd_);
            }
            return 0;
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
            stopTimer();
            const HWND destroyed = hwnd_;
            SetWindowLongPtrW(destroyed, GWLP_USERDATA, 0);
            hwnd_ = nullptr;
            return DefWindowProcW(destroyed, message, wParam, lParam);
        }
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

} // namespace vizrack
