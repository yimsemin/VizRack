#pragma once

#include "builtin/campfire_engine.h"
#include "ui/draw_list_presenter.h"

#include <chrono>
#include <functional>
#include <string>

#include <windows.h>

namespace vizrack {

class StereoFrameRing;

class CampfireView {
public:
    using OptionsChangedCallback = std::function<void(const CampfireOptions&, bool)>;

    explicit CampfireView(StereoFrameRing& ring);
    ~CampfireView();

    CampfireView(const CampfireView&) = delete;
    CampfireView& operator=(const CampfireView&) = delete;

    void configure(CampfireOptions options, bool gpu, OptionsChangedCallback callback);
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
    void notifyOptionsChanged();
    void showOptionsMenu(POINT screenPoint);

    StereoFrameRing& ring_;
    HWND hwnd_{};
    builtin::CampfireEngine engine_;
    DrawListPresenter presenter_;
    std::chrono::steady_clock::time_point lastUpdate_{};
    OptionsChangedCallback optionsChanged_;
    bool showOverlay_{true};
    bool dragging_{};
    int dragX_{};
    int dragYaw_{};
};

} // namespace vizrack
