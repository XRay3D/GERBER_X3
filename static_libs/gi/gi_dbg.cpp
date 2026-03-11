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
#include "gi_dbg.h"
#include "graphicsview.h"
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <app.h>

#define QT_DEBUG
// #undef QT_DEBUG

namespace Gi {

Debug::Debug(const QColor& color, double width) {
    pen_ = {color, width};
    App::grView().addItem(this);
    setVisible(true);
    setZValue(std::numeric_limits<double>::max());
}

Debug::Debug(const CCurve &curve, const QColor& color, double width)
    : Debug{color, width} {
    shape_ = toPPath(curve);
    boundingRect_ = shape_.boundingRect();
}

Debug::Debug(const Curves& curves, const QColor& color, double width)
    : Debug{color, width} {
    shape_ = toPPath(curves);
    boundingRect_ = shape_.boundingRect();
}

Debug::Debug(const QPainterPath& curve, const QColor& color, double width)
    : Debug{color, width} {
    shape_ = curve;
    boundingRect_ = shape_.boundingRect();
}

QRectF Debug::boundingRect() const { return boundingRect_; }

void Debug::paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* /*widget*/) {
    Q_UNUSED(option)

    if(pnColorPrt_)
        pen_.setColor(*pnColorPrt_);
    if(colorPtr_)
        color_ = *colorPtr_;

    if(pen_.widthF() == 0) {
        QPen pen(pen_);
        pen.setWidthF(1.5 * scaleFactor());
        painter->setPen(pen);
    } else
        painter->setPen(pen_);

    // if(option->state & QStyle::State_MouseOver) {
    //     QPen pen(pen_);
    //     pen.setWidthF(2.0 * scaleFactor());
    //     pen.setStyle(Qt::CustomDashLine);
    //     pen.setCapStyle(Qt::FlatCap);
    //     pen.setDashPattern({2.0, 2.0});
    //     painter->setPen(pen);
    // }

    painter->setBrush(QBrush(Qt::NoBrush));
    painter->drawPath(shape_);

    //    painter->setPen(QPen(Qt::magenta, 0.0));
    //    painter->drawRect(rect_);

    ////////////////////////////////////////////////////// for debug cut direction
    if(sc_ != scaleFactor())
        updateArrows();
    painter->drawPath(arrows_);
}

int Debug::type() const { return Type::Debug; }

Curves Debug::curves(int) const { return {} /*paths_*/; }

void Debug::updateArrows() {
    sc_ = scaleFactor();
    arrows_ = QPainterPath(); //.clear();
    if(qFuzzyIsNull(pen_.widthF())) {
        for(const QPolygonF& curve: shape_.toSubpathPolygons()) {
            for(int i = 0; i < curve.size() - 1; ++i) {
                QLineF line(curve[i + 1], curve[i]);
                double length = 30 * scaleFactor();
                if(line.length() < length && i)
                    continue;
                if(length > 0.5)
                    length = 0.5;
                const double angle = line.angle();
                line.setLength(length);
                line.setAngle(angle + 10);
                arrows_.moveTo(line.p1());
                arrows_.lineTo(line.p2());
                // painter->drawLine(line);
                line.setAngle(angle - 10);
                arrows_.moveTo(line.p1());
                arrows_.lineTo(line.p2());
                // painter->drawLine(line);
            }
        }
    }
}

} // namespace Gi
