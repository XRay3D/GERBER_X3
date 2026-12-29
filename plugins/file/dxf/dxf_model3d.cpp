/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 11, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_model3d.h"

#include "entities/dxf_face3d.h"
#include "entities/dxf_polyline.h"

#include "geo/cancel.h"
#include "geo/util.h"

#include <QCoreApplication>
#include <cmath>
#include <ranges>

namespace Dxf {

QString viewName(View v) {
    switch(v) {
    case View::Top   : return QCoreApplication::translate("Dxf", "3D Top (XY)");
    case View::Bottom: return QCoreApplication::translate("Dxf", "3D Bottom (XY)");
    case View::Front : return QCoreApplication::translate("Dxf", "3D Front (XZ)");
    case View::Back  : return QCoreApplication::translate("Dxf", "3D Back (XZ)");
    case View::Right : return QCoreApplication::translate("Dxf", "3D Right (YZ)");
    case View::Left  : return QCoreApplication::translate("Dxf", "3D Left (YZ)");
    default          : return {};
    }
}

QColor viewColor(View v) {
    switch(v) {
    case View::Top   : return {0x4C, 0xAF, 0x50};
    case View::Bottom: return {0x2E, 0x7D, 0x32};
    case View::Front : return {0x21, 0x96, 0xF3};
    case View::Back  : return {0x15, 0x65, 0xC0};
    case View::Right : return {0xFF, 0x98, 0x00};
    case View::Left  : return {0xE6, 0x51, 0x00};
    default          : return Qt::gray;
    }
}

void Model3D::addPolyLine(const PolyLine& pl) {
    // Записи координат и записи граней лежат в одном списке VERTEX вперемешку;
    // индексы граней (коды 71..74) — 1-based по списку координат этой полилинии.
    const int base = int(verts.size());

    for(const Vertex& v: pl.polyLine)
        if(!v.isFace()) verts.push_back(v.point3D());

    const int count = int(verts.size()) - base;
    if(!count) return;

    if(pl.polylineFlags & PolyLine::PolyfaceMesh) {
        for(const Vertex& v: pl.polyLine) {
            if(!v.isFace()) continue;
            Face face{{-1, -1, -1, -1}};
            int n{};
            for(int i: v.faceIndex) {
                // Знак — признак скрытого ребра, на силуэт не влияет.
                const int idx = std::abs(i) - 1;
                if(!i || idx >= count) continue;
                // Треугольник AutoCAD часто пишет как четырёхугольник с
                // повтором: ребро нулевой длины уступает место следующему.
                if(n && face.v[n - 1] == base + idx) --n;
                face.v[n] = base + idx;
                face.hidden &= ~(1 << n);
                if(i < 0) face.hidden |= 1 << n;
                ++n;
            }
            if(n >= 3) faces.push_back(face);
        }
    } else if(pl.polylineFlags & PolyLine::_3DPolygonMesh) {
        // Регулярная сетка M×N, вершины идут по строкам.
        const int m = pl.vertexCountM, n = pl.vertexCountN;
        if(m < 2 || n < 2 || m * n != count) {
            qWarning("Dxf: polygon mesh %dx%d != %d vertices, skipped", m, n, count);
            return;
        }
        const bool closedM = pl.polylineFlags & PolyLine::ClosedPolyline;
        const bool closedN = pl.polylineFlags & PolyLine::ClosedInN;
        auto at = [&](int i, int j) { return base + (i % m) * n + (j % n); };
        for(int i{}; i < (closedM ? m : m - 1); ++i)
            for(int j{}; j < (closedN ? n : n - 1); ++j)
                faces.push_back({{at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)}});
    }
}

void Model3D::addFace3D(const Face3D& face) {
    const int base = int(verts.size());
    const QPointF corner[4]{face.firstCorner, face.secondCorner, face.thirdCorner, face.fourthCorner};
    for(int i{}; i < 4; ++i)
        verts.emplace_back(float(corner[i].x()), float(corner[i].y()), float(face.cornerZ[i]));
    // Вырожденный четвёртый угол (треугольная грань) — совпадает с третьим.
    const bool tri = verts[base + 3] == verts[base + 2];
    // У треугольной третье ребро -- нулевой длины, замыкает её четвёртое.
    uint8_t hidden = face.invisibleEdgeFlags & 0xF;
    if(tri) hidden = (hidden & 0b11) | (hidden & 0b1000) >> 1;
    faces.push_back({{base, base + 1, base + 2, tri ? -1 : base + 3}, hidden});
}

void Model3D::scale(double k) {
    for(QVector3D& v: verts) v *= float(k);
}

