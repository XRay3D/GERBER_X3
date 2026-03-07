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
#pragma once

#include "myclipper.h"

#include <QGraphicsItem>

namespace Gi {

class Error final : public QGraphicsItem {
    QPainterPath shape_;
    const double area_;

public:
    Error(const Paths& paths, double area);
    Error(const Curves& paths, double area);
    Error(const Curve& paths, double area);
    double area() const;

    // QGraphicsItem interface
    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;
    QPainterPath shape() const override;
    int type() const override;
};

} // namespace Gi

Q_DECLARE_METATYPE(Gi::Error*)
