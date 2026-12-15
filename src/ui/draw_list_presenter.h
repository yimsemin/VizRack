#pragma once

#include "ui/gdi_back_buffer.h"
#include "ui/gdi_draw_list_renderer.h"
#include "ui/gpu_draw_list_renderer.h"

#include <chrono>
#include <functional>

namespace vizrack {

class DrawListPresenter {
public:
    explicit DrawListPresenter(D2D1_PRESENT_OPTIONS options = D2D1_PRESENT_OPTIONS_NONE)
        : options_(options), gpu_(options) {}
    bool available() const noexcept { return cpu_.available(); }
    bool prefersGpu() const noexcept { return preferGpu_; }
    bool usingGpu() const noexcept { return preferGpu_ && !gpuFailed_; }
    void setGpu(bool enabled);
    void reset();
    void appendMenu(HMENU menu) const;
    bool select(UINT command);
    void refresh(HWND window, std::chrono::steady_clock::time_point now);

    using Overlay = std::function<void(HDC, float, float)>;
    template<class Engine>
    void paint(HWND window, Engine& engine, bool showOverlay, const Overlay& overlay) {
        paintFrame(window, 1.0f, showOverlay, overlay,
                   [&](float width, float height, builtin::DrawList& list) {
                       engine.buildFrame(width, height, list);
                   });
    }

    template<class Build>
    void paintFrame(HWND window, float scale, bool showOverlay, const Overlay& overlay, Build build) {
        PAINTSTRUCT paintInfo{};
        HDC target = BeginPaint(window, &paintInfo);
        RECT client{};
        GetClientRect(window, &client);
        if (client.right > 0 && client.bottom > 0) {
            const auto start = std::chrono::steady_clock::now();
            build(client.right / scale, client.bottom / scale, list_);
            present(window, target, client.right, client.bottom, scale, showOverlay, overlay);
            record(std::chrono::steady_clock::now() - start);
        }
        EndPaint(window, &paintInfo);
    }

private:
    void record(std::chrono::steady_clock::duration duration);
    void present(HWND window, HDC target, int width, int height, float scale, bool showOverlay,
                 const Overlay& overlay);

    builtin::DrawList list_;
    GdiDrawListRenderer cpu_;
    GdiBackBuffer backBuffer_;
    D2D1_PRESENT_OPTIONS options_;
    GpuDrawListRenderer gpu_;
    bool preferGpu_{true};
    bool gpuFailed_{false};
    std::chrono::steady_clock::time_point nextFrame_{};
    std::chrono::milliseconds frameInterval_{33};
    int consecutiveFrames_{};
};

} // namespace vizrack
