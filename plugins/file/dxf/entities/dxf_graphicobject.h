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
#pragma once

#include "datastream.h"
// #include "dxf_entity.h"
#include "plugintypes.h"
#include <myclipper.h>

namespace Dxf {

class File;
struct Entity;

class DxfGo final : public ::GraphicObject {
    friend class File;
    friend class Plugin;

    friend QDataStream& operator<<(QDataStream& stream, const DxfGo& go);
    friend QDataStream& operator>>(QDataStream& stream, DxfGo& go);

    int entityId_{};
    //    Curve path_;
    File* file_ = nullptr;
    double rotationAngle_{};
    double scaleX_{1.0};
    double scaleY_{1.0};
    //    QPointF pos_;

public:
    DxfGo() = default;
    DxfGo(int entityId, const Curve& path, const Curves& curves);

    void setRotation(double rotationAngle);
    double rotationAngle() const;

    void setScale(double scaleX, double scaleY);
    std::tuple<double, double> scale() const;
    double scaleX() const;
    double scaleY() const;

    void setPos(QPointF pos);
    QPointF pos() const;

    const Entity* entity() const;
    size_t entityId() const;

    // GraphicObject interface

    //    const Curve& path() const /*override*/;
    //    const Curves& curves() const /*override*/;

    //    Curve line() const /*override*/;
    //    Curve lineW() const /*override*/;
    //    Curve polyLine() const /*override*/;
    //    Curves polyLineW() const /*override*/;
    //    Curve elipse() const /*override*/;
    //    Curves elipseW() const /*override*/;
    //    Curve arc() const /*override*/;
    //    Curve arcW() const /*override*/;
    //    Curve polygon() const /*override*/;
    //    Curves polygonWholes() const /*override*/;
    //    Curve hole() const /*override*/;
    //    Curves holes() const /*override*/;
    //    bool positive() const /*override*/;
    //    bool closed() const /*override*/;
    //    Curve& rCurve() /*override*/;
    //    Curves& rCurves() /*override*/;
};

} // namespace Dxf
