/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_spline.h"

#include "geo/mapping.h"
#include "geo/util.h"

#include <QVarLengthArray>
#include <algorithm>
#include <cmath>

namespace Dxf {

void Spline::parse(CodeData& code) {
    do {
        switch(static_cast<DataEnum>(code.code())) {
        case SubclassMarker        : break;                                // 100
        case ExtrusionDirectionX   : break;                                // 210
        case ExtrusionDirectionY   : break;                                // 220
        case ExtrusionDirectionZ   : break;                                // 230
        case SplineFlag            : splineFlag = code; break;             // 70
        case DegreeOfTheSplineCurve: degreeOfTheSplineCurve = code; break; // 71
        case NumberOfKnots:                                                // 72
            numberOfKnots = code;
            KnotValues.reserve(numberOfKnots);
            break;
        case NumberOfControlPoints: // 73
            numberOfControlPoints = code;
            ControlPoints.reserve(numberOfControlPoints);
            break;
        case NumberOfFitPoints: // 74
            numberOfFitPoints = code;
            FitPoints.reserve(numberOfFitPoints);
            break;
        case KnotTolerance        : knotTolerance = code; break;         // 42
        case ControlPointTolerance: controlPointTolerance = code; break; // 43
        case FitTolerance         : fitTolerance = code; break;          // 44
        case StartTangentX        : StartTangent.setX(code); break;      // 12
        case StartTangentY        : StartTangent.setY(code); break;      // 22
        case StartTangentZ        : break;                               // 32
        case EndTangentX          : EndTangent.setX(code); break;        // 13
        case EndTangentY          : EndTangent.setY(code); break;        // 23
        case EndTangentZ          : break;                               // 33
        case KnotValue            : KnotValues << double(code); break;   // 40
        case Weight               : Weights << double(code); break;                     // 41, одна запись на управляющую точку
        case ControlPointsX:                                             // 10
            ControlPoints.resize(ControlPoints.size() + 1);
            ControlPoints.last().setX(code);
            break;
        case ControlPointsY: // 20
            if(ControlPoints.size()) ControlPoints.last().setY(code);
            break;
        case ControlPointsZ: zRange.add(code); break;                                  // 30
        case FitPointsX:                                             // 11
            FitPoints.resize(FitPoints.size() + 1);
            FitPoints.last().setX(code);
            break;
        case FitPointsY: // 21
            if(FitPoints.size()) FitPoints.last().setY(code);
            break;
        case FitPointsZ: zRange.add(code); break;                              // 31
        default        : Entity::parse(code);
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

Entity::Type Spline::type() const { return Type::SPLINE; }

namespace {

// Точка рациональной B-сплайн кривой (NURBS) степени p на промежутке узлов
// [U[k], U[k + 1]] -- схема де Бура. Промежуток задаёт вызывающий: на обоих его
// концах это один и тот же многочлен, и конец кривой не нужно огибать.
QPointF nurbsPoint(double u, int k, int p, const QVector<double>& U, const QPolygonF& ctrl, const QVector<double>& weights) {
    struct Homogeneous {
        double x, y, w;
    };
    QVarLengthArray<Homogeneous, 8> d(p + 1);
    for(int j{}; j <= p; ++j) {
        const int i = k - p + j;
        d[j] = {ctrl[i].x() * weights[i], ctrl[i].y() * weights[i], weights[i]};
    }
    for(int r{1}; r <= p; ++r)
        for(int j{p}; j >= r; --j) {
            const int i = k - p + j;
            // Узлы не убывают, а промежуток непуст -- знаменатель положителен.
            const double a = (u - U[i]) / (U[i + p + 1 - r] - U[i]);
            d[j].x = std::lerp(d[j - 1].x, d[j].x, a);
            d[j].y = std::lerp(d[j - 1].y, d[j].y, a);
            d[j].w = std::lerp(d[j - 1].w, d[j].w, a);
        }
    if(qFuzzyIsNull(d[p].w)) return ctrl[k];
    return {d[p].x / d[p].w, d[p].y / d[p].w};
}

} // namespace

DxfGo Spline::toGo() const {
    const int degree = degreeOfTheSplineCurve;
    const bool haveNurbs = degree > 0
        && ControlPoints.size() > degree
        && KnotValues.size() == ControlPoints.size() + degree + 1
        && std::ranges::is_sorted(KnotValues);

    Geo::Polyline curve;
    const bool closed = (splineFlag & Closed) != 0;

    if(haveNurbs) {
        QVector<double> weights = Weights;
        if(weights.size() != ControlPoints.size())
            weights = QVector<double>(ControlPoints.size(), 1.0); // группа 41 отсутствует -> все веса 1 (не рациональный сплайн)

        // Блок с кривой могут вставить с увеличением, поэтому допуск мельче
        // обычного, если мелка она сама: в готовом чертеже он вырос бы вместе с ней.
        const QRectF bounds = ControlPoints.boundingRect();
        const double tolerance = std::min(Geo::mappingTolerance, 1.0e-4 * std::hypot(bounds.width(), bounds.height()));

        // Кривая живёт на [U[p], U[n]]: у периодического сплайна узлы идут и
        // дальше, но там базисных функций не хватает и точки уходят с кривой.
        // Излом и разрыв возможны только в узлах -- каждый промежуток между
        // ними подгоняется дугами отдельно.
        const double minSpan = (KnotValues[ControlPoints.size()] - KnotValues[degree]) * 1.0e-9;
        for(int k{degree}; k < ControlPoints.size(); ++k) {
            if(KnotValues[k + 1] - KnotValues[k] <= minSpan) continue;
            const Geo::Polyline span = Geo::fitted([&](double u) { return nurbsPoint(u, k, degree, KnotValues, ControlPoints, weights); },
                KnotValues[k], KnotValues[k + 1], tolerance);
            // Узел полной кратности рвёт кривую -- края соединяет прямая.
            if(!curve.empty() && Geo::distance(curve.back(), span.front()) > Geo::exitWeldTolerance)
                curve.emplace_back(span.front());
            curve.append(span);
        }
        if(curve.size() < 2) return {};
        // Концы замкнутой кривой сходятся с погрешностью счёта; одинаковыми их
        // узнает close().
        if(closed && Geo::distance(curve.front(), curve.back()) <= Geo::exitWeldTolerance)
            curve.back() = curve.front();
    } else if(FitPoints.size() >= 2) {
        qWarning("Spline: no valid control-point/knot data, falling back to a polyline through fit points");
        for(const QPointF& p: FitPoints) curve.emplace_back(p);
    } else if(ControlPoints.size() >= 2) {
        qWarning("Spline: no valid knot vector, falling back to a polyline through control points");
        for(const QPointF& p: ControlPoints) curve.emplace_back(p);
    } else {
        return {};
    }

    if(closed) {
        curve.close();
        DxfGo go{id, Geo::Polyline{curve}, Geo::Polygons{Geo::Polylines{std::move(curve)}}};
        go.type = DxfGo::Type(DxfGo::FlDrawn | DxfGo::FlStamp | DxfGo::PolyLine);
        return go;
    }

    DxfGo go{id, std::move(curve)};
    go.type = DxfGo::Type(DxfGo::FlDrawn | DxfGo::PolyLine);
    return go;
}

} // namespace Dxf

#include "moc_dxf_spline.cpp"
