#include "ui/gpu_draw_list_renderer.h"

#include <cmath>
#include <numbers>

namespace vizrack {
namespace {

using Microsoft::WRL::ComPtr;

D2D1_COLOR_F rgba(builtin::Color color) {
    return D2D1::ColorF(color.rgb, color.alpha / 255.0f);
}

} // namespace

bool GpuDrawListRenderer::prepare(HWND window, D2D1_SIZE_U size) {
    if (target_) {
        const auto current = target_->GetPixelSize();
        return (current.width == size.width && current.height == size.height) ||
               SUCCEEDED(target_->Resize(size));
    }
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()))) {
        return false;
    }
    const auto stroke = D2D1::StrokeStyleProperties(
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    if (FAILED(factory_->CreateStrokeStyle(stroke, nullptr, 0, &round_))) return false;
    const auto properties = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_HARDWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE),
        96.0f, 96.0f, D2D1_RENDER_TARGET_USAGE_GDI_COMPATIBLE);
    return SUCCEEDED(factory_->CreateHwndRenderTarget(
               properties, D2D1::HwndRenderTargetProperties(window, size, options_), &target_)) &&
           SUCCEEDED(target_->CreateSolidColorBrush(D2D1::ColorF(0u), &brush_));
}

bool GpuDrawListRenderer::drawArc(const builtin::DrawCommand& command) {
    const float rx = command.width * 0.5f;
    const float ry = command.height * 0.5f;
    const auto center = D2D1::Point2F(command.x + rx, command.y + ry);
    if (std::abs(command.sweepAngle) >= 360.0f) {
        target_->DrawEllipse({center, rx, ry}, brush_.Get(), command.strokeWidth);
        return true;
    }
    const auto at = [&](float degrees) {
        const float angle = degrees * std::numbers::pi_v<float> / 180.0f;
        return D2D1::Point2F(center.x + rx * std::cos(angle), center.y + ry * std::sin(angle));
    };
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory_->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return false;
    sink->BeginFigure(at(command.startAngle), D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc(D2D1::ArcSegment(at(command.startAngle + command.sweepAngle), {rx, ry}, 0,
        command.sweepAngle > 0 ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
        std::abs(command.sweepAngle) > 180.0f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(sink->Close())) return false;
    target_->DrawGeometry(path.Get(), brush_.Get(), command.strokeWidth, round_.Get());
    return true;
}

bool GpuDrawListRenderer::draw(const builtin::DrawList& list) {
    using builtin::DrawPrimitive;
    for (const auto& command : list.commands()) {
        auto* stroke = command.roundStroke ? round_.Get() : nullptr;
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
            case DrawPrimitive::fillRectangle:
                target_->FillRectangle({command.x, command.y, command.x + command.width,
                                        command.y + command.height}, brush_.Get());
                break;
            case DrawPrimitive::arc:
                if (!drawArc(command)) return false;
                break;
            case DrawPrimitive::fillEllipse:
            case DrawPrimitive::strokeEllipse:
            case DrawPrimitive::radialGradientEllipse: {
                const float rx = command.width * 0.5f;
                const float ry = command.height * 0.5f;
                if (rx <= 0 || ry <= 0) break;
                const auto ellipse = D2D1::Ellipse({command.x + rx, command.y + ry}, rx, ry);
                if (command.primitive == DrawPrimitive::fillEllipse) {
                    target_->FillEllipse(ellipse, brush_.Get());
                } else if (command.primitive == DrawPrimitive::strokeEllipse) {
                    target_->DrawEllipse(ellipse, brush_.Get(), command.strokeWidth);
                } else {
                    // Match GDI+ fading the centre colour to a fully transparent edge.
                    const auto edge = command.secondary.alpha == 0
                        ? builtin::color(command.primary.rgb, 0) : command.secondary;
                    const D2D1_GRADIENT_STOP stops[] = {
                        {0.0f, rgba(command.primary)}, {1.0f, rgba(edge)}};
                    ComPtr<ID2D1GradientStopCollection> colors;
                    ComPtr<ID2D1RadialGradientBrush> gradient;
                    const auto radial = D2D1::RadialGradientBrushProperties(ellipse.point, {}, rx, ry);
                    if (FAILED(target_->CreateGradientStopCollection(stops, 2, &colors)) ||
                        FAILED(target_->CreateRadialGradientBrush(radial, colors.Get(), &gradient))) {
                        return false;
                    }
                    target_->FillEllipse(ellipse, gradient.Get());
                }
                break;
            }
            case DrawPrimitive::line:
                target_->DrawLine({command.x, command.y}, {command.x2, command.y2},
                                  brush_.Get(), command.strokeWidth, stroke);
                break;
            case DrawPrimitive::strokePolygon:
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
                const bool closed = command.primitive != DrawPrimitive::polyline;
                sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
                if (FAILED(sink->Close())) return false;
                if (fill) target_->FillGeometry(path.Get(), brush_.Get());
                else target_->DrawGeometry(path.Get(), brush_.Get(), command.strokeWidth, stroke);
                break;
            }
            default:
                return false;
        }
    }
    return true;
}

bool GpuDrawListRenderer::begin(HWND window, UINT width, UINT height,
                                const builtin::DrawList& list, float scale) {
    if (!prepare(window, {width, height})) return false;
    target_->BeginDraw();
    target_->SetTransform(D2D1::Matrix3x2F::Scale(scale, scale));
    const bool drawn = draw(list);
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
    if (drawn) return true;
    target_->EndDraw();
    return false;
}

HDC GpuDrawListRenderer::beginOverlay() {
    if (FAILED(target_.As(&overlay_))) return nullptr;
    HDC dc{};
    if (FAILED(overlay_->GetDC(D2D1_DC_INITIALIZE_MODE_COPY, &dc))) {
        overlay_.Reset();
        return nullptr;
    }
    return dc;
}

bool GpuDrawListRenderer::end() {
    const bool released = !overlay_ || SUCCEEDED(overlay_->ReleaseDC(nullptr));
    overlay_.Reset();
    return SUCCEEDED(target_->EndDraw()) && released;
}

} // namespace vizrack
