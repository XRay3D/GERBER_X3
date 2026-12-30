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
#include "dxf_polyline.h"
#include "dxf_width.h"

#include "geo/boolean.h"
#include "gi_dbg.h"
#include <QPainterPath>

namespace Dxf {

void PolyLine::parse(CodeData& code) {
    do {
        if(!code.isMark(u"VERTEX")) {
            code = sp->nextCode();
            switch(code.code()) {
            case StartWidth  : startWidth = code; break;
            case EndWidth    : endWidth = code; break;
            case PolylineFlag: polylineFlags = code; break;
            case VertexCountM: vertexCountM = code; break;
            case VertexCountN: vertexCountN = code; break;
            case DummyZ      : zRange.add(code); break;
            case ExtrusionDirectionZ: extrusionZ = code; break;
            default          : Entity::parse(code);
            }
        } else {
            polyLine.emplace_back(sp).parse(code);
        }
        // Любая другая метка -- полилиния без SEQEND, дальше чужой элемент.
    } while(code.code() != 0 || code.isMark(u"VERTEX"));
    if(!code.isMark(u"SEQEND")) {
        qWarning() << u"DXF: POLYLINE without SEQEND, line"_s << code.line();
        return;
    }
    do {
        code = sp->nextCode();
        Entity::parse(code);
    } while(code.code() != 0);
}

Entity::Type PolyLine::type() const { return Type::POLYLINE; }

bool PolyLine::is3D() const {
    if(polylineFlags & (_3DPolyline | _3DPolygonMesh | PolyfaceMesh))
        return true;
    return r::any_of(polyLine, [](const Vertex& v) { return !qFuzzyIsNull(v.z); });
}

// Отметка плоской полилинии -- своя (код 30); вершины её повторяют либо пишут
// ноль. У 3D-полилинии она только в вершинах.
std::optional<double> PolyLine::elevation() const {
    ZRange vertices;
    for(const Vertex& v: polyLine) vertices.add(v.z);
    if(vertices.isFlat() && (polylineFlags & _3DPolyline || !qFuzzyIsNull(vertices.min))) return extrusionZ < 0.0 ? -vertices.min : vertices.min;
    return vertices.isFlat() ? Entity::elevation() : std::nullopt;
}

DxfGo PolyLine::toGo() const {
    // Сети рисуются не как контур: их геометрия собирается в M3d::Model файла
    // и превращается в проекционные слои. См. dxf_model3d.h.
    if(isMesh()) return {};

#if 1
    // Прогиб POLYLINE и прогиб Geo::Polyline -- одно и то же и лежат на одной и той же
    // (начальной) вершине сегмента, так что переводить нечего.
    Geo::Polyline path{
        std::from_range,
        polyLine | v::transform([](const Vertex& v) { return Geo::Vertex{v, v.bulge}; }),
    };

    if(polylineFlags & ClosedPolyline) path.close();
    // Ширины POLYLINE (40/41) -- умолчание для вершин без своих.
    const double width = polylineWidth(0.0,
        polyLine | v::take(path.isClosed() || polyLine.empty() ? polyLine.size() : polyLine.size() - 1)
            | v::transform([this](const Vertex& v) {
            return std::pair{v.startWidth < 0 ? startWidth : v.startWidth, v.endWidth < 0 ? endWidth : v.endWidth};
        }),
        id);
    path.width = width;

    // QTransform m;
    // m.scale(u, u);
    // QPainterPath path2;

    // // new Gi::Debug{path, Qt::yellow};

    // for(auto& polyLine: path.toSubpathPolygons(m))
    //     path2.addPolygon(polyLine);
    // QTransform m2;
    // m2.scale(d, d);
    // auto polygon(path2.toSubpathPolygons(m2));

    // Even-odd, а не канон Geo::Polygons: ориентация обхода в DXF произвольна,
    // и контур, обойдённый по часовой, читался бы как пустота -- заливка
    // выходила пустой.
    // Как LWPOLYLINE: замкнутая -- тело (с шириной ещё и полоса), открытая
    // с шириной -- штрих.
    Geo::Polygons fill = polylineFill(path, width);
    return DxfGo{id, std::move(path), std::move(fill)};
#else // TODO direct construct path

    if(startWidth || endWidth)
        qWarning("TODO startWidth | endWidth");

    if(polylineFlags & ClosedPolyline
        && polyLine.size() == 2
        && qFuzzyCompare(polyLine.front().bulge, 1.)
        && qFuzzyCompare(polyLine.back().bulge, 1.)) {
        ::Point center = ~((polyLine.front().point() + polyLine.back()) / 2);

        DxfGo go{
            id,
            CirclePath((length(polyLine.front(), polyLine.back())) * uScale, center),
            {CirclePath((length(polyLine.front(), polyLine.back()) /*+ constantWidth*/) * uScale, center)},
        };

        go.GraphicObject::pos = center;
        go.type = DxfGo::Type{DxfGo::FlStamp | DxfGo::Circle};
        go.name = u"id|LwPolyline/Circle"_s;
        return go;
    }

    ::Path path;

    enum InterpolationMode {
        Linear = 1,
        ClockwiseCircular = 2,
        CounterClockwiseCircular = 3
    };

    static auto constructArc = [](::Point center, int dir, double radius, double start, double stop) {
        auto arcPath = arc(center, radius, start, stop, dir);
        // Последняя точка в вычисленной дуге может иметь числовые ошибки.
        // Точной конечной точкой является указанная (x, y). Замена.
        // if(arcPath.size()) arcPath.back() = state_.curPos();
        // else arcPath.emplace_back(state_.curPos());
        // SetC(arcPath.back(), center);
        return arcPath;
    };
    auto addSeg = [&path](const Vertex& source, const Vertex& target) {
        auto [center, asource, atarget, radius] = bulgeToArc(source, target, source.bulge);

        // radius = GetRadius(source, target, bulge);

        constexpr auto square = +[](double val) { return val * val; };

        const double common = (1 - square(source.bulge)) / (4 * source.bulge);
    #if 0
        QPointF center{(source.point() + target) / 2 + common * (source.point() - target)};

        const double cx = ((source.x + target.x) / 2) + common * (source.y - target.y);
        const double cy = ((source.y + target.y) / 2) + common * (target.x - source.x);
        const double sqr_bulge = square(source.bulge);
        const double sqr_rad = square(length(source, target)) * (1 / sqr_bulge + 2 + sqr_bulge) / 16;
        const double radius = std::sqrt(sqr_rad);

        QLineF ls{center, source};
        // const double r = ls.length();
        double asource = ls.angle();
        double atarget = ls.angleTo(QLineF{center, target});
        double span = atarget;
        atarget = asource + span;
center=QPointF{cx, cy};
    #endif
        // if(source.bulge > 0.) span = span - 360.;

        if(path.empty())
            path.emplace_back(~source);

        if(qFuzzyIsNull(source.bulge)) {
            path.emplace_back(~target);
            return;
        }

        // auto [c, a1, a2, r] = bulgeToArc(source, target, source.bulge);

        int dir = source.bulge > 0 //^ Area(Path{~center, ~source, ~target}) < 0
            ? CounterClockwiseCircular
            : ClockwiseCircular;

        if(Area(Path{~center, ~source, ~target}) > 0 && dir == ClockwiseCircular)
            std::swap(asource, atarget);

        ::Path arcPath = constructArc(~center, dir, radius * uScale, asource, atarget /*-qDegreesToRadians(asource), -qDegreesToRadians(atarget)*/);

        // if(Area(Path{~center, ~source, ~target}) < 0 && dir == CounterClockwiseCircular)
        //     r::reverse(arcPath);

        arcPath.front() = ~source;
        arcPath.back() = ~target;
        path.append_range(arcPath);
    };

    for(auto&& [from, to]: polyLine | v::pairwise)
        addSeg(from, to);

    if(polylineFlags & ClosedPolyline)
        addSeg(polyLine.back(), polyLine.front());

    // r::for_each(path, SetCSelf);

    // Paths paths = Inflate64({path}, constantWidth * uScale, cl::JoinType::Round, cl::EndType::Round, 2.0, uScale / 1000);

    // Gi::Debug(paths, Qt::red);

    DxfGo go; //{id, path, {/*paths*/}}; // return {id, ~p.value(0), paths};

    if(polylineFlags & ClosedPolyline && 0) // FIXME
        go = {id, path, {path}};
    else
        go = {id, path, {}};

    go.type = DxfGo::Type(DxfGo::FlDrawn | DxfGo::PolyLine);
    return go;
#endif
}

} // namespace Dxf
