#include "ui/spectrum3d_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "core/utf.h"
#include "ui/borderless_strip.h"
#include "ui/overlay_font.h"
#include "ui/visualizer_menu.h"
#include "ui/visualizer_window.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <string>
#include <utility>

namespace vizrack {
namespace {

constexpr UINT_PTR kRefreshTimer = 0x5350;
constexpr UINT_PTR kWheelSaveTimer = 0x5351;
constexpr UINT kWheelSaveDelayMs = 180;
constexpr UINT kPaletteCommand = 700;
constexpr UINT kRotationCommand = 720;  // 12 yaw presets
constexpr UINT kTiltCommand = 740;
constexpr UINT kDepthCommand = 760;
constexpr UINT kHeightCommand = 780;
constexpr UINT kPitchCommand = 800;  // 13 pitch presets
constexpr UINT kPerspectiveCommand = 820;
constexpr UINT kViewPresetCommand = 860;  // kViewPresets entries

struct ViewPreset {
    Str label;
    float yaw;
    float pitch;
};
// The first entry is the default view and also restores the default perspective.
const ViewPreset kViewPresets[] = {
    {Str::SpectrumViewDefault, 30.0f, 22.5f}, {Str::SpectrumViewFront, 0.0f, 12.0f},
    {Str::SpectrumViewSide, 90.0f, 12.0f},    {Str::SpectrumViewBack, 180.0f, 12.0f},
    {Str::SpectrumViewLow, 30.0f, -25.0f},
};
constexpr float kDragDegreesPerPixel = 0.4f;
constexpr int kWheelPerspectiveStep = 5;

// Preset menu of angles in degrees: first, first + step, ... first + (count - 1) * step.
void appendAngleMenu(HMENU parent, const wchar_t* label, UINT commandBase, float current,
                     int first, int step, int count) {
    HMENU values = CreatePopupMenu();
    if (!values) return;
    for (int index = 0; index < count; ++index) {
        const int degrees = first + index * step;
        const bool checked = std::abs(current - static_cast<float>(degrees)) < 0.5f;
        AppendMenuW(values, MF_STRING | (checked ? MF_CHECKED : 0),
                    commandBase + static_cast<UINT>(index),
                    (std::to_wstring(degrees) + L"\u00B0").c_str());
    }
    const auto angle = std::format(L"{:.1f}°", current);
    const auto caption = std::vformat(trw(Str::MenuSettingValue), std::make_wformat_args(label, angle));
    if (!AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(values), caption.c_str())) {
        DestroyMenu(values);
    }
}

} // namespace

Spectrum3dView::Spectrum3dView(StereoFrameRing& ring, int style)
    : ring_(ring),
      style_(std::clamp(style, 0, builtin::Spectrum3dEngine::kStyleCount - 1)),
      windowClass_(style_ == 1 ? L"VizRack.JoyDivision" : L"VizRack.Spectrum3d") {}

Spectrum3dView::~Spectrum3dView() {
    detach();
}

