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

#include "geo/boolean.h"
#include "geo/cancel.h"
#include "geo/util.h"
#include "utils.h"

#include <QCoreApplication>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <deque>
#include <map>
#include <mutex>
#include <ranges>
#include <thread>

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

// Объединение проекций граней. Точная операция над каждой гранью порознь дорога,
// а граней бывают сотни тысяч, поэтому сперва соседние складываются в лоскуты:
// общее ребро, пройденное навстречу, пропадает, и у лоскута остаётся граница.
//
// Граница верна, пока лоскут не заходит сам на себя (виток резьбы). Проверяет
// это площадь: у лоскута без нахлёста она равна сумме площадей граней. Лоскут с
// нахлёстом делится пополам по высоте.
class Union {
    using Corner = std::array<double, 3>;
    struct Hash {
        size_t operator()(const Corner& c) const {
            size_t h{};
            for(double v: c) h = (h ^ std::hash<double>{}(v)) * 0x9E3779B97F4A7C15ull;
            return h ^ h >> 32;
        }
    };
    struct Tile {
        std::vector<int> corners; // против часовой
        double area, height;
    };
    std::unordered_map<Corner, int, Hash> ids_;
    std::vector<QPointF> points_;
    std::vector<Tile> tiles_;
    std::vector<Geo::Polygon> bodies_;

    static quint64 edge(int a, int b) { return quint64(a) << 32 | quint32(b); }

    // Лоскуты: грани, связанные рёбрами, пройденными навстречу.
    std::vector<std::vector<int>> patches(const std::vector<int>& tiles) const {
        std::unordered_multimap<quint64, int> edges;
        edges.reserve(tiles.size() * 3);
        for(int t: tiles)
            for(size_t i{}, n = tiles_[t].corners.size(); i < n; ++i) edges.emplace(edge(tiles_[t].corners[i], tiles_[t].corners[(i + 1) % n]), t);
        std::unordered_set<int> done;
        std::vector<std::vector<int>> result;
        for(int first: tiles) {
            if(!done.insert(first).second) continue;
            auto& patch = result.emplace_back(1, first);
            for(size_t k{}; k < patch.size(); ++k) {
                const auto& corners = tiles_[patch[k]].corners;
                for(size_t i{}, n = corners.size(); i < n; ++i) {
                    const int a = corners[i], b = corners[(i + 1) % n];
                    // Ребро трёх и более граней -- уже не поверхность, по нему не сшиваем.
                    if(edges.count(edge(b, a)) != 1 || edges.count(edge(a, b)) != 1) continue;
                    if(const int next = edges.find(edge(b, a))->second; done.insert(next).second) patch.push_back(next);
                }
            }
        }
        return result;
    }

    // Граница лоскута петлями, каждая без повторных вершин.
    Geo::Polylines border(const std::vector<int>& patch) const {
        std::unordered_map<quint64, int> count;
        for(int t: patch)
            for(size_t i{}, n = tiles_[t].corners.size(); i < n; ++i) {
                const int a = tiles_[t].corners[i], b = tiles_[t].corners[(i + 1) % n];
                if(auto it = count.find(edge(b, a)); it != count.end() && it->second > 0) --it->second;
                else ++count[edge(a, b)];
            }
        std::map<int, std::vector<int>> next;
        for(const auto& [e, n]: count)
            for(int i{}; i < n; ++i) next[int(e >> 32)].push_back(int(quint32(e)));
        Geo::Polylines loops;
        std::unordered_map<int, size_t> at; // вершина -> место в chain
        std::vector<int> chain;
        for(auto& [from, _]: next)
            while(!next[from].empty()) {
                chain.assign(1, from);
                at.clear();
                at.emplace(from, 0);
                while(!chain.empty()) {
                    auto& out = next[chain.back()];
                    if(out.empty()) break;
                    const int to = out.back();
                    out.pop_back();
                    const auto [it, fresh] = at.try_emplace(to, chain.size());
                    if(fresh) {
                        chain.push_back(to);
                        continue;
                    }
                    const size_t begin = it->second;
                    if(chain.size() - begin > 2) {
                        Geo::Polyline& loop = loops.emplace_back();
                        for(size_t k = begin; k < chain.size(); ++k) loop.emplace_back(points_[chain[k]]);
                        loop.close();
                    }
                    for(size_t k = begin + 1; k < chain.size(); ++k) at.erase(chain[k]);
                    chain.resize(begin + 1);
                    if(!begin) break; // дальше -- новой петлёй из той же вершины
                }
            }
        return loops;
    }

