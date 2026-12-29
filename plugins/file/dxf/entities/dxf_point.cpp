/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_point.h"
#include "dxf_file.h"

namespace Dxf {

void Point::parse(Dxf::CodeData& code) {
    do {
        switch(static_cast<DataEnum>(code.code())) {
        case SubclassMarker          : break;
        case Thickness               : thickness = code; break;
        case PointX                  : point.rx() = code; break;
        case PointY                  : point.ry() = code; break;
        case PointZ                  : zRange.add(code); break;
        case ExtrusionDirectionX     :
        case ExtrusionDirectionY     :
        case ExtrusionDirectionZ     : break;
        case AngleOfTheXZxisForTheUCS: break;
        default                      : Entity::parse(code);
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

Entity::Type Point::type() const { return POINT; }

// Размер -- $PDSIZE чертежа, если он задан числом (> 0); ноль и проценты
// экрана (< 0) смысла на плате не имеют -- тогда 1 мм. В единицах чертежа:
// в мм всё пересчитает File::applyUnits.
DxfGo Point::toGo() const {
    File* file = sp->file;
    double size = 1.0 / file->unitsToMm();
    if(auto var = file->header().find(u"$PDSIZE"_s); var != file->header().end())
        if(auto code = var->second.find(40); code != var->second.end() && code->second.toDouble() > 0)
            size = code->second.toDouble();

    if(file->settings().pointStyle == SettingsData::PointDot) {
        Geo::Polyline circle = Geo::circle(size, point);
        DxfGo go{id, Geo::Polyline{circle}, Geo::Polygons{Geo::Polylines{std::move(circle)}}};
        go.raw = size;
        go.name = layerName;
        go.type = DxfGo::Type(DxfGo::FlStamp | DxfGo::Circle);
        go.GraphicObject::pos = point;
        return go;
    }
    // Крестик одним путём: горизонталь, назад к центру, вертикаль.
    const double h = size / 2;
    DxfGo go{id, Geo::Polyline{
        Geo::Vertex{point - QPointF{h, 0}}, Geo::Vertex{point + QPointF{h, 0}}, Geo::Vertex{point},
        Geo::Vertex{point + QPointF{0, h}}, Geo::Vertex{point - QPointF{0, h}},
    }};
    go.GraphicObject::pos = point;
    return go;
}

} // namespace Dxf
