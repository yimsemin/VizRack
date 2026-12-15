#include "ui/campfire_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "ui/borderless_strip.h"
#include "ui/overlay_font.h"
#include "ui/visualizer_menu.h"
#include "ui/visualizer_window.h"

#include <windowsx.h>

#include <chrono>
#include <utility>

namespace vizrack {
namespace {

constexpr wchar_t kWindowClass[] = L"VizRack.Campfire";
constexpr UINT_PTR kRefreshTimer = 0x4346;
constexpr UINT kFlameResponseCommand = 600;
constexpr UINT kStarSpeedCommand = 620;
constexpr UINT kStarBrightnessCommand = 640;
constexpr UINT kStarResponseCommand = 660;
constexpr UINT kParticleAmountCommand = 680;
constexpr UINT kParticleIntensityCommand = 700;

} // namespace

CampfireView::CampfireView(StereoFrameRing& ring) : ring_(ring) {}

CampfireView::~CampfireView() {
    detach();
}

void CampfireView::configure(CampfireOptions options, bool gpu,
                             OptionsChangedCallback callback) {
    presenter_.setGpu(gpu);
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool CampfireView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!presenter_.available()) {
        error = "Failed to initialize built-in campfire graphics.";
        return false;
    }
    hwnd_ = createVisualizerWindow(instance, parent, kWindowClass, windowProc, this,
                                   "campfire", error);
    if (!hwnd_) return false;
    lastUpdate_ = std::chrono::steady_clock::now();
    if (!SetTimer(hwnd_, kRefreshTimer, 16, nullptr)) {
        error = "Failed to start the built-in campfire refresh timer.";
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

void CampfireView::detach() {
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    presenter_.reset();
    engine_.reset();
    lastUpdate_ = {};
}

void CampfireView::resize(int width, int height) {
    resizeVisualizerWindow(hwnd_, width, height);
}

void CampfireView::setSampleRate(uint32_t sampleRate) noexcept {
    engine_.setSampleRate(sampleRate);
}

void CampfireView::setShowOverlay(bool show) {
    if (showOverlay_ == show) return;
    showOverlay_ = show;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void CampfireView::updateSamples() {
    ring_.discardOlderThan(builtin::CampfireEngine::kMaxSamples);
    auto left = engine_.inputLeft();
    auto right = engine_.inputRight();
    const size_t count = ring_.popPlanar(left.data(), right.data(), left.size());
    engine_.update(count, boundedFrameSeconds(lastUpdate_));
    presenter_.refresh(hwnd_, lastUpdate_);
}

void CampfireView::drawOverlay(HDC dc, float width, float height) const {
    Gdiplus::Graphics graphics(dc);
    const float scale = overlayScale(hwnd_);
    scaleOverlay(graphics, scale);
    width /= scale;
    height /= scale;
    Gdiplus::Font title = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    Gdiplus::SolidBrush warm(Gdiplus::Color(175, 244, 220, 188));
    Gdiplus::SolidBrush dim(Gdiplus::Color(105, 188, 165, 145));
    const std::wstring name = overlayCaps(trw(Str::PluginNameCampfire));
    graphics.DrawString(name.c_str(), -1, &title, {18.0f, 14.0f}, &warm);
    drawOverlayHint(graphics, smallFont, dim, width, height);
}

void CampfireView::paint() {
    presenter_.paint(hwnd_, engine_, showOverlay_, [this](HDC dc, float width, float height) {
        drawOverlay(dc, width, height);
    });
}

void CampfireView::notifyOptionsChanged() {
    if (optionsChanged_) optionsChanged_(engine_.options(), presenter_.prefersGpu());
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void CampfireView::showOptionsMenu(POINT point) {
    const auto options = engine_.options();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    appendValueMenu(menu, trw(Str::CampfireMenuFlameResponse).c_str(), kFlameResponseCommand,
                    options.flameResponse);
    appendValueMenu(menu, trw(Str::CampfireMenuStarSpeed).c_str(), kStarSpeedCommand,
                    options.starSpeed);
    appendValueMenu(menu, trw(Str::CampfireMenuStarBrightness).c_str(), kStarBrightnessCommand,
                    options.starBrightness);
    appendValueMenu(menu, trw(Str::CampfireMenuStarResponse).c_str(), kStarResponseCommand,
                    options.starResponse);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    appendValueMenu(menu, trw(Str::CampfireMenuSparkAmount).c_str(), kParticleAmountCommand,
                    options.particleAmount);
    appendValueMenu(menu, trw(Str::CampfireMenuSparkIntensity).c_str(), kParticleIntensityCommand,
                    options.particleIntensity);

    appendVisualizerMenuFooter(menu, presenter_);
    const UINT command = trackVisualizerOptions(hwnd_, menu, point);
    auto updated = options;
    const auto applyValue = [command](UINT base, int& destination) {
        if (command < base || command > base + 10) return false;
        destination = static_cast<int>(command - base) * 10;
        return true;
    };
    const bool changed =
        applyValue(kFlameResponseCommand, updated.flameResponse) ||
        applyValue(kStarSpeedCommand, updated.starSpeed) ||
        applyValue(kStarBrightnessCommand, updated.starBrightness) ||
        applyValue(kStarResponseCommand, updated.starResponse) ||
        applyValue(kParticleAmountCommand, updated.particleAmount) ||
        applyValue(kParticleIntensityCommand, updated.particleIntensity);
    if (selectVisualizerMenuFooter(presenter_, command, [this] { engine_.setOptions({}); })) {
        notifyOptionsChanged();
        return;
    }
    if (changed) {
        engine_.setOptions(updated);
        notifyOptionsChanged();
    }
}

LRESULT CALLBACK CampfireView::windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                          LPARAM lParam) {
    auto* self = reinterpret_cast<CampfireView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<CampfireView*>(create->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->proc(message, wParam, lParam)
                : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT CampfireView::proc(UINT message, WPARAM wParam, LPARAM lParam) {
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