    // Грань сама по себе. Вырожденные и самокасающиеся точный домен не берёт --
    // отсев здесь, а не внутри, чтобы не терять остальные молча.
    void addTile(const Tile& tile) {
        Geo::Polyline path;
        for(int c: tile.corners) path.emplace_back(points_[c]);
        path.close();
        if(path.size() > 2 && !qFuzzyIsNull(path.signedArea()) && Geo::isExactContour(path)) bodies_.emplace_back(path);
    }

    void addPatches(const std::vector<int>& tiles) {
        for(std::vector<int>& patch: patches(tiles)) {
            Geo::checkCancelled();
            if(patch.size() == 1) {
                addTile(tiles_[patch.front()]);
                continue;
            }
            double area{};
            for(int t: patch) area += tiles_[t].area;
            const Geo::Polygons region = Geo::evenOdd(border(patch));
            double covered{};
            for(const Geo::Polygon& p: region) covered += p.area();
            if(std::abs(covered - area) <= 1e-7 + area * 1e-9) {
                bodies_.append_range(region.all());
                continue;
            }
            const auto middle = patch.begin() + patch.size() / 2;
            r::nth_element(patch, middle, {}, [this](int t) { return tiles_[t].height; });
            addPatches({patch.begin(), middle});
            addPatches({middle, patch.end()});
        }
    }

public:
    void add(const ViewFace& face) {
        Tile tile{};
        for(const ViewPoint& p: face) {
            const auto [it, fresh] = ids_.try_emplace({p.x, p.y, p.w}, int(points_.size()));
            if(fresh) points_.push_back(p.flat());
            if(tile.corners.empty() || tile.corners.back() != it->second) tile.corners.push_back(it->second);
            tile.height += p.w / double(face.size());
        }
        while(tile.corners.size() > 1 && tile.corners.front() == tile.corners.back()) tile.corners.pop_back();
        const size_t n = tile.corners.size();
        if(n < 3) return;
        for(size_t i{}; i < n; ++i) {
            const QPointF a = points_[tile.corners[i]] - points_[tile.corners[0]], b = points_[tile.corners[(i + 1) % n]] - points_[tile.corners[0]];
            tile.area += (a.x() * b.y() - b.x() * a.y()) / 2;
        }
        if(tile.area == 0.0) return; // видна с ребра
        // Повёрнутая к нам изнанкой приходит по часовой -- разворачиваем, иначе
        // она вычтется из соседних вместо объединения с ними.
        if(tile.area < 0) r::reverse(tile.corners), tile.area = -tile.area;
        tiles_.push_back(std::move(tile));
    }

    Geo::Polygons operator()() {
        addPatches(v::iota(0, int(tiles_.size())) | r::to<std::vector>());
        // Деревом слияний и в несколько потоков.
        return bodies_.empty() ? Geo::Polygons{} : Geo::Polygons{std::span<const Geo::Polygon>{bodies_}};
    }
};

