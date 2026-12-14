#include "ui/spectrum_gpu_renderer.h"

namespace vizrack {
namespace {

using Microsoft::WRL::ComPtr;

D2D1_COLOR_F rgba(builtin::Color color) {
    return D2D1::ColorF(color.rgb, color.alpha / 255.0f);
}

} // namespace

bool SpectrumGpuRenderer::prepare(HWND window, D2D1_SIZE_U size) {
    if (target_) {
        const auto current = target_->GetPixelSize();
        return (current.width == size.width && current.height == size.height) ||
               SUCCEEDED(target_->Resize(size));
    }
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()))) {
        return false;
    }
    const auto properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_HARDWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        96.0f, 96.0f, D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE);
    return SUCCEEDED(factory_->CreateHwndRenderTarget(
               properties, D2D1::HwndRenderTargetProperties(window, size), &target_)) &&
           SUCCEEDED(target_->CreateSolidColorBrush(D2D1::ColorF(0u), &brush_));
}

bool SpectrumGpuRenderer::draw(const builtin::DrawList& list) {
    using builtin::DrawPrimitive;
    for (const auto& command : list.commands()) {
        if (command.roundStroke) return false;
        brush_->SetColor(rgba(command.primary));
        switch (command.primitive) {
            case DrawPrimitive::verticalGradient: {
                const D2D1_GRADIENT_STOP stops[] = {
                    {0.0f, rgba(command.primary)}, {1.0f, rgba(command.secondary)}};
                ComPtr<ID2D1GradientStopCollection> colors;
                ComPtr<ID2D1LinearGradientBrush> gradient;
                const float bottom = command.y + command.height;
                const auto axis = D2D1::LinearGradientBrushProperties(
                    {command.x, command.y}, {command.x, bottom});
                if (FAILED(target_->CreateGradientStopCollection(stops, 2, &colors)) ||
                    FAILED(target_->CreateLinearGradientBrush(axis, colors.Get(), &gradient))) {
                    return false;
                }
                target_->FillRectangle({command.x, command.y, command.x + command.width, bottom},
                                       gradient.Get());
                break;
            }
            case DrawPrimitive::line:
                target_->DrawLine({command.x, command.y}, {command.x2, command.y2},
                                  brush_.Get(), command.strokeWidth);
                break;
            case DrawPrimitive::fillPolygon:
            case DrawPrimitive::polyline: {
                const auto range = command.points;
                const auto points = list.points();
                if (range.count < 2 || range.offset > points.size() ||
                    range.count > points.size() - range.offset) return false;
                const bool fill = command.primitive == DrawPrimitive::fillPolygon;
                ComPtr<ID2D1PathGeometry> path;
                ComPtr<ID2D1GeometrySink> sink;
                if (FAILED(factory_->CreatePathGeometry(&path)) ||
                    FAILED(path->Open(&sink))) return false;
                sink->SetFillMode(D2D1_FILL_MODE_WINDING);
                const auto line = points.subspan(range.offset, range.count);
                sink->BeginFigure({line.front().x, line.front().y},
                                  fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
                for (auto point : line.subspan(1)) sink->AddLine({point.x, point.y});
                sink->EndFigure(fill ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
                if (FAILED(sink->Close())) return false;
                if (fill) target_->FillGeometry(path.Get(), brush_.Get());
                else target_->DrawGeometry(path.Get(), brush_.Get(), command.strokeWidth);
                break;
            }
            default:
                return false;
        }
    }
    return true;
}

bool SpectrumGpuRenderer::begin(HWND window, UINT width, UINT height,
                                const builtin::DrawList& list) {
    if (!prepare(window, {width, height})) return false;
    target_->BeginDraw();
    if (draw(list)) return true;
    target_->EndDraw();
    return false;
}

HDC SpectrumGpuRenderer::beginOverlay() {
    if (FAILED(target_.As(&overlay_))) return nullptr;
    HDC dc{};
    if (FAILED(overlay_->GetDC(D2D1_DC_INITIALIZE_MODE_COPY, &dc))) {
        overlay_.Reset();
        return nullptr;
    }
    return dc;
}

bool SpectrumGpuRenderer::end() {
    const bool released = !overlay_ || SUCCEEDED(overlay_->ReleaseDC(nullptr));
    overlay_.Reset();
    return SUCCEEDED(target_->EndDraw()) && released;
}

} // namespace vizrack
