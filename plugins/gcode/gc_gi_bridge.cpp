/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_gi_bridge.h"

#include "gcode.h"
#include "graphicsview.h"

#include "geo/util.h"

#include <QPainter>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace Gi {

Bridge*& Bridge::moveBrPtr() { static Bridge* p; return p; }
double& Bridge::lenght() { static double v; return v; }
double& Bridge::toolDiam() { static double v; return v; }
GCode::SideOfMilling& Bridge::millingSide() { static GCode::SideOfMilling v; return v; }

Bridge::Bridge() {
    pPath.addEllipse(QPointF(), lenght() / 2, lenght() / 2);
    setFlags(QGraphicsItem::ItemIsMovable | QGraphicsItem::ItemSendsGeometryChanges);
    setZValue(Gi::Z::Top);
}

void Bridge::paint(QPainter* painter, const QStyleOptionGraphicsItem* /*option*/, QWidget* /*widget*/) {
    painter->setBrush(!ok_ ? Qt::red : Qt::green);
    painter->setPen(Qt::NoPen);
    painter->drawPath(pPath);

    if(!ok_)
        return;
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(Qt::gray, 2 * App::grView().scaleFactor()));

    painter->drawPath(cutoff);
}

QVariant Bridge::itemChange(GraphicsItemChange change, const QVariant& value) {
    if(change == ItemPositionChange)
        return snapedPos(value.toPointF());
    return QGraphicsItem::itemChange(change, value);
}

void Bridge::mousePressEvent(QGraphicsSceneMouseEvent* event) {
    QGraphicsItem::mousePressEvent(event);
    lastPos = pos();
}

// Прилипание к контуру: проекция на ближайший СЕГМЕНТ выделенной геометрии --
// хорду или дугу. Прежний перебор мерил расстояние до бесконечной прямой по
// одним хордам: в bulge-домене дуга -- один сегмент, у полуокружности хорда --
// диаметр, и мост лип не к дуге, а к диаметру.
QPointF Bridge::snapedPos(const QPointF& pos) {
    // Ищем вокруг НОВОГО места: сам мост ещё стоит на старом, и его
    // collidingItems() отставал бы на шаг -- при быстром движении прилипал бы
    // к тому, что уже позади, или не находил контура под курсором.
    auto col = scene() ? scene()->items(pPath.translated(pos)) : QList<QGraphicsItem*>{};
    col.removeOne(this);
    if(col.isEmpty()) {
        ok_ = false;
        updatePath();
        return pos;
    }

    auto filter = [](auto* item) {
        auto ty = item->type();
        return item->isSelected() && (ty >= Type::ShCircle || ty == Type::Drill || ty == Type::DataSolid || ty == Type::DataPath);
    };

    auto transform = [](auto* item) { return static_cast<Item*>(item); };

    QPointF retPos{pos};
    double minDist{lenght()}; // дальше длины моста не прилипаем
    double angle{};
    ok_ = false;

    auto accept = [&](double dist, QPointF proj, double tangentAngle) {
        if(dist >= minDist) return;
        minDist = dist;
        retPos = proj;
        angle = tangentAngle;
        ok_ = true;
    };

    for(Item* gi: col | v::filter(filter) | v::transform(transform)) {
        auto curves = gi->curves();
        if(gi->type() == Type::DataPath
            && curves.size() == 1
            && curves.front().closed
            && curves.front().isPositive()) // fix direction for drawing
            curves.front().reverse();
        for(const Geo::Polyline& curve: curves) {
            for(auto&& [fr, to]: Geo::segments(curve)) {
                if(auto arc = Geo::arcOf(fr, to, fr.bulge)) {
                    const QPointF v = pos - arc->center;
                    const double len = std::hypot(v.x(), v.y());
                    if(len <= 0.0) continue;
                    const QPointF proj = arc->center + v * (arc->radius / len);
                    // Укладывается ли проекция в размах дуги: arcSweep отдаёт
                    // угол от начала сегмента до проекции в направлении обхода.
                    if(std::abs(Geo::arcSweep(fr, proj, arc->center, arc->dir())) > std::abs(arc->theta)) continue;
                    // Касательная -- перпендикуляр к радиусу по ходу обхода.
                    const QPointF tangent = arc->theta > 0.0 ? QPointF{-v.y(), v.x()} : QPointF{v.y(), -v.x()};
                    accept(std::abs(len - arc->radius), proj, QLineF{proj, proj + tangent}.angle());
                } else {
                    const QPointF dir = to - fr;
                    const double len2 = QPointF::dotProduct(dir, dir);
                    if(len2 <= 0.0) continue;
                    const double t = QPointF::dotProduct(pos - fr, dir) / len2;
                    if(t < 0.0 || t > 1.0) continue;
                    const QPointF proj = fr + dir * t;
                    accept(Geo::distance(pos, proj), proj, QLineF{fr, to}.angle());
                }
            }
        }
    }

    if(ok_)
        angle_ = angle;
    updatePath();
    return retPos;
}

