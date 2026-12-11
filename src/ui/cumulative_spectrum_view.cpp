#include "ui/cumulative_spectrum_view.h"

#include "core/audio_ring.h"
#include "core/i18n.h"
#include "core/utf.h"
#include "ui/borderless_strip.h"
#include "ui/overlay_font.h"

#include <windowsx.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <span>
#include <utility>

namespace vizrack {
namespace {

constexpr wchar_t kWindowClass[] = L"VizRack.CumulativeSpectrum";
constexpr UINT_PTR kRefreshTimer = 0x4353;
constexpr UINT kPauseCommand = 960;
constexpr UINT kResetCommand = 961;
constexpr UINT kReferenceBase = 962;
constexpr UINT kReferenceSourceBase = 966;
constexpr UINT kGuideBase = 970;
constexpr UINT kGuideSourceBase = 980;
constexpr UINT kShowLiveCommand = 984;
constexpr UINT kLoadDeviationCommand = 985;
constexpr UINT kLoadMeasurementCommand = 986;
constexpr UINT kClearResponseCommand = 987;
constexpr UINT kLoadTrackCommand = 988;
constexpr UINT kCancelTrackCommand = 989;
constexpr ULONGLONG kInputTimeoutMs = 300;
constexpr std::streamoff kMaxResponseBytes = 2 * 1024 * 1024;

struct Source {
    Str name;
    Str choice;
    const wchar_t* url;
};

constexpr std::array kReferences{
    Source{Str::CumulativeSpectrumNoReference, Str::CumulativeSpectrumNoReference, nullptr},
    Source{Str::CumulativeSpectrumPopularMusic, Str::CumulativeSpectrumPopularMusicChoice,
           L"https://www.speech.kth.se/publications/pdfs/elowsson_a.pdf#page=40"},
    Source{Str::CumulativeSpectrumMusicNoise, Str::CumulativeSpectrumMusicNoiseChoice,
           L"https://aes.org/standards/AES75/"},
};
constexpr std::array kSourceLabels{
    Str::CumulativeSpectrumScale, Str::CumulativeSpectrumPopularMusicSource,
    Str::CumulativeSpectrumMusicNoiseSource,
};
constexpr std::array kGuides{
    Source{Str::CumulativeSpectrumGuideNone, Str::CumulativeSpectrumGuideNone, nullptr},
    Source{Str::CumulativeSpectrumGuideHarley, Str::CumulativeSpectrumGuideHarleyChoice,
           L"https://www.crutchfield.com/learn/homeaudio/introguideexcerpt.html"},
    Source{Str::CumulativeSpectrumGuideStereophile, Str::CumulativeSpectrumGuideStereophileChoice,
           L"https://www.stereophile.com/content/sounds-audio-glossary"},
};
constexpr std::array kRegionNames{
    Str::CumulativeSpectrumRegionBass, Str::CumulativeSpectrumRegionLowMid,
    Str::CumulativeSpectrumRegionMid, Str::CumulativeSpectrumRegionUpperMid,
    Str::CumulativeSpectrumRegionTreble, Str::CumulativeSpectrumRegionDeepBass,
    Str::CumulativeSpectrumRegionMidBass, Str::CumulativeSpectrumRegionUpperBass,
    Str::CumulativeSpectrumRegionLowerTreble, Str::CumulativeSpectrumRegionMiddleTreble,
    Str::CumulativeSpectrumRegionUpperTreble, Str::CumulativeSpectrumRegionTopOctave,
};

std::wstring menuName(Str string) {
    auto name = trw(string);
    for (size_t position = 0; (position = name.find(L'&', position)) != std::wstring::npos; position += 2) {
        name.insert(position, 1, L'&');
    }
    return name;
}

void appendSourceGroup(HMENU menu, Str name, std::span<const Source> sources,
                       UINT selectBase, UINT sourceBase, UINT active) {
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, trw(name).c_str());
    for (UINT i = 1; i < sources.size(); ++i) {
        HMENU submenu = CreatePopupMenu();
        if (!submenu) continue;
        const auto label = menuName(sources[i].name);
        const UINT checked = i == active ? MF_CHECKED : 0;
        AppendMenuW(submenu, MF_STRING | checked, selectBase + i, menuName(sources[i].choice).c_str());
        AppendMenuW(submenu, MF_STRING, sourceBase + i, trw(Str::CumulativeSpectrumOpenSource).c_str());
        if (!AppendMenuW(menu, MF_POPUP | checked, reinterpret_cast<UINT_PTR>(submenu), label.c_str())) {
            DestroyMenu(submenu);
        }
    }
    AppendMenuW(menu, MF_STRING | (active == 0 ? MF_CHECKED : 0),
                selectBase, menuName(sources.front().choice).c_str());
}

std::filesystem::path pickFile(HWND owner, Str prompt, Str filterLabel, const wchar_t* extensions) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(dialog.GetAddressOf())))) return {};
    const auto title = trw(prompt);
    const auto filter = trw(filterLabel);
    const COMDLG_FILTERSPEC filters[] = {{filter.c_str(), extensions}};
    dialog->SetTitle(title.c_str());
    dialog->SetFileTypes(static_cast<UINT>(std::size(filters)), filters);
    FILEOPENDIALOGOPTIONS options{};
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_DONTADDTORECENT);
    if (FAILED(dialog->Show(owner))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (FAILED(dialog->GetResult(item.GetAddressOf()))) return {};
    PWSTR raw = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw))) return {};
    const std::filesystem::path path(raw);
    CoTaskMemFree(raw);
    return path;
}

