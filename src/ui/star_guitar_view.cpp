#include "ui/star_guitar_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "core/utf.h"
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

constexpr wchar_t kWindowClass[] = L"VizRack.StarGuitar";
constexpr UINT_PTR kRefreshTimer = 0x5347;
constexpr UINT kLowSensitivityCommand = 920;
constexpr UINT kMidSensitivityCommand = 940;
constexpr UINT kTrebleSensitivityCommand = 960;
constexpr UINT kAirSensitivityCommand = 980;

} // namespace

StarGuitarView::StarGuitarView(StereoFrameRing& ring) : ring_(ring) {}

StarGuitarView::~StarGuitarView() {
    detach();
}

void StarGuitarView::configure(StarGuitarOptions options, bool gpu, OptionsChangedCallback callback) {
    presenter_.setGpu(gpu);
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool StarGuitarView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!presenter_.available()) {
        error = "Failed to initialize built-in star guitar graphics.";
        return false;
    }
    hwnd_ = createVisualizerWindow(instance, parent, kWindowClass, windowProc, this,
                                   "star guitar", error);
    if (!hwnd_) return false;
    ring_.discardOlderThan(0);
    lastUpdate_ = std::chrono::steady_clock::now();
    if (!SetTimer(hwnd_, kRefreshTimer, 16, nullptr)) {
        error = "Failed to start the built-in star guitar refresh timer.";
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

void StarGuitarView::detach() {
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    presenter_.reset();
    engine_.reset();
    lastUpdate_ = {};
}

void StarGuitarView::resize(int width, int height) {
    resizeVisualizerWindow(hwnd_, width, height);
}

void StarGuitarView::setShowOverlay(bool show) {
    if (showOverlay_ == show) return;
    showOverlay_ = show;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void StarGuitarView::updateSamples() {
    auto left = engine_.inputLeft();
    auto right = engine_.inputRight();
    const auto batch = ring_.popLatestPlanar(left.data(), right.data(), left.size());
    if (batch.discontinuous) engine_.resetAudioInput();
    if (batch.count != 0) engine_.setSampleRate(batch.sampleRate);
    engine_.update(batch.count, elapsedFrameSeconds(lastUpdate_));
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void StarGuitarView::drawOverlay(HDC dc, float width, float height) const {
    Gdiplus::Graphics graphics(dc);
    const float scale = overlayScale(hwnd_);
    scaleOverlay(graphics, scale);
    width /= scale;
    height /= scale;
    Gdiplus::Font title = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    Gdiplus::SolidBrush bright(Gdiplus::Color(175, 210, 226, 244));
    Gdiplus::SolidBrush dim(Gdiplus::Color(105, 150, 172, 198));
    const std::wstring name = overlayCaps(trw(Str::PluginNameStarGuitar));
    graphics.DrawString(name.c_str(), -1, &title, {18.0f, 14.0f}, &bright);
    drawOverlayHint(graphics, smallFont, dim, width, height);
    if (!inspiration_.empty()) {
        drawOverlayInspiration(graphics, smallFont, dim, fromUtf8(inspiration_), width, 39.0f);
    }
}

void StarGuitarView::paint() {
    presenter_.paint(hwnd_, engine_, showOverlay_, [this](HDC dc, float width, float height) {
        drawOverlay(dc, width, height);
    });
}

void StarGuitarView::notifyOptionsChanged() {
    if (optionsChanged_) optionsChanged_(engine_.options(), presenter_.prefersGpu());
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void StarGuitarView::showOptionsMenu(POINT point) {
    const auto options = engine_.options();

    // Band-range numbers for the four menu labels below come straight from
    // the engine's own kBandCutoffsHz -- the one place those numbers are
    // written down -- rather than being repeated as literal text here, so a
    // future band re-tune can't leave a menu label stating a stale range.
    const auto& cutoffs = builtin::StarGuitarEngine::kBandCutoffsHz;
    const int lowUpperHz = static_cast<int>(cutoffs[1]);
    const int midUpperKhz = static_cast<int>(cutoffs[3] / 1000.0f);
    const int trebleUpperKhz = static_cast<int>(cutoffs[5] / 1000.0f);
    const std::wstring lowLabel =
        std::vformat(trw(Str::StarGuitarMenuLowSensitivity), std::make_wformat_args(lowUpperHz));
    const std::wstring midLabel = std::vformat(trw(Str::StarGuitarMenuMidSensitivity),
                                               std::make_wformat_args(lowUpperHz, midUpperKhz));
    const std::wstring trebleLabel = std::vformat(
        trw(Str::StarGuitarMenuTrebleSensitivity), std::make_wformat_args(midUpperKhz, trebleUpperKhz));
    const std::wstring airLabel = std::vformat(trw(Str::StarGuitarMenuAirSensitivity),
                                               std::make_wformat_args(trebleUpperKhz));

    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    appendValueMenu(menu, lowLabel.c_str(), kLowSensitivityCommand, options.lowSensitivity);
    appendValueMenu(menu, midLabel.c_str(), kMidSensitivityCommand, options.midSensitivity);
    appendValueMenu(menu, trebleLabel.c_str(), kTrebleSensitivityCommand,
                    options.trebleSensitivity);
    appendValueMenu(menu, airLabel.c_str(), kAirSensitivityCommand, options.airSensitivity);

    appendVisualizerMenuFooter(menu, presenter_);
    const UINT command = trackVisualizerOptions(hwnd_, menu, point);
    auto updated = options;
    const auto applyValue = [command](UINT base, int& destination) {
        if (command < base || command > base + 10) return false;
        destination = static_cast<int>(command - base) * 10;
        return true;
    };
    bool changed = applyValue(kLowSensitivityCommand, updated.lowSensitivity);
    changed = applyValue(kMidSensitivityCommand, updated.midSensitivity) || changed;
    changed = applyValue(kTrebleSensitivityCommand, updated.trebleSensitivity) || changed;
    changed = applyValue(kAirSensitivityCommand, updated.airSensitivity) || changed;
    if (selectVisualizerMenuFooter(presenter_, command, [this] { engine_.setOptions({}); })) {
        notifyOptionsChanged();
        return;
    }
    if (changed) {
        engine_.setOptions(updated);
        notifyOptionsChanged();
    }
}

LRESULT CALLBACK StarGuitarView::windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                            LPARAM lParam) {
    auto* self = reinterpret_cast<StarGuitarView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<StarGuitarView*>(create->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->proc(message, wParam, lParam)
                : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT StarGuitarView::proc(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kRefreshTimer) {
                updateSamples();
                return 0;
            }
            break;
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: SetFocus(hwnd_); return 0;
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
