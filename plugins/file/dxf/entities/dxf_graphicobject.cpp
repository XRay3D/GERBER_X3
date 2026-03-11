/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_graphicobject.h"
#include "dxf_entity.h"
#include "dxf_file.h"

namespace Dxf {

QDataStream& operator<<(QDataStream& stream, const DxfGo& go) {
    stream << static_cast<const GraphicObject&>(go);
    stream << go.entityId_;
    stream << go.rotationAngle_;
    stream << go.scaleX_;
    stream << go.scaleY_;
    return stream;
}

QDataStream& operator>>(QDataStream& stream, DxfGo& go) {
    stream >> static_cast<GraphicObject&>(go);
    stream >> go.entityId_;
    stream >> go.rotationAngle_;
    stream >> go.scaleX_;
    stream >> go.scaleY_;
    return stream;
}

size_t DxfGo::entityId() const { return entityId_; }

DxfGo::DxfGo(int entityId, const Curve& path, const Curves& curves)
    : entityId_{entityId} {
    fill = curves;
    ::GraphicObject::path = path;
}

void DxfGo::setRotation(double rotationAngle) {
    rotationAngle_ = rotationAngle;
    RotateCurve(path, rotationAngle_ /*, pos_*/);
    for(auto& path: fill)
        RotateCurve(path, rotationAngle_ /*, pos_*/);
}

double DxfGo::rotationAngle() const { return rotationAngle_; }

void DxfGo::setScale(double scaleX, double scaleY) {
    scaleX_ = scaleX, scaleY_ = scaleY;
    auto scale = [](Curve& path, double sx, double sy, const cPoint& center = cPoint{}) {
        const bool fl = Area(path) < 0;
        for(cPoint& pt: path) {
            const double dAangle = (pi * 2) - angleRadTo(center, pt);
            const double length = distTo(center, pt);
            pt = cPoint{cos(dAangle) * length * sx, sin(dAangle) * length * sy};
            pt.x += center.x;
            pt.y += center.y;
        }
        if(fl != (Area(path) < 0))
            ReverseCurve(path);
    };

    scale(path, scaleX_, scaleY_ /*, pos_*/);
    for(auto& path: fill)
        scale(path, scaleX_, scaleY_ /*, pos_*/);
}

std::tuple<double, double> DxfGo::scale() const { return {scaleX_, scaleY_}; }

double DxfGo::scaleX() const { return scaleX_; }

double DxfGo::scaleY() const { return scaleY_; }

void DxfGo::setPos(QPointF pos) {
    ::GraphicObject::pos = ~pos;
    TranslateCurve(::GraphicObject::path, ~pos);
    for(auto& path: fill)
        TranslateCurve(path, ::GraphicObject::pos);
}

QPointF DxfGo::pos() const { return ~::GraphicObject::pos; }

const Entity* DxfGo::entity() const { return file_ ? file_->entities().at(entityId_).get() : nullptr; }

// const File* GraphicObject::file() const { return gFile_; }

// const Curve& GraphicObject::path() const { return path; }

// const Curves& GraphicObject::curves() const { return fill; }

// Curve GraphicObject::line() const { return {}; }

// Curve GraphicObject::lineW() const { return {}; }

// Curve GraphicObject::polyLine() const { return {}; }

// Curves GraphicObject::polyLineW() const { return {}; }

// Curve GraphicObject::elipse() const { return path; }

// Curves GraphicObject::elipseW() const { return fill; }

// Curve GraphicObject::arc() const { return {}; }

// Curve GraphicObject::arcW() const { return {}; }

// Curve GraphicObject::polygon() const { return {}; }

// Curves GraphicObject::polygonWholes() const { return {}; }

// Curve GraphicObject::hole() const { return {}; }

// Curves GraphicObject::holes() const { return {}; }

// bool GraphicObject::positive() const { return {}; }

// bool GraphicObject::closed() const { return {}; }

// Curve& GraphicObject::rCurve() { return path; }

// Curves& GraphicObject::rCurves() { return fill; }

} // namespace Dxf
