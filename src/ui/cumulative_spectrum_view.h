#pragma once

#include "builtin/cumulative_spectrum_engine.h"
#include "platform/reference_track.h"
#include "ui/gdi_back_buffer.h"
#include "ui/gdi_draw_list_renderer.h"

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
    bool attach(HINSTANCE instance, HWND parent, std::string& error);
    void detach();
    void resize(int width, int height);
    bool active() const noexcept { return hwnd_ != nullptr; }
    void setShowOverlay(bool show);

private:
    enum class Reference { none, popularMusic, musicNoise, track };

    void updateSamples();
    void paint();
    void drawOverlay(HDC dc, float width) const;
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
    builtin::DrawList drawList_;
    GdiBackBuffer backBuffer_;
    GdiDrawListRenderer renderer_;
    std::vector<float> left_, right_;
    std::future<ReferenceTrackResult> trackResult_;
    std::jthread trackWorker_;
};

} // namespace vizrack