void Bridge::updatePath() {
    prepareGeometryChange(); // lenght() мог смениться -- boundingRect вместе с ним
    pPath = QPainterPath();
    pPath.addEllipse(QPointF(), lenght() / 2, lenght() / 2);

    cutoff.clear();

    if(!ok_) {
        QGraphicsItem::update();
        return;
    }

    QLineF lTool, lCenter = QLineF::fromPolar(toolDiam() + lenght(), angle_);
    double start{}, span = 180;
    switch(millingSide()) {
    case GCode::On:
        lCenter.translate(-lCenter.center());
        lTool = QLineF::fromPolar(toolDiam(), start = angle_ - 90);
        break;
    case GCode::Outer:
        lTool = QLineF::fromPolar(toolDiam(), start = angle_ - 90);
        lCenter.translate(lTool.center() - lCenter.center());
        break;
    case GCode::Inner:
        lTool = QLineF::fromPolar(toolDiam(), start = angle_ + 90);
        lCenter.translate(lTool.center() - lCenter.center());
        span = -180;
        break;
    }

    const QPointF offset{toolDiam() / 2., toolDiam() / 2};
    const QSizeF size{toolDiam(), toolDiam()};

    lTool.translate(lCenter.p1() - lTool.center());
    cutoff.moveTo(lTool.p2());
    cutoff.arcTo(QRectF{lCenter.p1() - offset, size}, start + 000, span);
    lTool.translate(lCenter.p2() - lTool.center());
    cutoff.lineTo(lTool.p1());
    cutoff.arcTo(QRectF{lCenter.p2() - offset, size}, start + 180, span);
    lTool.translate(lCenter.p1() - lTool.center());
    cutoff.lineTo(lTool.p2());

    QGraphicsItem::update();
}

bool Bridge::ok() const { return ok_; }

bool Bridge::overlapsOther() const {
    // Круги длиной моста пересекаются -- места заняты одни и те же. Нулевая
    // длина -- всё равно не ставить два моста в одну точку.
    const double minDist = std::max(lenght(), 1e-3);
    for(Bridge* other: App::grView().items<Bridge>())
        if(other != this && QLineF{pos(), other->pos()}.length() < minDist)
            return true;
    return false;
}

void Bridge::mouseReleaseEvent(QGraphicsSceneMouseEvent* event) {
    QGraphicsItem::mouseReleaseEvent(event);
    if(ok_ && pos() == lastPos) {
        // Щелчок по месту, где мост уже стоит, мост не ставит: этот так и
        // едет за курсором.
        if(overlapsOther()) return;
        moveBrPtr() = new Bridge;
        scene()->addItem(moveBrPtr());
        moveBrPtr()->setPos(pos());
        moveBrPtr()->setVisible(true);
    } else if(ok_ && overlapsOther()) {
        setPos(lastPos); // перетащили на другой мост -- вернуть на место
    } else if(!ok_) {
        // Удалять себя внутри собственного обработчика мыши нельзя: сцена ещё
        // дорабатывает событие. Снимаем со сцены сейчас, удаляем после.
        if(moveBrPtr() == this) moveBrPtr() = nullptr;
        scene()->removeItem(this);
        QTimer::singleShot(0, [this] { delete this; });
    }
}

int Bridge::type() const { return Type::Bridge; }

// След моста на плане -- круг длиной моста плюс диаметр фрезы вокруг позиции.
// В расчёт УП мосты уходят не отсюда, а центрами (см. комментарий к классу).
Geo::Polylines Bridge::curves(int /*alternate*/) const { return {Geo::circle(lenght() + toolDiam(), pos())}; }

} // namespace Gi
