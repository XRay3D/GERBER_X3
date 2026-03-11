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
#include "gi_drill.h"

#include "myclipper.h"

#include <QPainter>
#include <QStyleOptionGraphicsItem>

namespace Gi {

Drill::Drill(const Curve& curve, double diameter, AbstractFile* file, int toolId)
    : Item{file}
    , diameter_{diameter}
    , path_{curve}
    , toolId_{toolId} {
    setAcceptHoverEvents(true);
    setFlag(ItemIsSelectable, true);
    setToolId(toolId_);
    create();
    changeColor();
}

void Drill::paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*) {

    // FIXME   if (App::drawPdf()) {
    //        painter->setBrush(Qt::black);
    //        painter->setPen(Qt::NoPen);
    //        painter->drawPath(shape_);
    //        return;
    //    }
    // pen_.setWidth(penWidth());

    painter->setBrush(brushColor_);
    painter->setPen(Qt::NoPen);
    painter->drawPath(shape_);

    pen_.setColor(penColor_);
    painter->strokePath(shape_, pen_);
}

bool Drill::isSlot() { return path_.m_vertices.size() > 1; }

void Drill::setDiameter(double diameter) {
    if(diameter_ == diameter)
        return;
    diameter_ = diameter;

    create();
    update();
}

void Drill::update(const Curve& curve, double diameter) {
    diameter_ = diameter;
    path_ = curve;
    create();
    update();
}

Curves Drill::curves(int /*alternate*/) const {
#if 0 // FIXME
    auto curve{shape_.toFillPolygon(QTransform::fromScale(100, 100))};
    curve = QTransform::fromScale(0.01, 0.01).map(curve);
    return {.m_curves{TransformCurve(curve, transform())}};
#else
    return {};
#endif
}

void Drill::changeColor() {
    //    animation.setStartValue(bodyColor_);

    switch(colorState) {
    case Default:
        brushColor_ = QColor(100, 100, 100);
        break;
    case Hovered:
        brushColor_ = QColor(150, 0x0, 150);
        break;
    case Selected:
        brushColor_ = QColor(255, 0x0, 255);
        break;
    case Hovered | Selected:
        brushColor_ = QColor(127, 0x0, 255);
        break;
    }

    penColor_ = brushColor_;
    switch(colorState) {
    case Default:
        break;
    case Hovered:
        break;
    case Selected: // FIXME V1037. Two or more case-branches perform the same actions.
        penColor_ = Qt::white;
        break;
    case Hovered | Selected:
        penColor_ = Qt::white;
        break;
    }

    //    animation.setEndValue(bodyColor_);
    //    animation.start();
}

void Drill::create() {

    shape_ = QPainterPath{};

    if(!path_.m_vertices.size()) {
        return;
    } else if(path_.m_vertices.size() == 1) {
        //        path_ = CircleCurve(double(diameter_ ? diameter_ * uScale : uScale), path_.front());
        //        ReverseCurve(path_);
        //        path_.push_back(path_.front());
        // shape_.addPolygon(path_);
        shape_.addEllipse(!path_.m_vertices.front().m_c, diameter_ * 0.5, diameter_ * 0.5);
        //        path_ = shape_.toFillPolygon();
    } else {
        boundingRect_ = shape_.boundingRect();
#if 0 // FIXME
        for(auto&& curve: Inflate(Curves{path_}, diameter_ * uScale, JoinType::Round, EndType::Round, uScale)) {
            curve.push_back(curve.front());
            shape_.addPolygon(~curve);
        }
#endif
    }

    boundingRect_ = shape_.boundingRect();
    fillPolygon = shape_.toFillPolygon();
}

} // namespace Gi
