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
#include "model3d.h"
#include "rounding.h"
#include "viewpoint.h"

#include "geo/cancel.h"
#include "geo/util.h"
#include "utils.h"

#include <QCoreApplication>
#include <cmath>
#include <deque>
#include <map>
#include <ranges>

namespace M3d {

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

void Model::scale(double k) {
    for(QVector3D& v: verts) v *= float(k);
    for(Rim& rim: rims) {
        for(double& c: rim.center) c *= k;
        rim.radius *= k;
    }
    deflection *= k;
}

namespace {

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

Model::Extent Model::extent(View v) const {
    Extent extent{-std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
    for(const Face& face: faces)
        for(int i{}; i < face.size(); ++i) {
            const double w = toView(v, verts[size_t(face.v[i])]).w;
            extent.top = std::max(extent.top, w);
            extent.bottom = std::min(extent.bottom, w);
        }
    return extent;
}

Geo::Polygons Model::project(View v) const {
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

std::vector<Model::Level> Model::levels(View v) const {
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
        // нулевой ширины. А одна окружность, разбитая на разной высоте
        // по-разному, даёт серпики между хордами.
        const double thin = std::max(5e-4, deflection);
        std::erase_if(visible, [thin](const Geo::Polygon& p) { return p.area() < 1e-4 || p.area() < p.perimeter() * thin; });
        if(!visible.empty()) levels.push_back({height, unite(visible)});
        above |= flat;
    }
    return levels;
}

std::vector<Model::Wire> Model::wires(View view) const {
    // Грани, которые могут закрыть ребро: треугольники, видимые не с торца.
    struct Cover {
        std::array<ViewPoint, 3> p; // против часовой
        double kx, ky, k0;          // высота в точке: kx * x + ky * y + k0
        double top;
    };
    struct Edge {
        ViewPoint a, b;
    };
    constexpr double side = 2e-3; // насколько отступить от ребра, чтобы увидеть, закрыто ли рядом
    constexpr double grid = 1e4;  // точки ближе 1 / grid -- одна

    using Key = std::array<qint64, 2>;
    auto key = [](const ViewPoint& p) { return Key{std::llround(p.x * grid), std::llround(p.y * grid)}; };

    using Node = std::array<qint64, 3>;
    auto node = [](const ViewPoint& p) { return Node{std::llround(p.x * grid), std::llround(p.y * grid), std::llround(p.w / sameHeight)}; };

    // Куда от ребра уходят грани, которые на нём сошлись. Вершины у них могут
    // быть и свои, поэтому ребро узнаётся по месту, а не по номерам.
    std::map<std::pair<Node, Node>, std::vector<QVector3D>> joints;
    auto joint = [&](const ViewPoint& a, const ViewPoint& b) {
        auto na = node(a), nb = node(b);
        if(nb < na) std::swap(na, nb);
        return std::pair{na, nb};
    };
    auto vec = [](const ViewPoint& p) { return QVector3D{float(p.x), float(p.y), float(p.w)}; };
    for(const Face& face: faces) {
        const int n = face.size();
        for(int i{}; i < n; ++i) {
            const auto p = [&](int k) { return toView(view, verts[size_t(face.v[(i + k) % n])]); };
            const ViewPoint a = p(0), b = p(1);
            const QVector3D along = (vec(b) - vec(a)).normalized(), off = vec(p(2)) - vec(a);
            joints[joint(a, b)].push_back((off - along * QVector3D::dotProduct(off, along)).normalized());
        }
    }
    // Ребро триангуляции: грани по обе стороны продолжают друг друга -- лежат в
    // одной плоскости либо это соседние полоски скругления. Полоски, за которыми
    // поверхность уходит от зрителя, дают очертание, и оно остаётся.
    auto inner = [&](const ViewPoint& a, const ViewPoint& b) {
        const auto& off = joints.at(joint(a, b));
        if(off.size() != 2) return false; // край поверхности
        const float turn = -QVector3D::dotProduct(off[0], off[1]);
        if(turn > 0.99999f) return true;
        if(turn < 0.866f) return false; // излом круче 30 градусов
        const double dx = b.x - a.x, dy = b.y - a.y, length = std::hypot(dx, dy);
        auto side = [&](const QVector3D& d) { return (dx * d.y() - dy * d.x()) / length; };
        const double l = side(off[0]), r = side(off[1]);
        return std::min(l, r) < -1e-3 && std::max(l, r) > 1e-3;
    };

    std::vector<Cover> covers;
    std::map<std::pair<Key, Key>, Edge> edges; // проекция -> верхнее из совпавших в ней рёбер
    for(const Face& face: faces) {
        std::array<ViewPoint, 4> p;
        const int n = face.size();
        for(int i{}; i < n; ++i) p[i] = toView(view, verts[size_t(face.v[i])]);
        for(int i{}; i < n; ++i) {
            if(face.hidden >> i & 1) continue;
            Edge edge{p[i], p[(i + 1) % n]};
            auto ka = key(edge.a), kb = key(edge.b);
            if(ka == kb) continue; // ребро видно с торца
            if(inner(edge.a, edge.b)) continue;
            if(kb < ka) std::swap(ka, kb), std::swap(edge.a, edge.b);
            const auto [it, added] = edges.try_emplace({ka, kb}, edge);
            if(!added && it->second.a.w + it->second.b.w < edge.a.w + edge.b.w) it->second = edge;
        }
        for(int i{2}; i < n; ++i) {
            ViewPoint a = p[0], b = p[i - 1], c = p[i];
            double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if(std::abs(area) < 1e-9) continue;
            if(area < 0) std::swap(b, c), area = -area;
            const double kx = ((b.w - a.w) * (c.y - a.y) - (c.w - a.w) * (b.y - a.y)) / area;
            const double ky = ((c.w - a.w) * (b.x - a.x) - (b.w - a.w) * (c.x - a.x)) / area;
            covers.push_back({{a, b, c}, kx, ky, a.w - kx * a.x - ky * a.y, std::max({a.w, b.w, c.w})});
        }
    }
    if(edges.empty()) return {};

    // Сетка: в клетке -- грани, чей габарит её задевает.
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for(const Edge& e: edges | v::values)
        for(const ViewPoint& p: {e.a, e.b})
            x0 = std::min(x0, p.x), y0 = std::min(y0, p.y), x1 = std::max(x1, p.x), y1 = std::max(y1, p.y);
    const double cell = std::max(std::sqrt(std::max((x1 - x0) * (y1 - y0), 1e-6) / double(covers.size() + 1)), std::max(x1 - x0, y1 - y0) / 1024) + 1e-9;
    const int cols = int((x1 - x0) / cell) + 1, rows = int((y1 - y0) / cell) + 1;
    auto col = [&](double x) { return std::clamp(int((x - x0) / cell), 0, cols - 1); };
    auto row = [&](double y) { return std::clamp(int((y - y0) / cell), 0, rows - 1); };
    std::vector<std::vector<int>> cells(size_t(cols) * rows);
    for(int i{}; i < int(covers.size()); ++i) {
        const auto [xl, xh] = r::minmax(covers[i].p | v::transform(&ViewPoint::x));
        const auto [yl, yh] = r::minmax(covers[i].p | v::transform(&ViewPoint::y));
        for(int y = row(yl - side); y <= row(yh + side); ++y)
            for(int x = col(xl - side); x <= col(xh + side); ++x) cells[size_t(y) * cols + x].push_back(i);
    }

    using Span = std::pair<double, double>; // доля ребра от a до b
    auto merge = [](std::vector<Span>& spans) {
        r::sort(spans);
        std::vector<Span> merged;
        for(const Span& s: spans)
            if(merged.empty() || s.first > merged.back().second + 1e-7) merged.push_back(s);
            else merged.back().second = std::max(merged.back().second, s.second);
        spans = std::move(merged);
    };

    std::vector<Edge> visible;
    std::vector<int> stamp(covers.size(), -1), near;
    int number{};
    for(const Edge& e: edges | v::values) {
        if(!(number & 0xFF)) Geo::checkCancelled();
        const double dx = e.b.x - e.a.x, dy = e.b.y - e.a.y, length = std::hypot(dx, dy);

        near.clear();
        const auto [xl, xh] = std::minmax(e.a.x, e.b.x);
        for(int x = col(xl - side); x <= col(xh + side); ++x) {
            // Какую полосу по Y ребро проходит в этом столбце.
            double yl = std::min(e.a.y, e.b.y), yh = std::max(e.a.y, e.b.y);
            if(std::abs(dx) > cell) {
                const double k = dy / dx;
                const double ya = e.a.y + k * (std::clamp(x0 + x * cell, xl, xh) - e.a.x);
                const double yb = e.a.y + k * (std::clamp(x0 + (x + 1) * cell, xl, xh) - e.a.x);
                yl = std::min(ya, yb), yh = std::max(ya, yb);
            }
            for(int y = row(yl - side); y <= row(yh + side); ++y)
                for(int i: cells[size_t(y) * cols + x])
                    if(std::exchange(stamp[i], number) != number && covers[i].top > std::min(e.a.w, e.b.w) + side) near.push_back(i);
        }
        ++number;

        // Смотрим по обе стороны от ребра: оно закрыто там, где закрыто с обеих.
        // На самом ребре судить нельзя -- кромка верхней грани проходит ровно над
        // ребром дна, а шов двух граней ничего не открывает.
        std::array<std::vector<Span>, 2> hidden;
        for(int s{}; s < 2; ++s) {
            const double shift = s ? side : -side;
            const double ox = -dy / length * shift, oy = dx / length * shift;
            for(int i: near) {
                const Cover& c = covers[i];
                double from{}, to{1};
                // Оставить те t, где f0 + (f1 - f0) * t > 0.
                auto clip = [&](double f0, double f1) {
                    if(f0 <= 0.0 && f1 <= 0.0) to = -1;
                    else if(f0 <= 0.0) from = std::max(from, f0 / (f0 - f1));
                    else if(f1 <= 0.0) to = std::min(to, f0 / (f0 - f1));
                };
                for(int k{}; k < 3 && from < to; ++k) {
                    const ViewPoint &p = c.p[k], &q = c.p[(k + 1) % 3];
                    auto left = [&](const ViewPoint& t) { return (q.x - p.x) * (t.y + oy - p.y) - (q.y - p.y) * (t.x + ox - p.x); };
                    clip(left(e.a), left(e.b));
                }
                // Высота грани -- над самим ребром: собственные грани ребра,
                // даже крутые, его не закрывают.
                auto over = [&](const ViewPoint& t) { return c.kx * t.x + c.ky * t.y + c.k0 - t.w - side; };
                if(from < to) clip(over(e.a), over(e.b));
                if(from < to) hidden[s].emplace_back(from, to);
            }
            merge(hidden[s]);
        }

        std::vector<Span> closed;
        for(auto a = hidden[0].begin(), b = hidden[1].begin(); a != hidden[0].end() && b != hidden[1].end();) {
            const double from = std::max(a->first, b->first), to = std::min(a->second, b->second);
            if(from < to) closed.emplace_back(from, to);
            a->second < b->second ? ++a : ++b;
        }
        // Кромка, подвинутая вбок, сдвигает и точку отреза -- на ту же малость.
        const double least = std::min(4 * side / length, 0.5);
        auto at = [&](double t) { return ViewPoint{std::lerp(e.a.x, e.b.x, t), std::lerp(e.a.y, e.b.y, t), std::lerp(e.a.w, e.b.w, t)}; };
        double from{};
        for(const auto& [begin, end]: closed) {
            if(begin - from > least) visible.push_back({from ? at(from) : e.a, at(begin)});
            from = end;
        }
        if(1 - from > least) visible.push_back({from ? at(from) : e.a, e.b});
    }

    // Сцепить концами. На развилке -- туда, где поворот меньше: ход вдоль кромки
    // не сворачивает на диагональ грани. С высоты ломаная не сходит.
    auto level = [](const Edge& e) { return std::abs(e.a.w - e.b.w) <= sameHeight; };
    std::multimap<Node, int> ends;
    for(int i{}; i < int(visible.size()); ++i)
        ends.emplace(node(visible[i].a), i), ends.emplace(node(visible[i].b), i);
    std::vector<bool> used(visible.size());
    constexpr std::size_t longest = 512; // ломаная -- элемент сцены, без конца расти ей незачем
    std::vector<Wire> wires;
    for(int first{}; first < int(visible.size()); ++first) {
        if(used[first]) continue;
        used[first] = true;
        const bool flat = level(visible[first]);
        std::deque<ViewPoint> chain{visible[first].a, visible[first].b};
        for(bool forward: {true, false})
            while(chain.size() < longest) {
                const ViewPoint& tip = forward ? chain.back() : chain.front();
                const ViewPoint& prev = forward ? chain[chain.size() - 2] : chain[1];
                const QPointF dir = tip.flat() - prev.flat();
                int next{-1};
                double best{-2};
                ViewPoint target;
                const auto [begin, end] = ends.equal_range(node(tip));
                for(auto it = begin; it != end; ++it) {
                    const Edge& e = visible[it->second];
                    if(used[it->second] || level(e) != flat) continue;
                    const ViewPoint& to = node(e.a) == node(tip) ? e.b : e.a;
                    const QPointF d = to.flat() - tip.flat();
                    const double cosine = QPointF::dotProduct(dir, d) / (std::hypot(dir.x(), dir.y()) * std::hypot(d.x(), d.y()));
                    if(cosine > best) best = cosine, next = it->second, target = to;
                }
                if(next < 0) break;
                used[next] = true;
                forward ? chain.push_back(target) : chain.push_front(target);
            }
        Wire wire{.height = flat ? std::optional{chain.front().w} : std::nullopt, .path = {}};
        wire.path.reserve(chain.size());
        for(const ViewPoint& p: chain) wire.path.emplace_back(p.flat());
        wires.push_back(std::move(wire));
    }
    return wires;
}

double roundDepth(double depth) { return std::round(depth * 1e6) / 1e6; }

std::vector<Projection> Model::projections(uint8_t views, double topZero) const {
    std::vector<Projection> projections;
    for(int i{}; i < int(View::Count); ++i) {
        const auto view = View(i);
        if(!(views & viewBit(view))) continue;

        Geo::Polygons silhouette = project(view);
        if(silhouette.empty()) continue;
        const Rounding rounding{*this, view};
        rounding.apply(silhouette);

        const auto extent = this->extent(view);
        const double zero = view == View::Top ? topZero : extent.top;
        auto depthOf = [zero](double height) {
            const double depth = zero - height;
            return depth < -1e-6 ? std::numeric_limits<double>::quiet_NaN() : roundDepth(std::max(depth, 0.0));
        };

        Projection& p = projections.emplace_back(view, viewName(view), viewColor(view), std::move(silhouette), depthOf(extent.bottom));
        for(Wire& wire: wires(view)) {
            rounding.apply(wire.path);
            p.lines.emplace_back(wire.height ? depthOf(*wire.height) : std::numeric_limits<double>::quiet_NaN(), std::move(wire.path));
        }
        for(Level& level: levels(view)) {
            rounding.apply(level.region);
            const double depth = depthOf(level.height);
            // Чем глубже, тем темнее.
            const double share = extent.height() > 0 ? (extent.top - level.height) / extent.height() : 0.0;
            p.floors.emplace_back(u"%1 %2"_s.arg(p.name).arg(std::isnan(depth) ? level.height : depth, 0, 'f', 3),
                p.color.lighter(int(140 - 80 * share)), depth, std::move(level.region));
        }

        const QRectF rect = p.silhouette.boundingRect();
        qInfo("%s - %zu contours, %g x %g x %g mm, %zu wires, %zu levels",
            qPrintable(p.name), p.silhouette.size(),
            rect.width(), rect.height(), extent.height(), p.lines.size(), p.floors.size());
    }
    return projections;
}

} // namespace M3d
