/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gi_datapath.h"

#include "abstract_file.h"
#include "gc_types.h"
#include "graphicsview.h"
#include "project.h"
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <ranges>
#include <set>

namespace Gi {
#if 0 // FIXME??
DataCurve::DataCurve(const Curve& curve, AbstractFile* file)
    : Item{file} {
    shape_.addPolygon(~curve);
    updateSelection();
    setAcceptHoverEvents(true);
    setFlag(ItemIsSelectable, true);
    setSelected(false);
}

DataCurve::DataCurve(const Curves& curves, AbstractFile* file)
    : Item{file} {
    for(auto&& curve: curves)
        shape_.addPolygon(~curve);
    updateSelection();
    setAcceptHoverEvents(true);
    setFlag(ItemIsSelectable, true);
    setSelected(false);
}
#endif
void DataCurve::updateSelection() const {
#if 0 // FIXME
    if(const double scale = scaleFactor(); !qFuzzyCompare(scale_, scale)) {
        scale_ = scale;
        selectionShape_ = {}; // reset QPainterPath
                              // ClipperOffset offset;
                              // offset.AddCurve(Curve{~shape_.toSubpathPolygons().front()}, JoinType::Square, EndType::Square);
                              // auto tmpPpath{offset.Execute(5 * uScale * scale_)};

        constexpr auto width{5}; // screen pixels
        auto tmpPpath = Inflate({~shape_.toSubpathPolygons().front()}, width * uScale * scale_, JoinType::Miter, EndType::Square);
        for(auto&& curve: tmpPpath)
            selectionShape_.addPolygon(~curve);
        boundingRect_ = selectionShape_.boundingRect();
    }
#else
    boundingRect_ = shape_.boundingRect();
#endif
}

DataCurve::DataCurve(const Curve& curve, AbstractFile* file): Item{file} {
    shape_ = toPPath(curve);

    // shape_.addPolygon(~curve);
    updateSelection();
    setAcceptHoverEvents(true);
    setFlag(ItemIsSelectable, true);
    setSelected(false);
}
QPainterPath DataCurve::shape() const { return selectionShape_; }

QVariant DataCurve::itemChange(QGraphicsItem::GraphicsItemChange change, const QVariant& value) {
    if(change == ItemVisibleChange && value.toBool()) {
        updateSelection();
    } else if(change == ItemSelectedChange && App::settings().animSelection()) {
        if(value.toBool()) {
            updateSelection();
            //  FIXME          timer.connect(&timer, &QTimer::timeout, this, &DataCurve::redraw);
        } else {
            //   FIXME         timer.disconnect(&timer, &QTimer::timeout, this, &DataCurve::redraw);
            update();
        }
    }
    return value;
}

int DataCurve::type() const { return Type::DataCurve; }

void DataCurve::hoverEnterEvent(QGraphicsSceneHoverEvent* event) {
    QGraphicsItem::hoverEnterEvent(event);
    updateSelection();
}

void DataCurve::mouseReleaseEvent(QGraphicsSceneMouseEvent* event) {
    Item::mouseReleaseEvent(event);

    // using v::filter;
    // using v::transform;
    // auto constexpr filter = v::filter([](auto* item) {
    //     return item->type() == int(Type::DataCurve);
    // });

    // auto constexpr transform = v::transform([](auto* item) {
    //     return static_cast<Item*>(item);
    // });

    const auto glue = App::project().glue() /** uScale*/;

    // std::map<void*, Curve> set;
    std::set<void*> set;
    std::function<void(Item*)> selector = [&](Item* item) {
        const auto& collidingItems = *itemGroup;
        //  auto collidingItems = scene()->collidingItems(item, Qt::/*IntersectsItemBoundingRect*/ IntersectsItemBoundingRect/*IntersectsItemShape*/);
        auto pathFrom = item->curves().m_curves.front();
        for(auto* item: collidingItems /*| filter | transform*/) {
            auto pathTo = item->curves().m_curves.front();
            // if(/*itemGroup->contains(item) &&*/ !set.contains(item)) {
            if(set.insert(item).second) {
                // auto [i, _] = set.emplace(item, Curve{pathTo.front(), pathTo.back()});
#if 0 // FIXME

                const double dists[]{
                    distTo(pathFrom.back(), pathTo.back()) ,
                    distTo(pathFrom.back(), pathTo.front()) ,
                    distTo(pathFrom.front(), pathTo.back()) ,
                    distTo(pathFrom.front(), pathTo.front()) ,
                };

                const double min = r::min(dists);

                if(min > glue) continue;
                item->setSelected(true);
                selector(item);
#endif
            }
        }
    };

    if(event->modifiers() & Qt::ShiftModifier && itemGroup)
        selector(this);
}

void DataCurve::paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* /*widget*/) {
    if(pnColorPrt_)
        pen_.setColor(*pnColorPrt_);
    if(colorPtr_)
        color_ = *colorPtr_;
    // pen_.setWidth(penWidth());
    updateSelection();

    QColor color{pen_.color()};
    QPen pen{pen_};
    constexpr double dl = 4;

    if(option->state & (QStyle::State_MouseOver | QStyle::State_Selected)) {
        if(option->state & QStyle::State_Selected) {
            color.setAlpha(255);
            pen.setColor(color);
            pen.setDashOffset(App::dashOffset());
        }
        pen.setWidthF(2.0 * scaleFactor());
        pen.setStyle(Qt::CustomDashLine);
        pen.setCapStyle(Qt::FlatCap);
        pen.setDashPattern({dl, dl - 1});
    }
    if(option->state & QStyle::State_MouseOver) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor{255, 255, 255, 128});
        painter->drawPath(selectionShape_);
    }

    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(shape_);
}

} // namespace Gi