std::filesystem::path pickFrequencyResponse(HWND owner, Str prompt) {
    return pickFile(owner, prompt, Str::CumulativeSpectrumFrFilter, L"*.txt;*.csv;*.tsv");
}

std::vector<builtin::FrequencyResponsePoint> readFrequencyResponse(
    const std::filesystem::path& path, builtin::FrequencyResponseColumn column) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = input.tellg();
    if (size <= 0 || size > kMaxResponseBytes) return {};
    std::string text(static_cast<size_t>(size), '\0');
    if (!input.seekg(0) || !input.read(text.data(), size)) return {};
    return builtin::parseFrequencyResponse(text, column);
}

} // namespace

CumulativeSpectrumView::CumulativeSpectrumView(StereoFrameRing& ring) : ring_(ring) {}

CumulativeSpectrumView::~CumulativeSpectrumView() {
    detach();
}

bool CumulativeSpectrumView::attach(HINSTANCE instance, HWND parent, std::string& error) {
    if (active()) return true;
    if (!renderer_.available()) {
        error = "Failed to initialize built-in cumulative spectrum graphics.";
        return false;
    }
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error = "Failed to register the built-in cumulative spectrum window: " +
                formatWindowsError(GetLastError());
        return false;
    }
    left_.resize(ring_.capacity());
    right_.resize(ring_.capacity());
    RECT client{};
    GetClientRect(parent, &client);
    hwnd_ = CreateWindowExW(0, kWindowClass, nullptr,
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS,
                            0, 0, client.right, client.bottom, parent, nullptr, instance, this);
    if (!hwnd_) {
        error = "Failed to create the built-in cumulative spectrum window: " +
                formatWindowsError(GetLastError());
        return false;
    }
    ring_.discardOlderThan(0);
    if (!SetTimer(hwnd_, kRefreshTimer, 50, nullptr)) {
        error = "Failed to start the built-in cumulative spectrum refresh timer.";
        detach();
        return false;
    }
    return true;
}

void CumulativeSpectrumView::detach() {
    if (trackWorker_.joinable()) {
        trackWorker_.request_stop();
        trackWorker_.join();
        trackResult_ = {};
        pendingTrackName_.clear();
    }
    if (hwnd_) {
        KillTimer(hwnd_, kRefreshTimer);
        DestroyWindow(hwnd_);
    }
    backBuffer_.reset();
    engine_.reset();
    hoverPoint_.reset();
    lastBatchAt_.reset();
}

void CumulativeSpectrumView::resize(int width, int height) {
    if (!hwnd_) return;
    SetWindowPos(hwnd_, nullptr, 0, 0, std::max(0, width), std::max(0, height),
                 SWP_NOZORDER | SWP_NOACTIVATE);
}

