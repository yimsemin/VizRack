#include "ui/spectrum3d_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "core/utf.h"
#include "ui/borderless_strip.h"
#include "ui/overlay_font.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <string>
#include <utility>

namespace vizrack {
namespace {

constexpr UINT_PTR kRefreshTimer = 0x5350;
constexpr UINT kGpuCommand = 680;
constexpr UINT kCpuCommand = 681;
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

void appendValueMenu(HMENU parent, const wchar_t* label, UINT commandBase, int currentValue) {
    HMENU values = CreatePopupMenu();
    for (int value = 0; value <= 100; value += 10) {
        AppendMenuW(values, MF_STRING | (value == currentValue ? MF_CHECKED : 0),
                    commandBase + static_cast<UINT>(value / 10),
                    std::to_wstring(value).c_str());
    }
    AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(values), label);
}

// Preset menu of angles in degrees: first, first + step, ... first + (count - 1) * step.
void appendAngleMenu(HMENU parent, const wchar_t* label, UINT commandBase, float current,
                     int first, int step, int count) {
    HMENU values = CreatePopupMenu();
    for (int index = 0; index < count; ++index) {
        const int degrees = first + index * step;
        const bool checked = std::abs(current - static_cast<float>(degrees)) < 0.5f;
        AppendMenuW(values, MF_STRING | (checked ? MF_CHECKED : 0),
                    commandBase + static_cast<UINT>(index),
                    (std::to_wstring(degrees) + L"\u00B0").c_str());
    }
    AppendMenuW(parent, MF_POPUP, reinterpret_cast<UINT_PTR>(values), label);
}

float elapsedSeconds(std::chrono::steady_clock::time_point& previous) {
    const auto now = std::chrono::steady_clock::now();
    if (previous.time_since_epoch().count() == 0) {
        previous = now;
        return 1.0f / 60.0f;
    }
    const float elapsed = std::chrono::duration<float>(now - previous).count();
    previous = now;
    return std::clamp(elapsed, 1.0f / 240.0f, 1.0f / 15.0f);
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
    preferGpu_ = gpu;
    options.style = style_;
    engine_.setOptions(options);
    optionsChanged_ = std::move(callback);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool Spectrum3dView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!renderer_.available()) {
        error = "Failed to initialize built-in 3D spectrum graphics.";
        return false;
    }
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = windowClass_;
    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "Failed to register the built-in 3D spectrum window: " +
                formatWindowsError(GetLastError());
        return false;
    }
    RECT client{};
    GetClientRect(parent, &client);
    hwnd_ = CreateWindowExW(0, windowClass_, nullptr,
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
                            0, 0, client.right, client.bottom, parent, nullptr, instance, this);
    if (!hwnd_) {
        error = "Failed to create the built-in 3D spectrum window: " +
                formatWindowsError(GetLastError());
        return false;
    }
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
    gpuRenderer_ = {};
    gpuFailed_ = false;
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    backBuffer_.reset();
    engine_.reset();
    lastUpdate_ = {};
    nextFrame_ = {};
    frameInterval_ = std::chrono::milliseconds(33);
    consecutiveFrames_ = 0;
}