namespace {

// Точка в координатах вида: x, y -- плоскость вида, w -- к зрителю.
struct ViewPoint {
    double x{}, y{}, w{};
    QPointF flat() const { return {x, y}; }
};

// Оси подобраны так, чтобы вид читался «снаружи» детали, поэтому у обратных
// видов первая ось зеркалится.
ViewPoint toView(View v, const QVector3D& p) {
    switch(v) {
    case View::Top   : return {p.x(), p.y(), p.z()};
    case View::Bottom: return {-p.x(), p.y(), -p.z()};
    case View::Front : return {p.x(), p.z(), -p.y()};
    case View::Back  : return {-p.x(), p.z(), p.y()};
    case View::Right : return {p.y(), p.z(), p.x()};
    case View::Left  : return {-p.y(), p.z(), -p.x()};
    default          : return {};
    }
}

using ViewFace = std::vector<ViewPoint>;

// Ближе этого высоты -- одна и та же, мм.
constexpr double sameHeight = 1e-3;

std::pair<double, double> heights(const ViewFace& face) {
    const auto [low, high] = r::minmax(face | v::transform(&ViewPoint::w));
    return {low, high};
}

// Проекция грани -- телом. Возвращает false, если тела нет: грань видна с ребра
// или вырождена.
bool addBody(std::vector<Geo::Polygon>& bodies, const ViewFace& face) {
    Geo::Polyline path;
    path.reserve(face.size());
    for(const ViewPoint& p: face)
        if(path.empty() || QPointF{path.back()} != p.flat()) path.emplace_back(p.flat());
    if(path.size() < 3) return false;
    path.close(); // снимет и повтор первой точки в конце
    if(path.size() < 3) return false;
    // Внешняя граница полигона обходится против часовой стрелки; грань,
    // повёрнутая к нам изнанкой, приходит по часовой -- разворачиваем,
    // иначе она вычтется из соседних вместо объединения с ними.
    const double area = path.signedArea();
    if(qFuzzyIsNull(area)) return false;
    if(area < 0) path.reverse();
    // Вырожденные и самокасающиеся грани точный домен не берёт -- отсев
    // здесь, а не внутри, чтобы не терять остальные молча.
    if(!Geo::isExactContour(path)) return false;
    bodies.emplace_back(path);
    return true;
}

// Объединение деревом слияний и в несколько потоков: граней в сети бывают
// десятки тысяч, и цепочка из стольких же точных операций не поднялась бы.
Geo::Polygons unite(const std::vector<Geo::Polygon>& bodies) {
    return bodies.empty() ? Geo::Polygons{} : Geo::Polygons{std::span<const Geo::Polygon>{bodies}};
}

// Часть выпуклой грани выше высоты w (above) либо ниже её.
ViewFace cut(const ViewFace& face, double w, bool above) {
    ViewFace result;
    for(std::size_t i{}; i < face.size(); ++i) {
        const ViewPoint &a = face[i], &b = face[(i + 1) % face.size()];
        const double da = above ? a.w - w : w - a.w, db = above ? b.w - w : w - b.w;
        if(da >= 0.0) result.push_back(a);
        if((da > 0.0 && db < 0.0) || (da < 0.0 && db > 0.0)) {
            const double t = da / (da - db);
            result.push_back({std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), w});
        }
    }
    return result;
}

} // namespace

Model3D::Extent Model3D::extent(View v) const {
    Extent extent{-std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    for(const Face& face: faces)
        for(int i{}; i < face.size(); ++i) {
            const double w = toView(v, verts[size_t(face.v[i])]).w;
            extent.top = std::max(extent.top, w);
            extent.bottom = std::min(extent.bottom, w);
        }
    return extent;
}

Geo::Polygons Model3D::project(View v) const {
    std::vector<Geo::Polygon> bodies;
    bodies.reserve(faces.size());
    ViewFace points;
    for(const Face& face: faces) {
        points.clear();
        for(int i{}; i < face.size(); ++i) points.push_back(toView(v, verts[size_t(face.v[i])]));
        addBody(bodies, points);
    }
    return unite(bodies);
}

std::vector<Model3D::Level> Model3D::levels(View v) const {
    struct Flat {
        double height;
        ViewFace face;
    };
    std::vector<Flat> flats;
    std::vector<ViewFace> slopes;
    for(const Face& face: faces) {
        ViewFace points;
        for(int i{}; i < face.size(); ++i) points.push_back(toView(v, verts[size_t(face.v[i])]));
        const auto [low, high] = heights(points);
        if(high - low <= sameHeight) {
            flats.push_back({high, std::move(points)});
        } else if(points.size() == 4) { // четыре точки могут не лежать в плоскости
            slopes.push_back({points[0], points[1], points[2]});
            slopes.push_back({points[0], points[2], points[3]});
        } else
            slopes.push_back(std::move(points));
    }
    r::sort(flats, r::greater{}, &Flat::height);

    std::vector<Level> levels;
    Geo::Polygons above;                                       // всё, что выше текущей высоты
    double ceiling = std::numeric_limits<double>::infinity(); // до которой above уже собрано
    for(auto it = flats.begin(); it != flats.end();) {
        Geo::checkCancelled();
        const double height = it->height;
        std::vector<Geo::Polygon> bodies;
        double floor = height;
        for(; it != flats.end() && floor - it->height <= sameHeight; ++it) {
            floor = it->height;
            addBody(bodies, it->face);
        }
        // Наклонные грани между прошлой высотой и этой.
        std::vector<Geo::Polygon> covers;
        for(const ViewFace& slope: slopes) {
            const auto [low, high] = heights(slope);
            if(high <= height + sameHeight || low >= ceiling) continue;
            ViewFace part = low < height ? cut(slope, height, true) : slope;
            if(high > ceiling) part = cut(part, ceiling, false);
            addBody(covers, part);
        }
        above |= unite(covers);
        ceiling = height;

        const Geo::Polygons flat = unite(bodies);
        std::vector<Geo::Polygon> visible = (flat - above).all();
        // Стык граней сходится лишь до округления координат -- оттуда лоскуты
        // нулевой ширины.
        std::erase_if(visible, [](const Geo::Polygon& p) { return p.area() < 1e-4 || p.area() < p.perimeter() * 5e-4; });
        if(!visible.empty()) levels.push_back({height, unite(visible)});
        above |= flat;
    }
    return levels;
}

} // namespace Dxf
