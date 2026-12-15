#include "ui/draw_list_presenter.h"

#include "core/i18n.h"

#include <algorithm>

namespace vizrack {
namespace {

constexpr UINT kGpuCommand = 910;
constexpr UINT kCpuCommand = 911;

} // namespace

void DrawListPresenter::reset() {
    gpu_ = GpuDrawListRenderer(options_);
    gpuFailed_ = false;
    backBuffer_.reset();
    nextFrame_ = {};
    frameInterval_ = std::chrono::milliseconds(33);
    consecutiveFrames_ = 0;
}

void DrawListPresenter::setGpu(bool enabled) {
    reset();
    preferGpu_ = enabled;
}

void DrawListPresenter::appendMenu(HMENU menu) const {
    HMENU rendering = CreatePopupMenu();
    if (!rendering) return;
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(rendering, MF_STRING | (usingGpu() ? MF_CHECKED : 0), kGpuCommand,
                trw(gpuFailed_ ? Str::RetryGpu : Str::RenderGpu).c_str());
    AppendMenuW(rendering, MF_STRING | (usingGpu() ? 0 : MF_CHECKED), kCpuCommand,
                trw(gpuFailed_ ? Str::RenderCpuFallback : Str::RenderCpu).c_str());
    if (!AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(rendering), trw(Str::Renderer).c_str())) {
        DestroyMenu(rendering);
    }
}

bool DrawListPresenter::select(UINT command) {
    if (command != kGpuCommand && command != kCpuCommand) return false;
    setGpu(command == kGpuCommand);
    return true;
}

void DrawListPresenter::refresh(HWND window, std::chrono::steady_clock::time_point now) {
    if (now < nextFrame_ || IsIconic(GetAncestor(window, GA_ROOT))) return;
    nextFrame_ = std::max(nextFrame_ + frameInterval_, now + frameInterval_ / 2);
    InvalidateRect(window, nullptr, FALSE);
}

void DrawListPresenter::record(std::chrono::steady_clock::duration duration) {
    // Ignore isolated stalls and require sustained headroom before restoring 30 FPS.
    using namespace std::chrono_literals;
    const bool reduced = frameInterval_ == 66ms;
    const bool adjust = reduced ? duration < 25ms : duration > 33ms;
    consecutiveFrames_ = adjust ? consecutiveFrames_ + 1 : 0;
    if (consecutiveFrames_ >= (reduced ? 30 : 8)) {
        frameInterval_ = reduced ? 33ms : 66ms;
        consecutiveFrames_ = 0;
    }
}

void DrawListPresenter::present(HWND window, HDC target, int width, int height,
                                float scale, bool showOverlay, const Overlay& overlay) {
    const float w = width / scale;
    const float h = height / scale;
    if (usingGpu()) {
        if (gpu_.begin(window, width, height, list_, scale)) {
            HDC dc = showOverlay ? gpu_.beginOverlay() : nullptr;
            if (dc) overlay(dc, w, h);
            if (gpu_.end() && (!showOverlay || dc)) return;
        }
        gpu_ = GpuDrawListRenderer(options_);
        gpuFailed_ = true;
    }
    const bool buffered = backBuffer_.ensure(target, width, height);
    HDC dc = buffered ? backBuffer_.dc() : target;
    cpu_.render(dc, list_, scale);
    if (showOverlay) overlay(dc, w, h);
    if (buffered) backBuffer_.present(target, width, height);
}

} // namespace vizrack