void Spectrum3dView::resize(int width, int height) {
    if (!hwnd_) return;
    SetWindowPos(hwnd_, nullptr, 0, 0, std::max(0, width), std::max(0, height),
                 SWP_NOZORDER | SWP_NOACTIVATE);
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
    engine_.update(count, elapsedSeconds(lastUpdate_));
    // Keep sampling at the original cadence even when painting is throttled.
    if (lastUpdate_ >= nextFrame_ && !IsIconic(GetAncestor(hwnd_, GA_ROOT))) {
        nextFrame_ = std::max(nextFrame_ + frameInterval_, lastUpdate_ + frameInterval_ / 2);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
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
    const std::wstring styleName = fromUtf8(std::string(info.styleName));
    graphics.DrawString(styleName.c_str(), -1, &title, {18.0f, 14.0f}, &bright);
    const std::wstring status = fromUtf8(std::string(info.colors.name));
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    const bool statusFits = overlayTextWidth(graphics, styleName, title) +
                            overlayTextWidth(graphics, status, smallFont) + 48.0f <= width;
    graphics.DrawString(status.c_str(), -1, &smallFont,
                        {width - 18.0f, statusFits ? 16.0f : 39.0f}, &right, &dim);
    const float footerTop = drawOverlayFooter(graphics, smallFont, dim, width, height,
                                              trw(Str::Spectrum3dTagline), trw(Str::HintRightClickOptions));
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

bool Spectrum3dView::paintGpu(int width, int height) {
    if (!gpuRenderer_.begin(hwnd_, width, height, drawList_)) return false;
    HDC overlay = showOverlay_ ? gpuRenderer_.beginOverlay() : nullptr;
    if (overlay) drawOverlay(overlay, static_cast<float>(width), static_cast<float>(height));
    return gpuRenderer_.end() && (!showOverlay_ || overlay);
}

void Spectrum3dView::paint() {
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
    const auto start = std::chrono::steady_clock::now();
    engine_.buildFrame(static_cast<float>(width), static_cast<float>(height), drawList_);
    if (preferGpu_ && !gpuFailed_) {
        gpuFailed_ = !paintGpu(width, height);
        if (gpuFailed_) gpuRenderer_ = {};
    }
    if (!preferGpu_ || gpuFailed_) {
        const bool buffered = backBuffer_.ensure(target, width, height);
        HDC dc = buffered ? backBuffer_.dc() : target;
        renderer_.render(dc, drawList_);
        if (showOverlay_) drawOverlay(dc, static_cast<float>(width), static_cast<float>(height));
        if (buffered) backBuffer_.present(target, width, height);
    }
    EndPaint(hwnd_, &paint);

    // Ignore isolated stalls and require sustained headroom before restoring 30 FPS.
    using namespace std::chrono_literals;
    const auto duration = std::chrono::steady_clock::now() - start;
    const bool reduced = frameInterval_ == 66ms;
    const bool adjust = reduced ? duration < 25ms : duration > 33ms;
    consecutiveFrames_ = adjust ? consecutiveFrames_ + 1 : 0;
    if (consecutiveFrames_ >= (reduced ? 30 : 8)) {
        frameInterval_ = reduced ? 33ms : 66ms;
        consecutiveFrames_ = 0;
    }
}

void Spectrum3dView::notifyOptionsChanged() {
    if (optionsChanged_) optionsChanged_(engine_.options(), preferGpu_);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void Spectrum3dView::endDrag() {
    dragging_ = false;
    if (GetCapture() == hwnd_) ReleaseCapture();
    notifyOptionsChanged();
}

void Spectrum3dView::changePalette(int offset) {
    auto options = engine_.options();
    options.palette = (options.palette + offset + builtin::Spectrum3dEngine::kPaletteCount) %
                      builtin::Spectrum3dEngine::kPaletteCount;
    engine_.setOptions(options);
    notifyOptionsChanged();
}

void Spectrum3dView::showOptionsMenu(POINT point) {
    if (point.x == -1 && point.y == -1) {
        RECT rect{};
        GetWindowRect(hwnd_, &rect);
        point = {rect.left + 24, rect.top + 48};
    }
    const auto options = engine_.options();
    HMENU menu = CreatePopupMenu();
    HMENU palettes = CreatePopupMenu();
    for (int index = 0; index < builtin::Spectrum3dEngine::kPaletteCount; ++index) {
        const std::wstring label =
            fromUtf8(std::string(builtin::Spectrum3dEngine::palette(index).name));
        AppendMenuW(palettes, MF_STRING | (index == options.palette ? MF_CHECKED : 0),
                    kPaletteCommand + index, label.c_str());
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(palettes),
                trw(Str::SpectrumMenuPalette).c_str());
    // Groups are separated by menu separators, not nested menus: palette, then view
    // presets and angle values, then the surface shape.
    if (style_ == 0) {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        for (size_t index = 0; index < std::size(kViewPresets); ++index) {
            const auto& preset = kViewPresets[index];
            const bool checked = std::abs(options.yaw - preset.yaw) < 0.5f &&
                                 std::abs(options.pitch - preset.pitch) < 0.5f;
            AppendMenuW(menu, MF_STRING | (checked ? MF_CHECKED : 0),
                        kViewPresetCommand + static_cast<UINT>(index), trw(preset.label).c_str());
        }
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        appendAngleMenu(menu, trw(Str::SpectrumMenuRotation).c_str(), kRotationCommand,
                        options.yaw, -180, 30, 12);
        appendAngleMenu(menu, trw(Str::SpectrumMenuPitch).c_str(), kPitchCommand,
                        options.pitch, -90, 15, 13);
        appendValueMenu(menu, trw(Str::SpectrumMenuPerspective).c_str(), kPerspectiveCommand,
                        options.perspective);
    } else {
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        appendValueMenu(menu, trw(Str::SpectrumMenuTilt).c_str(), kTiltCommand, options.tilt);
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    appendValueMenu(menu, trw(Str::SpectrumMenuDepth).c_str(), kDepthCommand, options.depth);
    appendValueMenu(menu, trw(Str::SpectrumMenuHeight).c_str(), kHeightCommand,
                    options.heightScale);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    HMENU rendering = CreatePopupMenu();
    const bool usingGpu = preferGpu_ && !gpuFailed_;
    AppendMenuW(rendering, MF_STRING | (usingGpu ? MF_CHECKED : 0), kGpuCommand,
                trw(gpuFailed_ ? Str::SpectrumRetryGpu : Str::SpectrumGpu).c_str());
    AppendMenuW(rendering, MF_STRING | (usingGpu ? 0 : MF_CHECKED), kCpuCommand,
                trw(gpuFailed_ ? Str::SpectrumCpuFallback : Str::SpectrumCpu).c_str());
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(rendering),
                trw(Str::SpectrumRenderer).c_str());

    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                        point.x, point.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    if (command == kGpuCommand || command == kCpuCommand) {
        preferGpu_ = command == kGpuCommand;
        gpuFailed_ = false;
        if (preferGpu_) backBuffer_.reset();
        else gpuRenderer_ = {};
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
                options.perspective += (GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1) *
                                       kWheelPerspectiveStep;
                engine_.setOptions(options);
                notifyOptionsChanged();
                return 0;
            }
            break;
        case WM_CONTEXTMENU:
            SetFocus(hwnd_);
            showOptionsMenu({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_SPACE || wParam == VK_RIGHT || wParam == VK_UP) {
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
            const HWND destroyed = hwnd_;
            SetWindowLongPtrW(destroyed, GWLP_USERDATA, 0);
            hwnd_ = nullptr;
            return DefWindowProcW(destroyed, message, wParam, lParam);
        }
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

} // namespace vizrack
