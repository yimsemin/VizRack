#pragma once

#include "builtin/draw_list.h"
#include "builtin/spectrum3d_engine.h"
#include "ui/gdi_back_buffer.h"
#include "ui/gdi_draw_list_renderer.h"
#include "ui/spectrum_gpu_renderer.h"

#include <chrono>
#include <functional>
#include <string>

#include <windows.h>

namespace vizrack {

class StereoFrameRing;

// One view class backs both built-in cascade plug-ins; `style` (0 = CLASSIC CASCADE,
// 1 = JOY DIVISION) is fixed per instance. CLASSIC CASCADE is an orbit camera: a left drag
// turns the surface, the wheel changes perspective, and the right-click menu offers the same
// values as presets plus a view reset.
class Spectrum3dView {
public:
    using OptionsChangedCallback = std::function<void(const Spectrum3dOptions&, bool)>;

    Spectrum3dView(StereoFrameRing& ring, int style);
    ~Spectrum3dView();

    Spectrum3dView(const Spectrum3dView&) = delete;
    Spectrum3dView& operator=(const Spectrum3dView&) = delete;

    void configure(Spectrum3dOptions options, bool gpu, OptionsChangedCallback callback);
    bool attach(HINSTANCE instance, HWND parent, std::string& error);
    void detach();
    void resize(int width, int height);
    void setSampleRate(uint32_t sampleRate) noexcept;
    void setInspiration(std::string inspiration) { inspiration_ = std::move(inspiration); }
    void setShowOverlay(bool show);
    bool active() const noexcept { return hwnd_ != nullptr; }

private:
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT proc(UINT message, WPARAM wParam, LPARAM lParam);
    void updateSamples();
    void paint();
    bool paintGpu(int width, int height);
    void drawOverlay(HDC dc, float width, float height) const;
    void changePalette(int offset);
    void notifyOptionsChanged();
    void showOptionsMenu(POINT screenPoint);
    void endDrag();

    StereoFrameRing& ring_;
    int style_;
    std::string inspiration_;
    const wchar_t* windowClass_;
    HWND hwnd_{};
    builtin::Spectrum3dEngine engine_;
    builtin::DrawList drawList_;
    GdiDrawListRenderer renderer_;
    GdiBackBuffer backBuffer_;
    SpectrumGpuRenderer gpuRenderer_;
    bool preferGpu_{true};
    bool gpuFailed_{false};
    std::chrono::steady_clock::time_point lastUpdate_{};
    std::chrono::steady_clock::time_point nextFrame_{};
    std::chrono::milliseconds frameInterval_{33};
    int consecutiveFrames_{};
    OptionsChangedCallback optionsChanged_;
    bool showOverlay_{true};
    bool dragging_{false};
    POINT lastDragPoint_{};
};

} // namespace vizrack
