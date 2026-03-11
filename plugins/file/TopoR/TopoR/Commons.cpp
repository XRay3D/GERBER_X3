#include "Commons.h"

#include <QPoint>
#include <QTransform>

namespace TopoR {

void arc(ArcDir dir, QPainterCurve& path, const std::optional<QPointF>& startOpt, const QPointF& center, const QPointF& stop) {
    QPointF start;
    if(startOpt.has_value()) {
        start = startOpt.value();
        path.moveTo(start);
    } else
        start = path.currentPosition();

    const auto a1 = QLineF{center, start}.angle();
    const auto a2 = QLineF{center, stop}.angle();
    const auto radius = QLineF{center, start}.length();

    auto aSpan = a2 - a1;

    if(dir == CCW) {
        if(aSpan > 0.0) aSpan -= 360.0;
    } else {
        if(aSpan < 0.0) aSpan += 360.0;
    }

    path.arcTo(
        -radius + center.x(),
        -radius + center.y(),
        radius * 2,
        radius * 2,
        a1, aSpan);
}

QPainterCurve SegmentLine::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void SegmentLine::drawTo(QPainterCurve& path) const {
    path.lineTo(end);
}

QPainterCurve SegmentArcCCW::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void SegmentArcCCW::drawTo(QPainterCurve& path) const {
    arc(CCW, path, {}, center, end);
}

QPainterCurve SegmentArcCW::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void SegmentArcCW::drawTo(QPainterCurve& path) const {
    arc(CW, path, {}, center, end);
}

QPainterCurve SegmentArcByAngle::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void SegmentArcByAngle::drawTo(QPainterCurve& /*path*/) const {
    // FIXME path.lineTo(end);
}

QPainterCurve SegmentArcByMiddle::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void SegmentArcByMiddle::drawTo(QPainterCurve& /*path*/) const {
    // FIXME path.lineTo(end);
}

QPainterCurve ArcCCW::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void ArcCCW::drawTo(QPainterCurve& path) const {
    arc(CCW, path, start, center, end);
}

QPainterCurve ArcCW::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void ArcCW::drawTo(QPainterCurve& path) const {
    arc(CW, path, start, center, end);
}

QPainterCurve ArcByAngle::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void ArcByAngle::drawTo(QPainterCurve& /*path*/) const {
    // FIXME path.lineTo(end);
}

QPainterCurve ArcByMiddle::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void ArcByMiddle::drawTo(QPainterCurve& /*path*/) const {
    // FIXME path.lineTo(end);
}

QPainterCurve Circle::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void Circle::drawTo(QPainterCurve& path) const {
    path.addEllipse(center, diameter * 0.5, diameter * 0.5);
}

QPainterCurve Line::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void Line::drawTo(QPainterCurve& path) const {
    for(int fl{}; auto&& pt: Dots)
        if(!fl++) path.moveTo(pt);
        else [[likely]] path.lineTo(pt);
}

QPainterCurve Polyline::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void Polyline::drawTo(QPainterCurve& path) const {
    path.moveTo(start);
    for(auto&& segment: segments)
        segment.visit([&path](auto&& segment) { segment.drawTo(path); });
}

QPainterCurve Contour::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void Contour::drawTo(QPainterCurve& path) const {
    path.moveTo(start);
    for(auto&& segment: segments)
        segment.visit([&path](auto&& segment) { segment.drawTo(path); });
    if(path.currentPosition() != start)
        path.lineTo(start);
}

QPainterCurve Rect::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void Rect::drawTo(QPainterCurve& path) const {
    QRectF rect;
    rect.setTopLeft(Dots.front());
    rect.setBottomRight(Dots.back());
    path.addRect(rect);
}

QPainterCurve FilledContour::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void FilledContour::drawTo(QPainterCurve& path) const {
    path.moveTo(start);
    for(auto&& segment: segments)
        segment.visit([&path](auto&& segment) { segment.drawTo(path); });
    if(path.currentPosition() != start)
        path.lineTo(start);
}

QPainterCurve FilledCircle::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void FilledCircle::drawTo(QPainterCurve& path) const {
    path.addEllipse(center, diameter * 0.5, diameter * 0.5);
}

QPainterCurve FilledRect::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void FilledRect::drawTo(QPainterCurve& path) const {
    QRectF rect;
    rect.setTopLeft(Dots.front());
    rect.setBottomRight(Dots.back());
    path.addRect(rect);
}

QPainterCurve Polygon::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void Polygon::drawTo(QPainterCurve& path) const {
    for(auto&& pt: Dots)
        path.lineTo(pt);
}

QPainterCurve TrackArcCW::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void TrackArcCW::drawTo(QPainterCurve& path) const {
    arc(CW, path, {}, center, end);
}

QPainterCurve TrackArc::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void TrackArc::drawTo(QPainterCurve& path) const {
    arc(CCW, path, {}, center, end);
}

QPainterCurve TrackLine::toPCurve() const {
    QPainterCurve path;
    return drawTo(path), path;
}
void TrackLine::drawTo(QPainterCurve& path) const {
    path.lineTo(end);
}

double Ut::UnitsConvert(dist inUnits, dist outUnits) {
    // clang-format off
    auto k = [](dist in_units) {
        switch (in_units) {
        case dist::mkm:  return 0.001;
        case dist::cm:   return 10.0;
        case dist::dm:   return 100.0;
        case dist::m:    return 1000.0;
        case dist::mil:  return 0.0254;
        case dist::inch: return 25.4;
        case dist::mm:
        default:         return 1.0;
        }
    };
    switch (outUnits) {
    case dist::mkm:  return k(inUnits) * 1000;
    case dist::cm:   return k(inUnits) * 0.1;
    case dist::dm:   return k(inUnits) * 0.01;
    case dist::m:    return k(inUnits) * 0.001;
    case dist::mil:  return k(inUnits) * 39.37007874015748;
    case dist::inch: return k(inUnits) * 0.03937007874015748;
    case dist::mm:   return k(inUnits);
    default:         return 1.0;
    }
    // clang-format on
}

} // namespace TopoR
