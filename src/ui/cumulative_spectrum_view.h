#pragma once

#include "builtin/cumulative_spectrum_engine.h"
#include "platform/reference_track.h"
#include "ui/draw_list_presenter.h"

#include <functional>
#include <future>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>

namespace vizrack {

class StereoFrameRing;

class CumulativeSpectrumView {
public:
    explicit CumulativeSpectrumView(StereoFrameRing& ring);
    ~CumulativeSpectrumView();
    void configure(bool gpu, std::function<void(bool)> changed);
    bool attach(HINSTANCE instance, HWND parent, std::string& error);
    void detach();
    void resize(int width, int height);
    bool active() const noexcept { return hwnd_ != nullptr; }
    void setShowOverlay(bool show);

private:
    enum class Reference { none, popularMusic, musicNoise, track };

    void updateSamples();
    void paint();
    void drawOverlay(HDC dc, float width, float height) const;
    void drawReadout(HDC dc, const builtin::CumulativeSpectrumEngine::Plot& plot,
                     float width) const;
    void drawBandDetails(HDC dc, const builtin::CumulativeSpectrumEngine::Plot& plot,
                         float width, float height) const;
    void showOptionsMenu(POINT point);
    void importFrequencyResponse(bool withTarget);
    void importReferenceTrack();
    void pollReferenceTrack();
    void selectReference(Reference reference);
    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT proc(UINT message, WPARAM wParam, LPARAM lParam);

    StereoFrameRing& ring_;
    HWND hwnd_{};
    bool showOverlay_{true};
    std::optional<POINT> hoverPoint_;
    std::optional<ULONGLONG> lastBatchAt_;
    std::wstring responseName_;
    std::wstring targetName_;
    std::wstring referenceTrackName_;
    std::wstring pendingTrackName_;
    Reference reference_{Reference::popularMusic};
    builtin::CumulativeSpectrumEngine engine_;
    DrawListPresenter presenter_;
    std::function<void(bool)> rendererChanged_;
    std::vector<float> left_, right_;
    std::future<ReferenceTrackResult> trackResult_;
    std::jthread trackWorker_;
};

} // namespace vizrack
