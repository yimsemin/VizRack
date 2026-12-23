#include "ui/gpu_draw_list_renderer.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace vizrack {
namespace {

using Microsoft::WRL::ComPtr;

D2D1_COLOR_F rgba(builtin::Color color) {
    return D2D1::ColorF(color.rgb, color.alpha / 255.0f);
}

uint32_t colorKey(builtin::Color color) {
    return (color.rgb & 0xffffffu) | (static_cast<uint32_t>(color.alpha) << 24);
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

ID2D1LinearGradientBrush* GpuDrawListRenderer::verticalBrush(builtin::Color top, builtin::Color bottom) {
    const auto start = colorKey(top);
    const auto finish = colorKey(bottom);
    for (const auto& entry : verticals_) {
        if (entry.brush && entry.start == start && entry.finish == finish) return entry.brush.Get();
    }

    const D2D1_GRADIENT_STOP stops[] = {{0.0f, rgba(top)}, {1.0f, rgba(bottom)}};
    ComPtr<ID2D1GradientStopCollection> colors;
    ComPtr<ID2D1LinearGradientBrush> brush;
    if (FAILED(target_->CreateGradientStopCollection(stops, 2, &colors)) ||
        FAILED(target_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({0.0f, 0.0f}, {0.0f, 1.0f}),
            colors.Get(), &brush))) return nullptr;
    auto& entry = verticals_[nextVertical_];
    nextVertical_ = (nextVertical_ + 1) % verticals_.size();
    entry = {std::move(brush), start, finish};
    return entry.brush.Get();
}

ID2D1RadialGradientBrush* GpuDrawListRenderer::radialBrush(builtin::Color center, builtin::Color edge) {
    float opacity = 1.0f;
    if (edge.alpha == 0) {
        // Match GDI+'s transparent edge. Changing opacity keeps these stops reusable.
        edge = builtin::color(center.rgb, 0);
        opacity = center.alpha / 255.0f;
        center.alpha = 255;
    }
    const auto start = colorKey(center);
    const auto finish = colorKey(edge);
    for (auto& entry : radials_) {
        if (entry.brush && entry.start == start && entry.finish == finish) {
            entry.brush->SetOpacity(opacity);
            return entry.brush.Get();
        }
    }

    const D2D1_GRADIENT_STOP stops[] = {{0.0f, rgba(center)}, {1.0f, rgba(edge)}};
    ComPtr<ID2D1GradientStopCollection> colors;
    ComPtr<ID2D1RadialGradientBrush> brush;
    if (FAILED(target_->CreateGradientStopCollection(stops, 2, &colors)) ||
        FAILED(target_->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties({}, {}, 1.0f, 1.0f), colors.Get(), &brush))) return nullptr;
    brush->SetOpacity(opacity);
    auto& entry = radials_[nextRadial_];
    nextRadial_ = (nextRadial_ + 1) % radials_.size();
    entry = {std::move(brush), start, finish};
    return entry.brush.Get();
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
            case DrawPrimitive::bitmap: {
                const auto size = D2D1::SizeU(command.columns, command.rows);
                if (!bitmap_ || bitmap_->GetPixelSize().width != size.width ||
                    bitmap_->GetPixelSize().height != size.height) {
                    const auto props = D2D1::BitmapProperties(D2D1::PixelFormat(
                        DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
                    if (FAILED(target_->CreateBitmap(size, props, &bitmap_))) return false;
                }
                const auto* data = list.pixels().data() + command.pixelOffset;
                if (FAILED(bitmap_->CopyFromMemory(nullptr, data, size.width * 4))) return false;
                target_->DrawBitmap(bitmap_.Get(), D2D1::RectF(command.x, command.y,
                    command.x + command.width, command.y + command.height));
                break;
            }
            case DrawPrimitive::verticalGradient: {
                auto* gradient = verticalBrush(command.primary, command.secondary);
                if (!gradient) return false;
                const float bottom = command.y + command.height;
                gradient->SetStartPoint({command.x, command.y});
                gradient->SetEndPoint({command.x, bottom});
                target_->FillRectangle({command.x, command.y, command.x + command.width, bottom},
                                       gradient);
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
                    auto* gradient = radialBrush(command.primary, command.secondary);
                    if (!gradient) return false;
                    gradient->SetCenter(ellipse.point);
                    gradient->SetRadiusX(rx);
                    gradient->SetRadiusY(ry);
                    target_->FillEllipse(ellipse, gradient);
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
                std::array<D2D1_POINT_2F, 128> vertices;
                auto remaining = line.subspan(1);
                while (!remaining.empty()) {
                    const size_t count = std::min(remaining.size(), vertices.size());
                    std::ranges::transform(remaining.first(count), vertices.begin(), [](auto point) {
                        return D2D1::Point2F(point.x, point.y);
                    });
                    sink->AddLines(vertices.data(), static_cast<UINT32>(count));
                    remaining = remaining.subspan(count);
                }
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
