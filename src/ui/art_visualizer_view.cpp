#include "ui/art_visualizer_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "core/utf.h"
#include "ui/borderless_strip.h"
#include "ui/overlay_font.h"
#include "ui/visualizer_menu.h"
#include "ui/visualizer_window.h"

#include <windowsx.h>

#include <chrono>
#include <string>

namespace vizrack {
namespace {

constexpr wchar_t kWindowClass[] = L"VizRack.ArtVisualizer";
constexpr UINT_PTR kRefreshTimer = 0x4152;
constexpr UINT kSceneCommand = 600;
constexpr UINT kPaletteCommand = 700;

} // namespace

ArtVisualizerView::ArtVisualizerView(StereoFrameRing& ring) : ring_(ring) {}

ArtVisualizerView::~ArtVisualizerView() {
    detach();
}

void ArtVisualizerView::configure(ArtVisualizerOptions options, bool gpu,
                                  OptionsChangedCallback callback) {
    presenter_.setGpu(gpu);
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool ArtVisualizerView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!presenter_.available()) {
        error = "Failed to initialize built-in art visualizer graphics.";
        return false;
    }
    hwnd_ = createVisualizerWindow(instance, parent, kWindowClass, windowProc, this,
                                   "art visualizer", error);
    if (!hwnd_) return false;
    lastUpdate_ = std::chrono::steady_clock::now();
    if (!SetTimer(hwnd_, kRefreshTimer, 16, nullptr)) {
        error = "Failed to start the built-in art visualizer refresh timer.";
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

void ArtVisualizerView::detach() {
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    presenter_.reset();
    engine_.reset();
    lastUpdate_ = {};
}

void ArtVisualizerView::resize(int width, int height) {
    resizeVisualizerWindow(hwnd_, width, height);
}

void ArtVisualizerView::setSampleRate(uint32_t sampleRate) noexcept {
    engine_.setSampleRate(sampleRate);
}

void ArtVisualizerView::setShowOverlay(bool show) {
    if (showOverlay_ == show) return;
    showOverlay_ = show;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void ArtVisualizerView::updateSamples() {
    ring_.discardOlderThan(builtin::ArtVisualizerEngine::kMaxSamples);
    auto left = engine_.inputLeft();
    auto right = engine_.inputRight();
    const size_t count = ring_.popPlanar(left.data(), right.data(), left.size());
    engine_.update(count, boundedFrameSeconds(lastUpdate_));
    presenter_.refresh(hwnd_, lastUpdate_);
}

void ArtVisualizerView::drawOverlay(HDC dc, float width, float height) const {
    const auto info = engine_.frameInfo();
    Gdiplus::Graphics graphics(dc);
    const float scale = overlayScale(hwnd_);
    scaleOverlay(graphics, scale);
    width /= scale;
    height /= scale;
    Gdiplus::Font title = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    Gdiplus::SolidBrush bright(Gdiplus::Color(220, 225, 242, 247));
    Gdiplus::SolidBrush dim(Gdiplus::Color(145, 158, 181, 191));
    const auto name = overlayCaps(trw(Str::PluginNameArtVisualizer));
    graphics.DrawString(name.c_str(), -1, &title, {18.0f, 14.0f}, &bright);
    const auto scene = fromUtf8(std::string(info.sceneName));
    const auto palette = fromUtf8(std::string(info.colors.name));
    const auto status = std::vformat(trw(Str::ArtOverlaySelection),
                                     std::make_wformat_args(scene, palette));
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    const bool statusFits = overlayTextWidth(graphics, name, title) +
                            overlayTextWidth(graphics, status, smallFont) + 48.0f <= width;
    right.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    right.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    graphics.DrawString(status.c_str(), -1, &smallFont,
                        {18.0f, statusFits ? 16.0f : 39.0f, width - 36.0f,
                         smallFont.GetHeight(&graphics) + 4.0f}, &right, &dim);
    drawOverlayHint(graphics, smallFont, dim, width, height);
}

void ArtVisualizerView::paint() {
    presenter_.paint(hwnd_, engine_, showOverlay_, [this](HDC dc, float width, float height) {
        drawOverlay(dc, width, height);
    });
}

void ArtVisualizerView::notifyOptionsChanged() {
    if (optionsChanged_) optionsChanged_(engine_.options(), presenter_.prefersGpu());
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void ArtVisualizerView::changeScene(int offset) {
    auto options = engine_.options();
    options.scene = (options.scene + offset + builtin::ArtVisualizerEngine::kSceneCount) %
                    builtin::ArtVisualizerEngine::kSceneCount;
    engine_.setOptions(options);
    notifyOptionsChanged();
}

void ArtVisualizerView::changePalette(int offset) {
    auto options = engine_.options();
    options.palette = adjacentPalette<builtin::ArtVisualizerEngine>(options.palette, offset);
    engine_.setOptions(options);
    notifyOptionsChanged();
}

void ArtVisualizerView::showOptionsMenu(POINT point) {
    const auto options = engine_.options();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    HMENU scenes = CreatePopupMenu();
    for (int index = 0; index < builtin::ArtVisualizerEngine::kSceneCount; ++index) {
        const std::wstring label = fromUtf8(std::string(builtin::ArtVisualizerEngine::sceneName(index)));
        AppendMenuW(scenes, MF_STRING | (index == options.scene ? MF_CHECKED : 0),
                    kSceneCommand + index, label.c_str());
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(scenes), trw(Str::ArtMenuScene).c_str());
    PaletteSwatches swatches;
    appendPaletteMenu<builtin::ArtVisualizerEngine>(hwnd_, menu, kPaletteCommand, options.palette, swatches);
    appendVisualizerMenuFooter(menu, presenter_);
    const UINT command = trackVisualizerOptions(hwnd_, menu, point);
    auto updated = options;
    if (command >= kSceneCommand &&
        command < kSceneCommand + builtin::ArtVisualizerEngine::kSceneCount) {
        updated.scene = static_cast<int>(command - kSceneCommand);
    } else if (command >= kPaletteCommand &&
               command < kPaletteCommand + builtin::ArtVisualizerEngine::kPaletteCount) {
        updated.palette = static_cast<int>(command - kPaletteCommand);
    }
    if (selectVisualizerMenuFooter(presenter_, command, [this] { engine_.setOptions({}); })) {
        notifyOptionsChanged();
        return;
    }
    if (updated.scene != options.scene || updated.palette != options.palette) {
        engine_.setOptions(updated);
        notifyOptionsChanged();
    }
}

LRESULT CALLBACK ArtVisualizerView::windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                               LPARAM lParam) {
    auto* self = reinterpret_cast<ArtVisualizerView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<ArtVisualizerView*>(create->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->proc(message, wParam, lParam)
                : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT ArtVisualizerView::proc(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kRefreshTimer) { updateSamples(); return 0; }
            break;
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: SetFocus(hwnd_); return 0;
        case WM_CONTEXTMENU:
            SetFocus(hwnd_);
            showOptionsMenu({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_SPACE || wParam == VK_RIGHT || wParam == VK_UP) {
                changeScene(1);
                return 0;
            }
            if (wParam == VK_LEFT || wParam == VK_DOWN) {
                changeScene(-1);
                return 0;
            }
            if (wParam == L'C') {
                changePalette(1);
                return 0;
            }
            if (wParam >= L'1' &&
                wParam < L'1' + builtin::ArtVisualizerEngine::kSceneCount) {
                auto options = engine_.options();
                options.scene = static_cast<int>(wParam - L'1');
                engine_.setOptions(options);
                notifyOptionsChanged();
                return 0;
            }
            break;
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