// Часть выпуклой грани выше высоты w (above) либо ниже её.
ViewFace cut(const ViewFace& face, double w, bool above) {
    ViewFace result;
    for(std::size_t i{}; i < face.size(); ++i) {
        const ViewPoint &a = face[i], &b = face[(i + 1) % face.size()];
        const double da = above ? a.w - w : w - a.w, db = above ? b.w - w : w - b.w;
        if(da >= 0.0) result.push_back(a);
        if((da > 0.0 && db < 0.0) || (da < 0.0 && db > 0.0)) {
            // Всегда от нижней точки к верхней: у соседней грани, где ребро идёт
            // навстречу, точка обязана выйти той же до последнего знака.
            const ViewPoint &low = a.w < b.w ? a : b, &high = a.w < b.w ? b : a;
            const double t = (w - low.w) / (high.w - low.w);
            result.push_back({std::lerp(low.x, high.x, t), std::lerp(low.y, high.y, t), w});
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

std::vector<int> Model::exposed(View v) const {
    std::vector<int> result;
    struct Tile { // грань треугольниками
        std::array<ViewPoint, 3> p;
        double kx, ky, k0, low, high; // высота в точке: kx * x + ky * y + k0
        int face;
    };
    std::vector<Tile> tiles;
    tiles.reserve(faces.size());
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for(int f{}; f < int(faces.size()); ++f) {
        const Face& face = faces[f];
        std::array<ViewPoint, 4> p;
        for(int i{}; i < face.size(); ++i) p[i] = toView(v, verts[size_t(face.v[i])]);
        for(int i{2}; i < face.size(); ++i) {
            const ViewPoint &a = p[0], &b = p[i - 1], &c = p[i];
            const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if(area == 0.0) continue;
            const double kx = ((b.w - a.w) * (c.y - a.y) - (c.w - a.w) * (b.y - a.y)) / area;
            const double ky = ((c.w - a.w) * (b.x - a.x) - (b.w - a.w) * (c.x - a.x)) / area;
            const auto [low, high] = std::minmax({a.w, b.w, c.w});
            tiles.push_back({{a, b, c}, kx, ky, a.w - kx * a.x - ky * a.y, low, high, f});
            for(const ViewPoint& q: tiles.back().p) x0 = std::min(x0, q.x), y0 = std::min(y0, q.y), x1 = std::max(x1, q.x), y1 = std::max(y1, q.y);
        }
    }
    if(tiles.empty()) return result;

    const double cell = std::max(std::sqrt((x1 - x0) * (y1 - y0) / 4e6), std::max(x1 - x0, y1 - y0) / 8192) + 1e-9;
    const int cols = int((x1 - x0) / cell) + 1, rows = int((y1 - y0) / cell) + 1;
    // Клетки одного ряда: каких грань касается и какие закрывает целиком.
    // Ряд -- полоса, грань выпуклая, поэтому хватает её сечений краями полосы.
    struct Row {
        double from = 1e300, to = -1e300, left = -1e300, right = 1e300;
    };
    auto rowOf = [](const Tile& t, double ya, double yb) {
        Row row;
        for(double y: {ya, yb}) {
            double l = 1e300, r = -1e300;
            for(int i{}; i < 3; ++i) {
                const ViewPoint &a = t.p[i], &b = t.p[(i + 1) % 3];
                if((a.y <= y) == (b.y <= y)) continue;
                const double x = a.x + (b.x - a.x) * ((y - a.y) / (b.y - a.y));
                l = std::min(l, x), r = std::max(r, x);
            }
            row.from = std::min(row.from, l), row.to = std::max(row.to, r);
            row.left = std::max(row.left, l), row.right = std::min(row.right, r);
        }
        for(const ViewPoint& p: t.p)
            if(p.y >= ya && p.y <= yb) row.from = std::min(row.from, p.x), row.to = std::max(row.to, p.x);
        return row;
    };
    auto walk = [&](const Tile& t, auto&& visit) {
        const auto [low, high] = std::minmax({t.p[0].y, t.p[1].y, t.p[2].y});
        for(int y = std::clamp(int((low - y0) / cell), 0, rows - 1), last = std::clamp(int((high - y0) / cell), 0, rows - 1); y <= last; ++y)
            if(!visit(y, rowOf(t, y0 + y * cell, y0 + (y + 1) * cell))) return;
    };
    // Поправка от угла клетки, где плоскость ниже всего, и до того, где выше.
    auto lowest = [cell](const Tile& t) { return std::min(t.kx * cell, 0.0) + std::min(t.ky * cell, 0.0); };
    auto highest = [cell](const Tile& t) { return std::max(t.kx * cell, 0.0) + std::max(t.ky * cell, 0.0); };

    // Насколько высоко клетка закрыта ЦЕЛИКОМ одной гранью.
    std::vector<float> roof(size_t(cols) * rows, -std::numeric_limits<float>::infinity());
    for(const Tile& t: tiles)
        walk(t, [&](int y, const Row& row) {
            const int from = std::max(int(std::ceil((row.left - x0) / cell)), 0), to = std::min(int(std::floor((row.right - x0) / cell)), cols);
            const double base = t.k0 + t.ky * (y0 + y * cell) + t.kx * x0 + lowest(t);
            for(int x = from; x < to; ++x) {
                float& height = roof[size_t(y) * cols + x];
                height = std::max(height, float(std::max(base + t.kx * cell * x, t.low)));
            }
            return true;
        });
    // Закрыта грань, над которой крыша есть в каждой её клетке. Самая верхняя
    // крыша клетки сама закрытой не бывает, так что опора у вывода не пропадёт.
    constexpr double gap = sameHeight * 4;
    for(const Tile& t: tiles) {
        if(!result.empty() && result.back() == t.face) continue;
        bool open{};
        walk(t, [&](int y, const Row& row) {
            const int from = std::clamp(int((row.from - x0) / cell), 0, cols - 1), to = std::clamp(int((row.to - x0) / cell), 0, cols - 1);
            const double base = t.k0 + t.ky * (y0 + y * cell) + t.kx * x0 + highest(t);
            for(int x = from; x <= to && !open; ++x) open = std::min(base + t.kx * cell * x, t.high) + gap > roof[size_t(y) * cols + x];
            return !open;
        });
        if(open) result.push_back(t.face);
    }
    return result;
}

Geo::Polygons Model::project(View v) const {
    Union all;
    ViewFace points;
    for(int f: exposed(v)) {
        const Face& face = faces[f];
        points.clear();
        for(int i{}; i < face.size(); ++i) points.push_back(toView(v, verts[size_t(face.v[i])]));
        all.add(points);
    }
    return all();
}

std::vector<Model::Level> Model::levels(View v) const {
    struct Flat {
        double height;
        ViewFace face;
    };
    std::vector<Flat> flats;
    std::vector<ViewFace> slopes;
    for(int f: exposed(v)) {
        const Face& face = faces[f];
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
        Union bodies;
        double floor = height;
        for(; it != flats.end() && floor - it->height <= sameHeight; ++it) {
            floor = it->height;
            bodies.add(it->face);
        }
        // Наклонные грани между прошлой высотой и этой.
        Union covers;
        for(const ViewFace& slope: slopes) {
            const auto [low, high] = heights(slope);
            if(high <= height + sameHeight || low >= ceiling) continue;
            ViewFace part = low < height ? cut(slope, height, true) : slope;
            if(high > ceiling) part = cut(part, ceiling, false);
            covers.add(part);
        }
        above |= covers();
        ceiling = height;

        const Geo::Polygons flat = bodies();
        std::vector<Geo::Polygon> visible = (flat - above).all();
        // Стык граней сходится лишь до округления координат -- оттуда лоскуты
        // нулевой ширины. А одна окружность, разбитая на разной высоте
        // по-разному, даёт серпики между хордами.
        const double thin = std::max(5e-4, deflection);
        auto sliver = [thin](const Geo::Polygon& p) { return p.area() < 1e-4 || p.area() < p.perimeter() * thin; };
        std::erase_if(visible, sliver);
        if(!visible.empty()) {
            Geo::Polylines holes;
            for(const Geo::Polygon& p: visible) holes.append_range(p.holes() | v::transform(&Geo::Polyline::reversed));
            Geo::Polygons region{std::span<const Geo::Polygon>{visible}}, pits;
            if(!holes.empty()) {
                // В отверстии площадки может лежать и другая, той же высоты.
                std::vector<Geo::Polygon> deeper = (Geo::Polygons{holes} - above - region).all();
                std::erase_if(deeper, sliver);
                pits = Geo::Polygons{std::span<const Geo::Polygon>{deeper}};
            }
            levels.push_back({height, std::move(region), std::move(pits)});
        }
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

std::optional<Projection> Model::projection(View view, double topZero, const QString& name) const {
    Geo::Polygons silhouette = project(view);
    if(silhouette.empty()) return {};
    const Rounding rounding{*this, view};
    rounding.apply(silhouette);

    const auto extent = this->extent(view);
    const double zero = view == View::Top ? topZero : extent.top;
    auto depthOf = [zero](double height) {
        const double depth = zero - height;
        return depth < -1e-6 ? std::numeric_limits<double>::quiet_NaN() : roundDepth(std::max(depth, 0.0));
    };

    Projection p{view, name, viewColor(view), std::move(silhouette), depthOf(extent.bottom), {}, {}};
    for(Wire& wire: wires(view)) {
        rounding.apply(wire.path);
        p.lines.emplace_back(wire.height ? depthOf(*wire.height) : std::numeric_limits<double>::quiet_NaN(), std::move(wire.path));
    }
    for(Level& level: levels(view)) {
        rounding.apply(level.region);
        rounding.apply(level.pits);
        const double depth = depthOf(level.height);
        // Чем глубже, тем темнее.
        const double share = extent.height() > 0 ? (extent.top - level.height) / extent.height() : 0.0;
        p.floors.emplace_back(u"%1 %2"_s.arg(p.name).arg(std::isnan(depth) ? level.height : depth, 0, 'f', 3),
            p.color.lighter(int(140 - 80 * share)), depth, std::move(level.region), std::move(level.pits));
    }

    const QRectF rect = p.silhouette.boundingRect();
    qInfo("%s - %zu contours, %g x %g x %g mm, %zu wires, %zu levels",
        qPrintable(p.name), p.silhouette.size(),
        rect.width(), rect.height(), extent.height(), p.lines.size(), p.floors.size());
    return p;
}

std::vector<Projection> Model::projections(uint8_t views, double topZero, const std::function<void()>& ready) const {
    std::array<std::optional<Projection>, size_t(View::Count)> sides;
    // Имена -- до запуска потоков: перевод, спрошенный сразу из шести, изредка
    // не находится, а имя слоя хранится в проекте.
    std::array<QString, size_t(View::Count)> names;
    for(int i{}; i < int(View::Count); ++i) names[i] = viewName(View(i));
    std::exception_ptr error;
    std::mutex mutex;
    {
        std::vector<std::jthread> threads;
        for(int i{}; i < int(View::Count); ++i)
            if(views & viewBit(View(i)))
                threads.emplace_back([&, i, token = Geo::cancelToken()] {
                    const Geo::CancelScope scope{token}; // в свой поток отмена сама не приходит
                    try {
                        sides[i] = projection(View(i), topZero, names[i]);
                        std::lock_guard lock{mutex};
                        if(ready) ready();
                    } catch(...) {
                        std::lock_guard lock{mutex};
                        if(!error) error = std::current_exception();
                    }
                });
    }
    if(error) std::rethrow_exception(error);

    std::vector<Projection> projections;
    for(auto& side: sides)
        if(side) projections.push_back(std::move(*side));
    return projections;
}

} // namespace M3d
