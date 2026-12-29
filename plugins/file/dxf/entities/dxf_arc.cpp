/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_arc.h"
#include "dxf_insert.h"
#include "section/dxf_blocks.h"
#include "section/dxf_entities.h"
#include "settings.h"
#include <QGraphicsEllipseItem>
#include <cmath>

#include <QPainter>

namespace Dxf {

void Arc::parse(CodeData& code) {
    do {
        switch(static_cast<DataEnum>(code.code())) {
        case SubclassMarker     : break;
        case Thickness          : thickness = code; break;
        case CenterPointX       : centerPoint.rx() = code; break;
        case CenterPointY       : centerPoint.ry() = code; break;
        case CenterPointZ       : zRange.add(code); break;
        case Radius             : radius = code; break;
        case StartAngle         : startAngle = code; break;
        case EndAngle           : endAngle = code; break;
        case ExtrusionDirectionX: break;
        case ExtrusionDirectionY: break;
        case ExtrusionDirectionZ: extrusionZ = code; break;
        default                 : Entity::parse(code);
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

Entity::Type Arc::type() const { return Type::ARC; }

DxfGo Arc::toGo() const {
    // По спецификации DXF дуга ARC всегда идёт против часовой стрелки (Ccw) от
    // startAngle к endAngle, независимо от величины дуги -- размах здесь не
    // вычисляется по кратчайшему углу, а берётся согласно спецификации.
    const double a1 = qDegreesToRadians(startAngle);
    double sweep = qDegreesToRadians(endAngle) - a1;
    // Не циклом: прибавка к огромному числу его не меняет, и цикл не кончился бы.
    if(sweep <= 0.0)
        sweep = std::fmod(sweep, 2.0 * pi) + 2.0 * pi;
    else if(sweep > 2.0 * pi + 1.0e-9) // углы записаны с лишними оборотами
        sweep = std::fmod(sweep, 2.0 * pi);

    // Geo::arc режет размах на куски не длиннее полуокружности: прогиб
    // почти полного оборота уходит в бесконечность.
    Geo::Polyline curve = Geo::arc(centerPoint, radius, a1, sweep);

    DxfGo go{id, std::move(curve)};
    return go;
    return {};
}

} // namespace Dxf
