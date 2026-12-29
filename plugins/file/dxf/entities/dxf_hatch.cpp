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
#include "dxf_hatch.h"

#include "dxf_ellipse.h"
#include "dxf_file.h"
#include "dxf_spline.h"
#include "geo/boolean.h"

#include <QPolygonF>

namespace Dxf {

void Hatch::parse(CodeData& code) {
    do {
        switch(code.code()) {
        case NumberOfBoundaryPaths: // 91 -- за ним петли, читаются целиком
            for(int n = code; n > 0; --n) readBoundaryPath();
            break;
        case ElevationPointZ: zRange.add(code); break;
        case NumberOfSeedPoints: // 98 -- точки затравки (10/20) не нужны
            for(int n = int(code) * 2; n > 0; --n) sp->nextCode();
            break;
        // Заголовок и узор штриховки: заливке не нужны.
        case SubclassMarker:
        case ElevationPointX:
        case ElevationPointY:
        case ExtrDirectionX:
        case ExtrDirectionY:
        case ExtrDirectionZ:
        case HatchPatternName:
        case SolidFillFlag:
        case PatternFillColor:
        case AssociativityFlag:
        case HatchStyle:
        case HatchPatternType:
        case HatchPatternAngle:
        case HatchPatternScaleOrSpacing:
        case HatchPatternDoubleFlag:
        case NumberOfPatternDefinitionLines:
        case PixelSize:
        case OffsetVector:
        case NumberOfDegenerateBoundaryPaths:
        case IndicatesSolidHatchOrGradient:
        case Zero:
        case RecordsColors:
        case NumberOfColors:
        case RotationAangleInRadiansForGradients:
        case GradientDefinition:
        case ColorTintValueUsedByDialogCode:
        case ReservedForFutureUse:
        case String:
        case 43: case 44: case 45: case 46: case 49: case 53: case 79: // линии узора
            break;
        default: Entity::parse(code); break;
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

std::optional<CodeData> Hatch::take(int code) const {
    const CodeData& next = sp->nextCode();
    if(next.code() == code) return std::optional<CodeData>{std::in_place, next};
    sp->prevCode();
    return std::nullopt;
}

double Hatch::takeNum(int code, double def) const {
    const auto data = take(code);
    return data ? double(*data) : def;
}

void Hatch::readBoundaryPath() {
    const auto flags = take(PathTypeFlag);
    if(!flags) throw DxfObj::tr("HATCH: boundary path expected, line %1").arg(sp->nextCode().line());
    Geo::Polyline loop;
    if(int(*flags) & Polyline) {
        const bool hasBulge = int(takeNum(72)) != 0;
        take(73); // замкнута ли -- контур штриховки замкнут всегда
        for(int n = takeNum(93); n > 0; --n) {
            const double x = takeNum(10);
            const double y = takeNum(20);
            const double bulge = hasBulge ? double(takeNum(42)) : 0.0;
            loop.emplace_back(QPointF{x, y}, bulge);
        }
    } else {
        for(int n = takeNum(NumberOfEdges); n > 0; --n) {
            const auto type = take(EdgeType);
            if(!type) throw DxfObj::tr("HATCH: edge type expected, line %1").arg(sp->nextCode().line());
            loop.append(readEdge(*type));
        }
    }
    // Ссылки на исходные объекты контура.
    for(int n = takeNum(NumberOfSourceBoundaryObjects); n > 0; --n)
        if(auto ref = take(ReferenceToSourceBoundaryObjects)) referencesToSourceBoundaryObject.emplace_back(ref->string());
    loop.close();
    loops.push_back(std::move(loop));
}

Geo::Polyline Hatch::readEdge(int edgeType) {
    auto point = [this](int codeX) {
        const double x = takeNum(codeX);
        const double y = takeNum(codeX + 10);
        return QPointF{x, y};
    };
    switch(edgeType) {
    case Line: {
        const QPointF p1 = point(10), p2 = point(11);
        return Geo::Polyline{Geo::Vertex{p1}, Geo::Vertex{p2}};
    }
    case CircularArc: {
        const QPointF center = point(10);
        const double radius = takeNum(40);
        const double a0 = takeNum(50);
        const double a1 = takeNum(51);
        const bool ccw = int(takeNum(73, 1)) != 0;
        // По часовой углы записаны зеркально: дуга идёт от -a0 к -a1.
        double sweep = std::fmod(a1 - a0, 360.0);
        if(sweep <= 0) sweep += 360.0;
        const double from = qDegreesToRadians(ccw ? a0 : -a0);
        const double theta = qDegreesToRadians(ccw ? sweep : -sweep);
        auto at = [&](double t) { return center + QPointF{std::cos(t), std::sin(t)} * radius; };
        if(std::abs(sweep) >= 360.0 - 1e-9) { // окружность -- две половины
            const double b = std::tan(theta / 8);
            return Geo::Polyline{Geo::Vertex{at(from), b}, Geo::Vertex{at(from + theta / 2), b}, Geo::Vertex{at(from + theta)}};
        }
        return Geo::Polyline{Geo::Vertex{at(from), std::tan(theta / 4)}, Geo::Vertex{at(from + theta)}};
    }
    case EllipticArc: {
        Ellipse ellipse{sp};
        ellipse.CenterPoint = point(10);
        ellipse.EndpointOfMajorAxis = point(11);
        ellipse.ratioOfMinorAxisToMajorAxis = takeNum(40);
        ellipse.startParameter = qDegreesToRadians(double(takeNum(50)));
        ellipse.endParameter = qDegreesToRadians(double(takeNum(51)));
        // По часовой -- зеркальная малая ось: точка параметра t та же, что у
        // параметра -t, как и записывает DXF.
        ellipse.fromBelow = int(takeNum(73, 1)) == 0;
        return ellipse.toGo().path;
    }
    case Spline: {
        Dxf::Spline spline{sp};
        spline.degreeOfTheSplineCurve = takeNum(94);
        const bool rational = int(takeNum(73)) != 0;
        const bool periodic = int(takeNum(74)) != 0;
        spline.splineFlag = periodic ? Dxf::Spline::Closed | Dxf::Spline::Periodic : 0;
        const int knots = takeNum(95);
        const int controls = takeNum(96);
        for(int i{}; i < knots; ++i) spline.KnotValues << double(takeNum(40));
        for(int i{}; i < controls; ++i) {
            spline.ControlPoints << point(10);
            if(auto w = take(42)) spline.Weights << double(*w);
        }
        while(auto w = take(42)) spline.Weights << double(*w); // веса отдельным блоком
        if(!rational) spline.Weights.clear();
        // 97 после управляющих точек -- число точек подгонки (R2010+), если за
        // ним идут сами точки, касательные, следующее ребро или 97 петли;
        // иначе это уже 97 петли (ссылки на исходные объекты).
        if(auto fit = take(97)) {
            const int next = sp->nextCode().code();
            sp->prevCode();
            if(next == 11 || next == 12 || next == 97 || next == EdgeType) {
                for(int i = *fit; i > 0; --i) spline.FitPoints << point(11);
            } else {
                sp->prevCode(); // вернуть и сам 97
            }
        }
        if(take(12)) take(22); // касательные -- не нужны
        if(take(13)) take(23);
        return spline.toGo().path;
    }
    default: throw DxfObj::tr("Unknown edge type in HATCH: %1").arg(edgeType);
    }
}

Entity::Type Hatch::type() const { return Type::HATCH; }

DxfGo Hatch::toGo() const {
    // Вложенность петель задаёт правило EvenOdd, как её и задаёт сам DXF.
    // Петля из двух вершин с прогибами -- окружность, не вырожденная.
    Geo::Polylines contours = loops;
    std::erase_if(contours, [](const Geo::Polyline& c) {
        return c.size() < 2 || (c.size() == 2 && r::all_of(c, [](const Geo::Vertex& v) { return qFuzzyIsNull(v.bulge); }));
    });
    if(contours.empty()) return {};
    return {id, {}, Geo::BooleanOp(Geo::ClipType_::Union, Geo::FillRule_::EvenOdd, contours)};
}

} // namespace Dxf
