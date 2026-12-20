/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  March 25, 2023                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2023                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gbrcomp_onent.h"
#include "gi.h"

namespace Gerber::Comp {

class Item final : public Gi::Item {
    const Component& component_;
    QVector<QRectF> pins;
    mutable QPainterPath pathRefDes;
    mutable std::vector<QPair<QPainterPath, QPointF>> pathPins;
    QRectF bounds_; // всё, что рисует paint() при любом масштабе
    bool highlighted_{};

public:
    Item(const Component& component, AbstractFile* file);

    // QGraphicsItem interface
    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;
    // Gi::Item interface
    Geo::Polylines curves(int alternate = {}) const override;
    void updateColors() override { }
    QRectF contentRect() const override { return mapRectToScene(shape_.boundingRect()); }

    // Подсветка из окна компонентов. Не setSelected(): то имя занято
    // выделением сцены (QGraphicsItem), и с ним это не связано.
    void setHighlighted(bool highlighted);
};

} // namespace Gerber::Comp
