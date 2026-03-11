/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "thermal_previewitem.h"
#include "app.h"
#include "graphicsview.h"
#include "thermal_node.h"
#include "tool_pch.h"
#include <QAnimationGroup>
#include <QElapsedTimer>
#include <QGraphicsSceneContextMenuEvent>
#include <QIcon>
#include <QMenu>
#include <QMutex>
#include <QPainter>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QStyleOptionGraphicsItem>
#include <QtMath>

namespace Thermal {

AbstractThermPrGi::AbstractThermPrGi(Tool& tool)
    : agr{this}
    , pa1(this, "bodyColor")
    , pa2(this, "pathColor")
    , tool(tool)
    , bodyColor_(colors[(int)Colors::Default])
    , pathColor_(colors[(int)Colors::UnUsed])

{
    agr.addAnimation(&pa1);
    agr.addAnimation(&pa2);

    pa1.setEasingCurve(QEasingCurve(QEasingCurve::Linear));
    pa1.setDuration(150);
    pa2.setEasingCurve(QEasingCurve(QEasingCurve::Linear));
    pa2.setDuration(150);

    setAcceptHoverEvents(true);
    setFlag(ItemIsSelectable, true);
    setOpacity(0);
    setZValue(std::numeric_limits<double>::max() - 10);

    static QMutex m;
    m.lock();
    thpi.push_back(this);
    m.unlock();
}

AbstractThermPrGi::~AbstractThermPrGi() { thpi.clear(); }

void AbstractThermPrGi::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*) {
    if(pathColor_.alpha()) {
        //        if (isEmpty > 0) {
        //            painter->setPen(QPen(App::settings().guiColor(GuiColors::ToolCurve), 0.0));
        //            painter->setBrush(Qt::NoBrush);
        //            for (QPolygonF polygon : bridge_) {
        //                polygon.append(polygon.first());
        //                painterCurve.addPolygon(polygon);
        //                painter->drawPolyline(polygon);
        //            }
        //        } else {
        if(agr.state() == QAbstractAnimation::Running) {
            int a;
            QColor c1(App::settings().guiColor(GuiColors::CutArea));
            a = App::settings().guiColor(GuiColors::CutArea).alpha();
            c1.setAlpha(std::clamp(pathColor().alpha(), 0, a));
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(c1, diameter, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->drawCurve(painterCurve);

            QColor c2(App::settings().guiColor(GuiColors::ToolCurve));
            a = App::settings().guiColor(GuiColors::ToolCurve).alpha();
            c2.setAlpha(std::clamp(pathColor().alpha(), 0, a));
            painter->setPen(QPen(c2, 2 * App::grView().scaleFactor()));
            painter->drawCurve(painterCurve);
        } else {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(App::settings().guiColor(GuiColors::CutArea), diameter, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->drawCurve(painterCurve);
            QColor pc(bodyColor_);
            pc.setAlpha(255);
            painter->setPen(QPen(App::settings().guiColor(GuiColors::ToolCurve), 2 * App::grView().scaleFactor()));
            painter->drawCurve(painterCurve);
        }
        //        }
    }
    painter->setBrush(bodyColor_);
    QColor p(bodyColor_);
    p.setAlpha(255);
    painter->setPen(QPen(p, 0.0));
    painter->drawCurve(sourceCurve);
}

// QRectF AbstractThermPrGi::boundingRect() const { return sourceCurve.boundingRect().united(painterCurve.boundingRect()); }

QPainterCurve AbstractThermPrGi::shape() const { return sourceCurve; }

int AbstractThermPrGi::type() const { return Gi::Type::Preview; }

bool AbstractThermPrGi::isValid() const {
    return !previewCurves.empty() && node_->isChecked();
}

void AbstractThermPrGi::changeColor() {
    pa1.setStartValue(bodyColor_);
    if(colorState & Selected)
        pa1.setEndValue(QColor((colorState & Hovered) ? colors[(int)Colors::SelectedHovered] : colors[(int)Colors::Selected]));
    else if(colorState & Used && !previewCurves.empty())
        pa1.setEndValue(QColor((colorState & Hovered) ? colors[(int)Colors::UsedHovered] : colors[(int)Colors::Used]));
    else
        pa1.setEndValue(QColor((colorState & Hovered) ? colors[(int)Colors::DefaultHovered] : colors[(int)Colors::Default]));
    pa2.setStartValue(pathColor_);
    pa2.setEndValue(QColor((colorState & Used) ? colors[(int)Colors::Used] : colors[(int)Colors::UnUsed]));
    agr.start();
}

void AbstractThermPrGi::contextMenuEvent(QGraphicsSceneContextMenuEvent* event) {
    QMenu menu;
    if(node_->isChecked())
        menu.addAction(QIcon::fromTheme(u"list-remove"_s), QObject::tr("Exclude from the calculation"), [this] {
            for(auto item: thpi)
                if((item == this || item->isSelected()) && item->node_->isChecked()) {
                    item->node_->disable();
                    item->update();
                    item->mouseDoubleClickEvent(nullptr);
                }
        });
    else
        menu.addAction(QIcon::fromTheme(u"list-add"_s), QObject::tr("Include in the calculation"), [this] {
            for(auto item: thpi)
                if((item == this || item->isSelected()) && !item->node_->isChecked()) {
                    item->node_->enable();
                    item->update();
                    item->mouseDoubleClickEvent(nullptr);
                }
        });
    menu.exec(event->screenPos());
}

void AbstractThermPrGi::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) {
    if(event) {
        QGraphicsItem::mouseDoubleClickEvent(event);
        node_->isChecked() ? node_->disable() : node_->enable();
    }
    node_->isChecked() ? colorState |= Used : colorState &= ~Used;
    changeColor();
}

void AbstractThermPrGi::hoverEnterEvent(QGraphicsSceneHoverEvent* event) {
    colorState |= Hovered;
    changeColor();
    QGraphicsItem::hoverEnterEvent(event);
}

void AbstractThermPrGi::hoverLeaveEvent(QGraphicsSceneHoverEvent* event) {
    colorState &= ~Hovered;
    changeColor();
    QGraphicsItem::hoverLeaveEvent(event);
}

QVariant AbstractThermPrGi::itemChange(QGraphicsItem::GraphicsItemChange change, const QVariant& value) {
    if(change == ItemSelectedChange) {
        if(value.toInt()) {
            colorState |= Selected;
            emit selectionChanged(node_->index(), {});
        } else {
            colorState &= ~Selected;
            emit selectionChanged({}, node_->index());
        }
        changeColor();
    } else if(change == ItemVisibleChange) {
        auto animation = new QPropertyAnimation{this, "opacity"};
        animation->setEasingCurve(QEasingCurve(QEasingCurve::Linear));
        animation->setDuration(200);
        animation->setStartValue(0.0);
        animation->setEndValue(1.0);
        animation->start(QAbstractAnimation::DeleteWhenStopped);
    }
    return QGraphicsItem::itemChange(change, value);
}

PreviewItem::PreviewItem(const Curves& curves, const cPoint pos, Tool& tool)
    : AbstractThermPrGi{tool}
    , paths_{curves}
    , pos_{pos} {
    for(QPolygonF polygon: ~curves) {
        polygon.append(polygon.first());
        sourceCurve.addPolygon(polygon);
    }
}

cPoint PreviewItem::pos() const { return pos_; }

Curves PreviewItem::curves() const { return paths_; }

void PreviewItem::redraw() {
    if(double d = tool.getDiameter(tool.depth()); cashedCurve.empty() || !qFuzzyCompare(diameter, d)) {
        diameter = d;
        // ClipperOffset offset;
        // offset.AddCurves(paths_, JoinType::Round, EndType::Polygon);
        // cashedCurve = offset.Execute(diameter * uScale * 0.5); // toolpath
        cashedCurve = InflateRoundPolygon(paths_, diameter * uScale /** 0.5*/);
        // offset.Clear();
        // offset.AddCurves(cashedCurve, JoinType::Miter, EndType::Round);
        // cashedFrame = offset.Execute(diameter * uScale * 0.1); // frame
        cashedFrame = Inflate(cashedCurve, diameter * uScale * 0.1, JoinType::Miter, EndType::Round);
        for(Curve& path: cashedCurve)
            path.push_back(path.front());
    }
    if(qFuzzyIsNull(node_->tickness()) && node_->count()) {
        bridge_.clear();
    } else {
        Clipper clipper;
        clipper.AddSubject(cashedFrame);
        const auto rect{sourceCurve.boundingRect()};
        const cPoint center{~rect.center()};
        const double radius = sqrt((rect.width() + diameter) * (rect.height() + diameter)) * uScale;
        const auto fp(sourceCurve.toFillPolygons()); // FIXME not used
        for(int i = 0; i < node_->count(); ++i) { // Gaps
            // ClipperOffset offset;
            double angle = i * 2 * pi / node_->count() + qDegreesToRadians(node_->angle());
            // offset.AddCurve({center,
            // cPoint(
            // static_cast</*cPoint::Type*/ int32_t>((cos(angle) * radius) + center.x),
            // static_cast</*cPoint::Type*/ int32_t>((sin(angle) * radius) + center.y))},
            // JoinType::Square, EndType::Butt);
            // Curves curves = offset.Execute((node_->tickness() + diameter) * uScale * 0.5);
            Curves curves = Inflate({
                                      {center, cPoint{cos(angle) * radius + center.x, sin(angle) * radius + center.y}}
            },
                (node_->tickness() + diameter) * uScale * 0.5, JoinType::Square, EndType::Butt);
            clipper.AddClip({curves.front()});
        }
        clipper.Execute(ClipType::Intersection, FillRule::Positive, bridge_);
    }
    {// cut
        Clipper clipper;
        clipper.AddOpenSubject(cashedCurve);
        clipper.AddClip(bridge_);
        clipper.Execute(ClipType::Difference, FillRule::Positive, previewCurves, previewCurves);
    }
    painterCurve = QPainterCurve();
    for(QPolygonF polygon: ~previewCurves) {
        painterCurve.moveTo(polygon.first());
        for(QPointF& pt: polygon)
            painterCurve.lineTo(pt);
    }
    if(isEmpty == -1)
        isEmpty = previewCurves.empty();
    if(static_cast<bool>(isEmpty) != previewCurves.empty()) {
        isEmpty = previewCurves.empty();
        changeColor();
    }
    update();
}

QRectF PreviewItem::boundingRect() const {
    return painterCurve.boundingRect().united(sourceCurve.boundingRect());
}

} // namespace Thermal

#include "moc_thermal_previewitem.cpp"