void CumulativeSpectrumView::setShowOverlay(bool show) {
    if (showOverlay_ == show) return;
    showOverlay_ = show;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void CumulativeSpectrumView::updateSamples() {
    if (engine_.paused()) {
        ring_.discardOlderThan(0);
        return;
    }
    const auto batch = ring_.popLatestPlanar(left_.data(), right_.data(), left_.size());
    const auto now = GetTickCount64();
    const bool hadLiveData = engine_.hasLiveData();
    if (batch.count == 0) {
        if (lastBatchAt_ && now - *lastBatchAt_ >= kInputTimeoutMs) {
            lastBatchAt_.reset();
            engine_.endInputSegment();
            if (engine_.showLive() && hadLiveData) InvalidateRect(hwnd_, nullptr, FALSE);
        }
        return;
    }
    lastBatchAt_ = now;
    const double previousSeconds = engine_.seconds();
    engine_.ingest(std::span(left_).first(batch.count), std::span(right_).first(batch.count),
                   batch.sampleRate, batch.discontinuous);
    if (engine_.seconds() != previousSeconds ||
        (engine_.showLive() && engine_.hasLiveData() != hadLiveData)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void CumulativeSpectrumView::drawOverlay(HDC dc, float width) const {
    Gdiplus::Graphics graphics(dc);
    scaleOverlay(graphics, overlayScale(hwnd_));
    Gdiplus::Font title = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    Gdiplus::SolidBrush bright(Gdiplus::Color(255, 231, 241, 248));
    Gdiplus::SolidBrush dim(Gdiplus::Color(255, 164, 186, 202));
    const auto name = overlayCaps(trw(Str::PluginNameCumulativeSpectrum));
    graphics.DrawString(name.c_str(), -1, &title, {12.0f, 11.0f}, &bright);
    const auto hint = trw(Str::HintRightClickOptions);
    if (overlayTextWidth(graphics, name, title) + overlayTextWidth(graphics, hint, smallFont) + 48.0f <= width) {
        Gdiplus::StringFormat right;
        right.SetAlignment(Gdiplus::StringAlignmentFar);
        graphics.DrawString(hint.c_str(), -1, &smallFont,
                            {width - 12.0f, 14.0f}, &right, &dim);
    }
}

void CumulativeSpectrumView::drawReadout(
    HDC dc, const builtin::CumulativeSpectrumEngine::Plot& plot, float width) const {
    using Engine = builtin::CumulativeSpectrumEngine;
    Gdiplus::Graphics graphics(dc);
    scaleOverlay(graphics, overlayScale(hwnd_));
    Gdiplus::Font title = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    Gdiplus::SolidBrush text(Gdiplus::Color(255, 211, 230, 240));
    Gdiplus::SolidBrush muted(Gdiplus::Color(255, 164, 186, 202));
    const auto seconds = static_cast<uint64_t>(engine_.seconds() + 1e-9);
    const auto elapsed = std::format(L"{:02}:{:02}:{:02}", seconds / 3600,
                                     seconds / 60 % 60, seconds % 60);
    const auto time = std::vformat(trw(Str::CumulativeSpectrumTime), std::make_wformat_args(elapsed));
    graphics.DrawString(time.c_str(), -1, &title, {12.0f, 36.0f}, &text);

    const auto status = trw(engine_.paused() ? Str::CumulativeSpectrumPaused
                            : engine_.hasData() ? Str::CumulativeSpectrumRunning
                                                : Str::CumulativeSpectrumWaiting);
    Gdiplus::StringFormat right;
    right.SetAlignment(Gdiplus::StringAlignmentFar);
    const float lineHeight = smallFont.GetHeight(&graphics) + 2.0f;
    const float statusWidth = overlayTextWidth(graphics, status, smallFont);
    const bool statusFits = overlayTextWidth(graphics, time, title) + statusWidth + 36.0f <= width;
    graphics.DrawString(status.c_str(), -1, &smallFont,
                        {width - 12.0f, statusFits ? 38.0f : 60.0f}, &right, &muted);
    if (!plot.visible) return;

    const size_t levelStep = plot.levelY[1] - plot.levelY[0] >= lineHeight ? 1 : 2;
    for (size_t i = 0; i < plot.levelY.size(); i += levelStep) {
        const int db = Engine::kLevelTicks[i];
        const auto level = std::vformat(trw(Str::CumulativeSpectrumDecibels),
                                        std::make_wformat_args(db));
        graphics.DrawString(level.c_str(), -1, &smallFont,
                            {plot.left - 3.0f, plot.levelY[i] - lineHeight / 2.0f},
                            &right, &muted);
    }
    Gdiplus::StringFormat center;
    center.SetAlignment(Gdiplus::StringAlignmentCenter);
    const auto frequencyLabel = [](int hz) {
        const auto value = hz < 1000 ? std::to_wstring(hz) : std::format(L"{:.3g}", hz / 1000.0);
        return std::vformat(trw(hz < 1000 ? Str::CumulativeSpectrumHertz : Str::CumulativeSpectrumKilohertz),
                            std::make_wformat_args(value));
    };
    const auto lastLabel = frequencyLabel(Engine::kFrequencyTicks.back());
    const float lastLabelRight = width - 5.0f;
    const float lastLabelLeft = lastLabelRight - overlayTextWidth(graphics, lastLabel, smallFont);
    const float frequencyY = plot.bottom + 4.0f;
    float previousRight = 0.0f;
    for (size_t i = 0; i + 1 < plot.frequencyX.size(); ++i) {
        const auto frequency = frequencyLabel(Engine::kFrequencyTicks[i]);
        const float x = plot.frequencyX[i];
        const float halfWidth = overlayTextWidth(graphics, frequency, smallFont) / 2.0f;
        if (x - halfWidth < previousRight || x + halfWidth + 6.0f > lastLabelLeft) continue;
        graphics.DrawString(frequency.c_str(), -1, &smallFont, {x, frequencyY}, &center, &muted);
        previousRight = x + halfWidth + 6.0f;
    }
    graphics.DrawString(lastLabel.c_str(), -1, &smallFont,
                        {lastLabelRight, frequencyY}, &right, &muted);
    const auto regions = Engine::frequencyRegions(engine_.regionGuide());
    const auto regionCenter = [&](size_t index) {
        return (plot.xForHz(regions[index].lowHz) + plot.xForHz(regions[index].highHz)) * 0.5f;
    };
    for (size_t i = 0; i < regions.size(); ++i) {
        const auto& region = regions[i];
        const auto name = trw(kRegionNames[static_cast<size_t>(region.name)]);
        const float midpoint = regionCenter(i);
        const float left = i > 0 ? (regionCenter(i - 1) + midpoint) * 0.5f : plot.left;
        const float rightEdge = i + 1 < regions.size()
                                    ? (regionCenter(i + 1) + midpoint) * 0.5f : plot.right;
        const float halfWidth = std::min(midpoint - left, rightEdge - midpoint);
        if (overlayTextWidth(graphics, name, smallFont) > 2.0f * halfWidth) continue;
        graphics.DrawString(name.c_str(), -1, &smallFont,
                            {midpoint, plot.bottom + 26.0f}, &center, &text);
    }
    const bool loadingTrack = trackResult_.valid() && !trackWorker_.get_stop_token().stop_requested();
    std::wstring source;
    if (loadingTrack) {
        source = std::vformat(trw(Str::CumulativeSpectrumTrackLoading), std::make_wformat_args(pendingTrackName_));
    } else if (reference_ == Reference::track) {
        source = std::vformat(trw(Str::CumulativeSpectrumTrackSource), std::make_wformat_args(referenceTrackName_));
    } else {
        source = trw(kSourceLabels[static_cast<size_t>(reference_)]);
    }
    Gdiplus::StringFormat label;
    label.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
    label.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    Gdiplus::SolidBrush amber(Gdiplus::Color(255, 255, 199, 133));
    const auto scaleLabel = trw(Str::CumulativeSpectrumShareScale);
    const float scaleWidth = overlayTextWidth(graphics, scaleLabel, smallFont);
    const bool showScale = !loadingTrack && reference_ != Reference::none && statusFits &&
                           overlayTextWidth(graphics, source, smallFont) + scaleWidth + 36.0f <= width;
    const float reservedWidth = !statusFits ? statusWidth : showScale ? scaleWidth : 0.0f;
    const float sourceWidth = width - 36.0f - reservedWidth;
    if (sourceWidth > 0.0f) {
        graphics.DrawString(source.c_str(), -1, &smallFont, {12.0f, 60.0f, sourceWidth, lineHeight},
                            &label, loadingTrack || reference_ == Reference::none ? &muted : &amber);
    }
    if (showScale) {
        graphics.DrawString(scaleLabel.c_str(), -1, &smallFont,
                            {width - 12.0f, 60.0f}, &right, &muted);
    }
    float predictionX = 12.0f;
    const float legendY = plot.top - lineHeight - 4.0f;
    if (engine_.showLive()) {
        const auto liveLabel = trw(Str::CumulativeSpectrumLive);
        const Gdiplus::SolidBrush live(Gdiplus::Color(0xFF000000u | Engine::kLiveColor.rgb));
        graphics.DrawString(liveLabel.c_str(), -1, &smallFont, {12.0f, legendY}, &live);
        predictionX += overlayTextWidth(graphics, liveLabel, smallFont) + 12.0f;
    }
    if (engine_.hasFrequencyResponse()) {
        const auto predictionLabel = targetName_.empty()
            ? std::vformat(trw(Str::CumulativeSpectrumFrLegend), std::make_wformat_args(responseName_))
            : std::vformat(trw(Str::CumulativeSpectrumFrLegendTarget),
                           std::make_wformat_args(responseName_, targetName_));
        const Gdiplus::SolidBrush prediction(Gdiplus::Color(0xFF000000u | Engine::kPredictionColor.rgb));
        graphics.DrawString(predictionLabel.c_str(), -1, &smallFont,
                            {predictionX, legendY, width - predictionX - 12.0f, lineHeight},
                            &label, &prediction);
    }
}

void CumulativeSpectrumView::drawBandDetails(
    HDC dc, const builtin::CumulativeSpectrumEngine::Plot& plot, float width, float height) const {
    using Engine = builtin::CumulativeSpectrumEngine;
    if (!hoverPoint_) return;
    const float scale = overlayScale(hwnd_);
    const float cursorX = static_cast<float>(hoverPoint_->x) / scale;
    const float cursorY = static_cast<float>(hoverPoint_->y) / scale;
    const auto selected = plot.bandAt(cursorX, cursorY);
    if (!selected) return;

    const size_t band = *selected;
    const auto* region = plot.regionAt(cursorX, engine_.regionGuide());
    const double low = Engine::bandEdgeHz(band);
    const double high = Engine::bandEdgeHz(band + 1);
    const auto range = std::vformat(trw(Str::CumulativeSpectrumBandRange),
                                   std::make_wformat_args(low, high));
    const auto audio = plot.audioDb[band];
    const auto reference = plot.referenceDb[band];
    const auto predicted = plot.predictedDb[band];
    const auto formatLevel = [](Str label, double value) {
        return std::vformat(trw(label), std::make_wformat_args(value));
    };
    const auto audioLabel = audio ? formatLevel(Str::CumulativeSpectrumBandAudio, *audio)
                                  : trw(Str::CumulativeSpectrumBandUnavailable);
    Gdiplus::Graphics graphics(dc);
    scaleOverlay(graphics, scale);
    Gdiplus::Font title = overlayTitleFont();
    Gdiplus::Font smallFont = overlaySmallFont();
    const float rowHeight = smallFont.GetHeight(&graphics) + 2.0f;
    const float audioY = title.GetHeight(&graphics) + 7.0f;
    const float predictionY = audioY + rowHeight * (audio && reference ? 3.0f : reference ? 2.0f : 1.0f);
    const float regionY = predictionY + (predicted ? rowHeight : 0.0f);
    const float boxWidth = std::min(region ? 310.0f : 255.0f, width - 16.0f);
    const float boxHeight = regionY + (region ? rowHeight : 0.0f) + 5.0f;
    const float x = (cursorX + 12.0f + boxWidth <= width - 8.0f)
                        ? cursorX + 12.0f : std::max(8.0f, cursorX - boxWidth - 12.0f);
    const float y = std::clamp(cursorY - boxHeight - 10.0f, 8.0f, height - boxHeight - 8.0f);

    const float bandWidth = (plot.right - plot.left) / static_cast<float>(Engine::kBandCount);
    const float bandLeft = plot.left + static_cast<float>(band) * bandWidth;
    Gdiplus::SolidBrush highlight(Gdiplus::Color(28, 202, 242, 237));
    graphics.FillRectangle(&highlight, bandLeft, plot.top, bandWidth, plot.bottom - plot.top);
    Gdiplus::SolidBrush background(Gdiplus::Color(250, 16, 27, 39));
    Gdiplus::Pen border(Gdiplus::Color(255, 83, 113, 131));
    graphics.FillRectangle(&background, x, y, boxWidth, boxHeight);
    graphics.DrawRectangle(&border, x, y, boxWidth, boxHeight);
    Gdiplus::SolidBrush light(Gdiplus::Color(255, 231, 241, 248));
    Gdiplus::SolidBrush amber(Gdiplus::Color(255, 255, 199, 133));
    graphics.DrawString(range.c_str(), -1, &title, {x + 9.0f, y + 5.0f}, &light);
    graphics.DrawString(audioLabel.c_str(), -1, &smallFont, {x + 9.0f, y + audioY}, &light);
    if (reference) {
        const auto label = formatLevel(Str::CumulativeSpectrumBandReference, *reference);
        graphics.DrawString(label.c_str(), -1, &smallFont,
                            {x + 9.0f, y + audioY + rowHeight}, &amber);
    }
    if (audio && reference) {
        const auto difference = formatLevel(Str::CumulativeSpectrumBandDifference, *audio - *reference);
        graphics.DrawString(difference.c_str(), -1, &smallFont,
                            {x + 9.0f, y + audioY + 2.0f * rowHeight}, &light);
    }
    if (predicted && audio) {
        const double difference = *predicted - *audio;
        const auto label = std::vformat(trw(Str::CumulativeSpectrumFrBand),
                                       std::make_wformat_args(*predicted, difference));
        const Gdiplus::SolidBrush prediction(Gdiplus::Color(0xFF000000u | Engine::kPredictionColor.rgb));
        graphics.DrawString(label.c_str(), -1, &smallFont, {x + 9.0f, y + predictionY}, &prediction);
    }
    if (region) {
        const auto name = trw(kRegionNames[static_cast<size_t>(region->name)]);
        const int lowHz = region->lowHz;
        const int highHz = region->highHz;
        const auto label = std::vformat(trw(Str::CumulativeSpectrumRegionRange),
                                        std::make_wformat_args(name, lowHz, highHz));
        Gdiplus::StringFormat fit;
        fit.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        fit.SetTrimming(Gdiplus::StringTrimmingEllipsisWord);
        graphics.DrawString(label.c_str(), -1, &smallFont,
                            {x + 9.0f, y + regionY, boxWidth - 18.0f, rowHeight}, &fit, &light);
    }
}

void CumulativeSpectrumView::paint() {
    PAINTSTRUCT paint{};
    HDC target = BeginPaint(hwnd_, &paint);
    RECT client{};
    GetClientRect(hwnd_, &client);
    const int width = client.right;
    const int height = client.bottom;
    if (width > 0 && height > 0) {
        const bool buffered = backBuffer_.ensure(target, width, height);
        HDC dc = buffered ? backBuffer_.dc() : target;
        const float scale = overlayScale(hwnd_);
        const float logicalWidth = static_cast<float>(width) / scale;
        const float logicalHeight = static_cast<float>(height) / scale;
        const auto plot = engine_.buildFrame(logicalWidth, logicalHeight, drawList_);
        renderer_.render(dc, drawList_, scale);
        drawReadout(dc, plot, logicalWidth);
        if (showOverlay_) drawOverlay(dc, logicalWidth);
        drawBandDetails(dc, plot, logicalWidth, logicalHeight);
        if (buffered) backBuffer_.present(target, width, height);
    }
    EndPaint(hwnd_, &paint);
}

void CumulativeSpectrumView::selectReference(Reference reference) {
    trackWorker_.request_stop();
    switch (reference) {
        case Reference::none:
            engine_.setReference({});
            break;
        case Reference::popularMusic:
            engine_.setReference(builtin::CumulativeSpectrumEngine::popularMusicReference());
            break;
        case Reference::musicNoise:
            engine_.setReference(builtin::CumulativeSpectrumEngine::musicNoiseReference());
            break;
        case Reference::track:
            return;
    }
    reference_ = reference;
    referenceTrackName_.clear();
}

void CumulativeSpectrumView::importReferenceTrack() {
    if (trackWorker_.joinable()) return;
    const auto path = pickFile(GetAncestor(hwnd_, GA_ROOT), Str::CumulativeSpectrumTrackPick,
                               Str::CumulativeSpectrumTrackFilter, L"*.wav;*.mp3;*.flac;*.m4a;*.aac;*.wma");
    if (!hwnd_ || path.empty()) return;
    try {
        pendingTrackName_ = path.filename().wstring();
        std::packaged_task<ReferenceTrackResult(std::stop_token)> task(
            [path](std::stop_token stop) { return analyzeReferenceTrack(path, stop); });
        auto result = task.get_future();
        trackWorker_ = std::jthread(std::move(task));
        trackResult_ = std::move(result);
    } catch (const std::exception&) {
        MessageBoxW(GetAncestor(hwnd_, GA_ROOT), trw(Str::CumulativeSpectrumTrackFailed).c_str(),
                    trw(Str::CumulativeSpectrumTrackPick).c_str(), MB_OK);
    }
}

void CumulativeSpectrumView::pollReferenceTrack() {
    if (!trackResult_.valid() || trackResult_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    const bool cancelled = trackWorker_.get_stop_token().stop_requested();
    trackWorker_.join();
    ReferenceTrackResult result;
    try {
        result = trackResult_.get();
    } catch (const std::exception&) {
        // Decode and allocation failures use the same user-facing error.
    }
    auto name = std::exchange(pendingTrackName_, {});
    InvalidateRect(hwnd_, nullptr, FALSE);
    if (cancelled || result.status == ReferenceTrackStatus::cancelled) return;
    if (result.status == ReferenceTrackStatus::loaded) {
        engine_.setReference(result.powers);
        referenceTrackName_ = std::move(name);
        reference_ = Reference::track;
        return;
    }
    const auto message = result.status == ReferenceTrackStatus::unavailable ? Str::CumulativeSpectrumTrackUnavailable
                       : result.status == ReferenceTrackStatus::noSpectrum ? Str::CumulativeSpectrumTrackNoAudio
                                                                           : Str::CumulativeSpectrumTrackFailed;
    MessageBoxW(GetAncestor(hwnd_, GA_ROOT), trw(message).c_str(), trw(Str::CumulativeSpectrumTrackPick).c_str(), MB_OK);
}

void CumulativeSpectrumView::importFrequencyResponse(bool withTarget) {
    using builtin::FrequencyResponseColumn;
    const HWND owner = GetAncestor(hwnd_, GA_ROOT);
    const auto responsePath = pickFrequencyResponse(
        owner, withTarget ? Str::CumulativeSpectrumFrPickMeasurement : Str::CumulativeSpectrumFrPickDeviation);
    if (!hwnd_ || responsePath.empty()) return;
    const auto response = readFrequencyResponse(
        responsePath, withTarget ? FrequencyResponseColumn::measurement : FrequencyResponseColumn::deviation);
    const auto showError = [&](Str error) {
        MessageBoxW(owner, trw(error).c_str(), trw(Str::CumulativeSpectrumFrMenu).c_str(), MB_OK);
    };
    if (response.empty()) {
        showError(withTarget ? Str::CumulativeSpectrumFrInvalidCurve : Str::CumulativeSpectrumFrInvalidDeviation);
        return;
    }
    std::filesystem::path targetPath;
    std::vector<builtin::FrequencyResponsePoint> target;
    if (withTarget) {
        targetPath = pickFrequencyResponse(owner, Str::CumulativeSpectrumFrPickTarget);
        if (!hwnd_ || targetPath.empty()) return;
        target = readFrequencyResponse(targetPath, FrequencyResponseColumn::target);
        if (target.empty()) {
            showError(Str::CumulativeSpectrumFrInvalidCurve);
            return;
        }
    }
    if (!engine_.setFrequencyResponse(response, target)) {
        showError(Str::CumulativeSpectrumFrRange);
        return;
    }
    responseName_ = responsePath.stem().wstring();
    targetName_ = targetPath.stem().wstring();
}

void CumulativeSpectrumView::showOptionsMenu(POINT point) {
    if (point.x == -1 && point.y == -1) {
        RECT rect{};
        GetWindowRect(hwnd_, &rect);
        point = {rect.left + 24, rect.top + 48};
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kPauseCommand,
                trw(engine_.paused() ? Str::CumulativeSpectrumResume : Str::CumulativeSpectrumPause).c_str());
    AppendMenuW(menu, MF_STRING, kResetCommand, trw(Str::CumulativeSpectrumReset).c_str());
    AppendMenuW(menu, MF_STRING | (engine_.showLive() ? MF_CHECKED : MF_UNCHECKED),
                kShowLiveCommand, trw(Str::CumulativeSpectrumShowLive).c_str());
    if (HMENU frMenu = CreatePopupMenu()) {
        AppendMenuW(frMenu, MF_STRING, kLoadDeviationCommand, trw(Str::CumulativeSpectrumFrLoadDeviation).c_str());
        AppendMenuW(frMenu, MF_STRING, kLoadMeasurementCommand, trw(Str::CumulativeSpectrumFrLoadMeasurement).c_str());
        AppendMenuW(frMenu, MF_STRING | (engine_.hasFrequencyResponse() ? MF_ENABLED : MF_GRAYED),
                    kClearResponseCommand, trw(Str::CumulativeSpectrumFrClear).c_str());
        if (!AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(frMenu),
                         trw(Str::CumulativeSpectrumFrMenu).c_str())) DestroyMenu(frMenu);
    }
    appendSourceGroup(menu, Str::CumulativeSpectrumReferenceMenu, kReferences,
                      kReferenceBase, kReferenceSourceBase, static_cast<UINT>(reference_));
    if (trackWorker_.joinable() && !trackWorker_.get_stop_token().stop_requested()) {
        AppendMenuW(menu, MF_STRING, kCancelTrackCommand, trw(Str::CumulativeSpectrumTrackCancel).c_str());
    } else {
        const UINT trackFlags = (reference_ == Reference::track ? MF_CHECKED : 0u) |
                                (trackWorker_.joinable() ? MF_GRAYED : 0u);
        AppendMenuW(menu, MF_STRING | trackFlags, kLoadTrackCommand, trw(Str::CumulativeSpectrumTrackLoad).c_str());
    }
    appendSourceGroup(menu, Str::CumulativeSpectrumGuideMenu, kGuides,
                      kGuideBase, kGuideSourceBase, static_cast<UINT>(engine_.regionGuide()));
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y,
                                        0, hwnd_, nullptr);
    DestroyMenu(menu);
    if (!hwnd_) return;
    if (command == kPauseCommand) {
        updateSamples();
        engine_.setPaused(!engine_.paused());
    } else if (command == kResetCommand) {
        ring_.discardOlderThan(0);
        engine_.reset();
        lastBatchAt_.reset();
    } else if (command == kShowLiveCommand) {
        engine_.setShowLive(!engine_.showLive());
    } else if (command == kLoadDeviationCommand || command == kLoadMeasurementCommand) {
        importFrequencyResponse(command == kLoadMeasurementCommand);
    } else if (command == kClearResponseCommand) {
        engine_.clearFrequencyResponse();
        responseName_.clear();
        targetName_.clear();
    } else if (command >= kReferenceBase && command < kReferenceBase + kReferences.size()) {
        selectReference(static_cast<Reference>(command - kReferenceBase));
    } else if (command == kLoadTrackCommand) {
        importReferenceTrack();
    } else if (command == kCancelTrackCommand) {
        trackWorker_.request_stop();
    } else if (command > kReferenceSourceBase && command < kReferenceSourceBase + kReferences.size()) {
        ShellExecuteW(hwnd_, L"open", kReferences[command - kReferenceSourceBase].url,
                      nullptr, nullptr, SW_SHOWNORMAL);
    } else if (command >= kGuideBase && command < kGuideBase + kGuides.size()) {
        engine_.setRegionGuide(static_cast<builtin::SpectrumRegionGuide>(command - kGuideBase));
    } else if (command > kGuideSourceBase && command < kGuideSourceBase + kGuides.size()) {
        ShellExecuteW(hwnd_, L"open", kGuides[command - kGuideSourceBase].url,
                      nullptr, nullptr, SW_SHOWNORMAL);
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

LRESULT CALLBACK CumulativeSpectrumView::windowProc(HWND hwnd, UINT message, WPARAM wParam,
                                                    LPARAM lParam) {
    auto* self = reinterpret_cast<CumulativeSpectrumView*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<CumulativeSpectrumView*>(create->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->proc(message, wParam, lParam)
                : DefWindowProcW(hwnd, message, wParam, lParam);
}

LRESULT CumulativeSpectrumView::proc(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_TIMER:
            if (wParam == kRefreshTimer) {
                updateSamples();
                pollReferenceTrack();
                return 0;
            }
            break;
        case WM_PAINT: paint(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: SetFocus(hwnd_); return 0;
        case WM_MOUSEMOVE:
            if (!hoverPoint_) {
                TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&track);
            }
            hoverPoint_ = POINT{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_MOUSELEAVE:
            hoverPoint_.reset();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_CONTEXTMENU:
            hoverPoint_.reset();
            InvalidateRect(hwnd_, nullptr, FALSE);
            SetFocus(hwnd_);
            showOptionsMenu({GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)});
            return 0;
        case WM_NCHITTEST:
            if (isInBorderlessDragStrip(hwnd_, lParam)) return HTTRANSPARENT;
            break;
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
