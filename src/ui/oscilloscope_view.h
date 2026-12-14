#pragma once

#include "builtin/oscilloscope_engine.h"
#include "ui/draw_list_presenter.h"

#include <atomic>
#include <functional>
#include <thread>
#include <string>

#include <windows.h>

namespace vizrack {

class StereoFrameRing;

class OscilloscopeView {
public:
    using OptionsChangedCallback = std::function<void(const OscilloscopeOptions&, bool)>;

    explicit OscilloscopeView(StereoFrameRing& ring);
    ~OscilloscopeView();

    OscilloscopeView(const OscilloscopeView&) = delete;
    OscilloscopeView& operator=(const OscilloscopeView&) = delete;

    void configure(OscilloscopeOptions options, bool gpu, OptionsChangedCallback callback);
    bool attach(HINSTANCE instance, HWND parent, std::string& error);
    void detach();
    void resize(int width, int height);
    void setSampleRate(uint32_t sampleRate) noexcept;
    void setShowOverlay(bool show);
    bool active() const noexcept { return hwnd_ != nullptr; }

private:
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT proc(UINT message, WPARAM wParam, LPARAM lParam);
    void updateSamples();
    void paint();
    void drawOverlay(HDC dc, float width, float height) const;
    void showOptionsMenu(POINT screenPoint);
    bool applyTimer();
    void stopTimer();
    void notifyOptionsChanged();

    StereoFrameRing& ring_;
    HWND hwnd_{};
    builtin::OscilloscopeEngine engine_;
    DrawListPresenter presenter_{D2D1_PRESENT_OPTIONS_IMMEDIATELY};
    OptionsChangedCallback optionsChanged_;
    bool showOverlay_{true};
    std::atomic<bool> framePending_{false};
    std::jthread fastTimer_;
};

} // namespace vizrack
