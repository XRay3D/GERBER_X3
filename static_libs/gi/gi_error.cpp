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
#include "gi_error.h"
#include "gi.h"

#include <QPainter>
#include <QTime>
#include <QtMath>

#include <numbers>

namespace Gi {

Error::Error(const Paths& paths, double area): area_{area} {
    for(auto& path: paths) shape_.addPolygon(~path);
    setFlag(ItemIsSelectable);
    setZValue(std::numeric_limits<double>::max());
}

Error::Error(const Curves& curves, double area): area_{area} {
    for(auto& path: curves.m_curves) shape_.addPath(toPath(path));
    setFlag(ItemIsSelectable);
    setZValue(std::numeric_limits<double>::max());
}

Error::Error(const Curve& path, double area): area_{area} {
    shape_ = toPath(path);
    setFlag(ItemIsSelectable);
    setZValue(std::numeric_limits<double>::max());
}

double Error::area() const { return area_; }

QRectF Error::boundingRect() const { return shape_.boundingRect(); }

void Error::paint(QPainter* painter, const QStyleOptionGraphicsItem* /*option*/, QWidget* /*widget*/) {
    painter->setPen(Qt::NoPen);
    if(isSelected()) {
        static QTime t(QTime::currentTime());
        painter->setBrush(QColor::fromHsv(cos(t.msecsTo(QTime::currentTime()) / (2 * pi * 8)) * 30 + 30, 255, 255, 255));
    } else {
        QBrush br(QColor(255, 0, 255));
        //        br.setStyle(Qt::Dense4Pattern);
        //        QMatrix matrix;
        //        matrix.scale(scaleFactor() * 3, scaleFactor() * 3);
        //        br.setMatrix(matrix);
        painter->setBrush(br);
    }

    painter->drawPath(shape_);
}

QPainterPath Error::shape() const { return shape_; }

int Error::type() const { return Gi::Type::Error; }

} // namespace Gi
