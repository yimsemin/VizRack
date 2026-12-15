#include "ui/rhythm_ripple_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "ui/borderless_strip.h"
#include "ui/overlay_font.h"
#include "ui/visualizer_menu.h"
#include "ui/visualizer_window.h"

#include <windowsx.h>

#include <chrono>
#include <format>
#include <utility>

namespace vizrack {
namespace {

constexpr wchar_t kWindowClass[] = L"VizRack.RhythmRipple";
constexpr UINT_PTR kRefreshTimer = 0x5252; // "RR"
constexpr UINT kSensitivityCommand = 920;
constexpr UINT kSyncDelayCommand = 940;  // +n = n * kSyncDelayStepMs
constexpr int kSyncDelayStepMs = 50;

void appendSyncDelayMenu(HMENU parent, const wchar_t* label, UINT commandBase, int currentMs) {
    HMENU values = CreatePopupMenu();
    if (!values) return;
    const auto delayFormat = trw(Str::RhythmRippleSyncDelayValue);
    for (int ms = 0; ms <= builtin::RhythmRippleEngine::kMaxSyncDelayMs; ms += kSyncDelayStepMs) {
        const auto valueLabel = std::vformat(delayFormat, std::make_wformat_args(ms));
        AppendMenuW(values, MF_STRING | (ms == currentMs ? MF_CHECKED : 0),
                    commandBase + static_cast<UINT>(ms / kSyncDelayStepMs), valueLabel.c_str());
    }
    const auto delay = std::vformat(delayFormat, std::make_wformat_args(currentMs));
    const auto caption = std::vformat(trw(Str::MenuSettingValue), std::make_wformat_args(label, delay));
    if (!AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(values), caption.c_str())) {
        DestroyMenu(values);
    }
}

} // namespace

RhythmRippleView::RhythmRippleView(StereoFrameRing& ring) : ring_(ring) {}

RhythmRippleView::~RhythmRippleView() {
    detach();
}

void RhythmRippleView::configure(RhythmRippleOptions options, bool gpu, OptionsChangedCallback callback) {
    presenter_.setGpu(gpu);
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool RhythmRippleView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!presenter_.available()) {
        error = "Failed to initialize built-in rhythm ripple graphics.";
        return false;
    }
    hwnd_ = createVisualizerWindow(instance, parent, kWindowClass, windowProc, this,
                                   "rhythm ripple", error);
    if (!hwnd_) return false;
    ring_.discardOlderThan(0);
    lastUpdate_ = std::chrono::steady_clock::now();
    if (!SetTimer(hwnd_, kRefreshTimer, 16, nullptr)) {
        error = "Failed to start the built-in rhythm ripple refresh timer.";
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

void RhythmRippleView::detach() {
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    presenter_.reset();
    engine_.reset();
    lastUpdate_ = {};
}

void RhythmRippleView::resize(int width, int height) {
    resizeVisualizerWindow(hwnd_, width, height);
}

void RhythmRippleView::setShowOverlay(bool show) {
    if (showOverlay_ == show) return;
    showOverlay_ = show;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void RhythmRippleView::updateSamples() {
    auto left = engine_.inputLeft();
    auto right = engine_.inputRight();
    const auto batch = ring_.popLatestPlanar(left.data(), right.data(), left.size());
    if (batch.discontinuous) engine_.resetAudioInput();
    if (batch.count != 0) engine_.setSampleRate(batch.sampleRate);
    engine_.update(batch.count, elapsedFrameSeconds(lastUpdate_));
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void RhythmRippleView::drawOverlay(HDC dc, float width, float height) const {
    Gdiplus::Graphics graphics(dc);
    const float scale = overlayScale(hwnd_);
    scaleOverlay(graphics, scale);
    width /= scale;
    height /= scale;
    Gdiplus::Font title = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    Gdiplus::SolidBrush bright(Gdiplus::Color(175, 210, 226, 244));
    Gdiplus::SolidBrush dim(Gdiplus::Color(105, 150, 172, 198));
    const std::wstring name = overlayCaps(trw(Str::PluginNameRhythmRipple));
    graphics.DrawString(name.c_str(), -1, &title, {18.0f, 14.0f}, &bright);
    drawOverlayHint(graphics, smallFont, dim, width, height);
}

void RhythmRippleView::paint() {
    presenter_.paint(hwnd_, engine_, showOverlay_, [this](HDC dc, float width, float height) {
        drawOverlay(dc, width, height);
    });
}

void RhythmRippleView::notifyOptionsChanged() {
    if (optionsChanged_) optionsChanged_(engine_.options(), presenter_.prefersGpu());
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void RhythmRippleView::showOptionsMenu(POINT point) {
    const auto options = engine_.options();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    appendValueMenu(menu, trw(Str::RhythmRippleMenuSensitivity).c_str(), kSensitivityCommand,
                    options.sensitivity);
    appendSyncDelayMenu(menu, trw(Str::RhythmRippleMenuSyncDelay).c_str(), kSyncDelayCommand,
                        options.syncDelayMs);

    appendVisualizerMenuFooter(menu, presenter_);
    const UINT command = trackVisualizerOptions(hwnd_, menu, point);
    auto updated = options;
    bool changed = false;
    if (command >= kSensitivityCommand && command <= kSensitivityCommand + 10) {
        updated.sensitivity = static_cast<int>(command - kSensitivityCommand) * 10;
        changed = true;
    } else if (command >= kSyncDelayCommand &&
               command <= kSyncDelayCommand + builtin::RhythmRippleEngine::kMaxSyncDelayMs / kSyncDelayStepMs) {
        updated.syncDelayMs = static_cast<int>(command - kSyncDelayCommand) * kSyncDelayStepMs;
        changed = true;
    }
    if (selectVisualizerMenuFooter(presenter_, command, [this] { engine_.setOptions({}); })) {
        notifyOptionsChanged();
        return;
    }
    if (changed) {
        engine_.setOptions(updated);
        notifyOptionsChanged();
    }
}

LRESULT CALLBACK RhythmRippleView::windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                              LPARAM lParam) {
    auto* self = reinterpret_cast<RhythmRippleView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<RhythmRippleView*>(create->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->proc(message, wParam, lParam)
                : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT RhythmRippleView::proc(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kRefreshTimer) {
                updateSamples();
                return 0;
            }
            break;
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: {
            SetFocus(hwnd_);
            RECT client{};
            GetClientRect(hwnd_, &client);
            engine_.dropRippleAt(static_cast<float>(GET_X_LPARAM(lParam)),
                                 static_cast<float>(GET_Y_LPARAM(lParam)),
                                 static_cast<float>(client.right), static_cast<float>(client.bottom));
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        case WM_CONTEXTMENU:
            SetFocus(hwnd_);
            showOptionsMenu({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_NCHITTEST:
            if (isInBorderlessDragStrip(hwnd_, lParam)) return HTTRANSPARENT;
            break;
        case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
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