void Spectrum3dView::configure(Spectrum3dOptions options, bool gpu, OptionsChangedCallback callback) {
    options.style = style_;
    presenter_.setGpu(gpu);
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool Spectrum3dView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!presenter_.available()) {
        error = "Failed to initialize built-in 3D spectrum graphics.";
        return false;
    }
    hwnd_ = createVisualizerWindow(instance, parent, windowClass_, windowProc, this,
                                   "3D spectrum", error);
    if (!hwnd_) return false;
    lastUpdate_ = std::chrono::steady_clock::now();
    if (!SetTimer(hwnd_, kRefreshTimer, 16, nullptr)) {
        error = "Failed to start the built-in 3D spectrum refresh timer.";
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

void Spectrum3dView::detach() {
    if (wheelSaveAt_) saveOptions();
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    presenter_.reset();
    engine_.reset();
    lastUpdate_ = {};
}

void Spectrum3dView::resize(int width, int height) {
    resizeVisualizerWindow(hwnd_, width, height);
}

void Spectrum3dView::setSampleRate(uint32_t sampleRate) noexcept {
    engine_.setSampleRate(sampleRate);
}

void Spectrum3dView::setShowOverlay(bool show) {
    if (showOverlay_ == show) return;
    showOverlay_ = show;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void Spectrum3dView::updateSamples() {
    ring_.discardOlderThan(builtin::Spectrum3dEngine::kMaxSamples);
    auto left = engine_.inputLeft();
    auto right = engine_.inputRight();
    const size_t count = ring_.popPlanar(left.data(), right.data(), left.size());
    engine_.update(count, boundedFrameSeconds(lastUpdate_));
    presenter_.refresh(hwnd_, lastUpdate_);
}

void Spectrum3dView::drawOverlay(HDC dc, float width, float height) const {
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
    const auto styleName = overlayCaps(trw(style_ == 0 ? Str::PluginNameSpectrum3d
                                                       : Str::PluginNameJoyDivision));
    graphics.DrawString(styleName.c_str(), -1, &title, {18.0f, 14.0f}, &bright);
    const std::wstring status = fromUtf8(std::string(info.colors.name));
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    const bool statusFits = overlayTextWidth(graphics, styleName, title) +
                            overlayTextWidth(graphics, status, smallFont) + 48.0f <= width;
    graphics.DrawString(status.c_str(), -1, &smallFont,
                        {width - 18.0f, statusFits ? 16.0f : 39.0f}, &right, &dim);
    const float footerTop = drawOverlayHint(graphics, smallFont, dim, width, height);
    if (style_ == 0) {
        const std::wstring dragHint = trw(Str::HintDragRotate);
        graphics.DrawString(dragHint.c_str(), -1, &smallFont,
                            {width - 18.0f, footerTop - smallFont.GetHeight(&graphics) - 2.0f},
                            &right, &dim);
    }
    if (!inspiration_.empty()) {
        drawOverlayInspiration(graphics, smallFont, dim, fromUtf8(inspiration_),
                               width, statusFits ? 39.0f : 62.0f);
    }
}

void Spectrum3dView::paint() {
    presenter_.paint(hwnd_, engine_, showOverlay_, [this](HDC dc, float width, float height) {
        drawOverlay(dc, width, height);
    });
}

void Spectrum3dView::notifyOptionsChanged() {
    saveOptions();
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void Spectrum3dView::saveOptions() {
    if (wheelSaveAt_) {
        wheelSaveAt_ = 0;
        KillTimer(hwnd_, kWheelSaveTimer);
    }
    if (optionsChanged_) optionsChanged_(engine_.options(), presenter_.prefersGpu());
}

void Spectrum3dView::endDrag() {
    dragging_ = false;
    if (GetCapture() == hwnd_) ReleaseCapture();
    notifyOptionsChanged();
}

void Spectrum3dView::changePalette(int offset) {
    auto options = engine_.options();
    options.palette = adjacentPalette<builtin::Spectrum3dEngine>(options.palette, offset);
    engine_.setOptions(options);
    notifyOptionsChanged();
}

void Spectrum3dView::showOptionsMenu(POINT point) {
    const auto options = engine_.options();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    PaletteSwatches swatches;
    appendPaletteMenu<builtin::Spectrum3dEngine>(hwnd_, menu, kPaletteCommand, options.palette, swatches);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    if (style_ == 0) {
        if (HMENU presets = CreatePopupMenu()) {
            for (size_t index = 0; index < std::size(kViewPresets); ++index) {
                const auto& preset = kViewPresets[index];
                const bool perspectiveMatches = index != 0 ||
                    options.perspective == Spectrum3dOptions{}.perspective;
                const bool checked = perspectiveMatches && std::abs(options.yaw - preset.yaw) < 0.5f &&
                                     std::abs(options.pitch - preset.pitch) < 0.5f;
                AppendMenuW(presets, MF_STRING | (checked ? MF_CHECKED : 0),
                            kViewPresetCommand + static_cast<UINT>(index), trw(preset.label).c_str());
            }
            if (!AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(presets),
                             trw(Str::SpectrumViewPresets).c_str())) DestroyMenu(presets);
        }
        appendAngleMenu(menu, trw(Str::SpectrumMenuRotation).c_str(), kRotationCommand,
                        options.yaw, -180, 30, 12);
        appendAngleMenu(menu, trw(Str::SpectrumMenuPitch).c_str(), kPitchCommand,
                        options.pitch, -90, 15, 13);
        appendValueMenu(menu, trw(Str::SpectrumMenuPerspective).c_str(), kPerspectiveCommand,
                        options.perspective);
    } else {
        appendValueMenu(menu, trw(Str::SpectrumMenuTilt).c_str(), kTiltCommand, options.tilt);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    appendValueMenu(menu, trw(Str::SpectrumMenuDepth).c_str(), kDepthCommand, options.depth);
    appendValueMenu(menu, trw(Str::SpectrumMenuHeight).c_str(), kHeightCommand,
                    options.heightScale);

    appendVisualizerMenuFooter(menu, presenter_);
    const UINT command = trackVisualizerOptions(hwnd_, menu, point);
    if (selectVisualizerMenuFooter(presenter_, command, [this] {
        Spectrum3dOptions defaults;
        defaults.style = style_;
        engine_.setOptions(defaults);
    })) {
        notifyOptionsChanged();
        return;
    }

    auto updated = options;
    const auto applyValue = [command](UINT base, int& destination) {
        if (command < base || command > base + 10) return false;
        destination = static_cast<int>(command - base) * 10;
        return true;
    };
    bool changed = false;
    if (command >= kPaletteCommand &&
        command < kPaletteCommand + builtin::Spectrum3dEngine::kPaletteCount) {
        updated.palette = static_cast<int>(command - kPaletteCommand);
        changed = true;
    } else {
        if (style_ == 0 && command >= kRotationCommand && command < kRotationCommand + 12) {
            updated.yaw = static_cast<float>(-180 + 30 * static_cast<int>(command - kRotationCommand));
            changed = true;
        } else if (style_ == 0 && command >= kPitchCommand && command < kPitchCommand + 13) {
            updated.pitch = static_cast<float>(-90 + 15 * static_cast<int>(command - kPitchCommand));
            changed = true;
        } else if (style_ == 0 && command >= kViewPresetCommand &&
                   command < kViewPresetCommand + std::size(kViewPresets)) {
            const auto& preset = kViewPresets[command - kViewPresetCommand];
            updated.yaw = preset.yaw;
            updated.pitch = preset.pitch;
            if (command == kViewPresetCommand) updated.perspective = Spectrum3dOptions{}.perspective;
            changed = true;
        } else {
            changed = (style_ == 0 && applyValue(kPerspectiveCommand, updated.perspective)) ||
                      (style_ == 1 && applyValue(kTiltCommand, updated.tilt)) ||
                      applyValue(kDepthCommand, updated.depth) ||
                      applyValue(kHeightCommand, updated.heightScale);
        }
    }
    if (changed) {
        engine_.setOptions(updated);
        notifyOptionsChanged();
    }
}

LRESULT CALLBACK Spectrum3dView::windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                            LPARAM lParam) {
    auto* self = reinterpret_cast<Spectrum3dView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<Spectrum3dView*>(create->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->proc(message, wParam, lParam)
                : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT Spectrum3dView::proc(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kRefreshTimer) { updateSamples(); return 0; }
            if (wParam == kWheelSaveTimer) {
                if (wheelSaveAt_ && GetTickCount64() >= wheelSaveAt_) saveOptions();
                return 0;
            }
            break;
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd_);
            if (style_ == 0) {
                dragging_ = true;
                lastDragPoint_ = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                SetCapture(hwnd_);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (dragging_) {
                const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
                auto options = engine_.options();
                options.yaw += static_cast<float>(point.x - lastDragPoint_.x) * kDragDegreesPerPixel;
                options.pitch += static_cast<float>(point.y - lastDragPoint_.y) * kDragDegreesPerPixel;
                lastDragPoint_ = point;
                engine_.setOptions(options);
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_LBUTTONUP:
            if (dragging_) {
                endDrag();
                return 0;
            }
            break;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            if (dragging_) endDrag();
            break;
        case WM_MOUSEWHEEL:
            if (style_ == 0) {
                auto options = engine_.options();
                const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
                if (delta == 0) return 0;
                const int perspective = std::clamp(options.perspective +
                    (delta > 0 ? kWheelPerspectiveStep : -kWheelPerspectiveStep), 0, 100);
                if (perspective == options.perspective) return 0;
                options.perspective = perspective;
                engine_.setOptions(options);
                InvalidateRect(hwnd_, nullptr, FALSE);
                wheelSaveAt_ = GetTickCount64() + kWheelSaveDelayMs;
                if (!SetTimer(hwnd_, kWheelSaveTimer, kWheelSaveDelayMs, nullptr)) saveOptions();
                return 0;
            }
            break;
        case WM_CONTEXTMENU:
            SetFocus(hwnd_);
            showOptionsMenu({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_KEYDOWN:
            if (wParam == L'C' || wParam == VK_SPACE || wParam == VK_RIGHT || wParam == VK_UP) {
                changePalette(1);
                return 0;
            }
            if (wParam == VK_LEFT || wParam == VK_DOWN) {
                changePalette(-1);
                return 0;
            }
            break;
        case WM_NCHITTEST:
            if (isInBorderlessDragStrip(hwnd_, lParam)) return HTTRANSPARENT;
            break;
        case WM_GETDLGCODE: return DLGC_WANTARROWS | DLGC_WANTCHARS;
        case WM_NCDESTROY: {
            if (wheelSaveAt_) saveOptions();
            const HWND destroyed = hwnd_;
            SetWindowLongPtrW(destroyed, GWLP_USERDATA, 0);
            hwnd_ = nullptr;
            return DefWindowProcW(destroyed, message, wParam, lParam);
        }
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

} // namespace vizrack
