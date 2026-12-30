/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "step_sketches.h"

#include "geo/boolean.h"
#include "viewpoint.h"

#include <cmath>
#include <numeric>

namespace Step {

namespace {

constexpr double samePlace = 1e-3; // мм: ближе -- одно и то же место

using Curve = Sketch::Curve;

double distance(const Point& a, const Point& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

// Лежат ли точки на одной прямой.
bool collinear(const std::vector<Point>& points) {
    const Point& from = points.front();
    const Point& to = *r::max_element(points, {}, [&](const Point& p) { return distance(from, p); });
    const double length = distance(from, to);
    if(length < samePlace) return true;
    const Point d{(to[0] - from[0]) / length, (to[1] - from[1]) / length, (to[2] - from[2]) / length};
    return r::all_of(points, [&](const Point& p) {
        const Point v{p[0] - from[0], p[1] - from[1], p[2] - from[2]};
        return std::hypot(v[1] * d[2] - v[2] * d[1], v[2] * d[0] - v[0] * d[2], v[0] * d[1] - v[1] * d[0]) < samePlace;
    });
}

// Какие кривые нарисованы в плоскостях поперёк каждой из трёх осей.
//
// Отрезок лежит сразу во многих плоскостях, и по нему одному эскиз не узнать:
// сторона прямоугольника с торца -- тоже плоский отрезок. Плоскость задаёт то,
// что на одной прямой не лежит: дуга или сцепленные отрезки. Отрезок сам по себе
// идёт к плоскости, в которой такое есть, а если нет нигде -- ко всем своим.
std::array<std::vector<bool>, 3> planesOf(const std::vector<Curve>& curves) {
    const int count = int(curves.size());
    std::array<std::vector<bool>, 3> flat, drawn;
    std::array<std::set<qint64>, 3> planes;
    auto level = [&](int c, int axis) { return std::llround(curves[c].points.front()[axis] / samePlace); };
    for(int axis{}; axis < 3; ++axis) {
        flat[axis].resize(count), drawn[axis].resize(count);
        std::map<std::array<qint64, 3>, int> ends;
        std::vector<int> root(count);
        std::iota(root.begin(), root.end(), 0);
        auto find = [&root](int c) {
            while(root[c] != c) c = root[c] = root[root[c]];
            return c;
        };
        for(int c{}; c < count; ++c) {
            const Curve& curve = curves[c];
            flat[axis][c] = r::all_of(curve.points, [&](const Point& p) { return std::abs(p[axis] - curve.points.front()[axis]) < samePlace; })
                && (curve.step == 0 || std::abs(curve.axis[axis]) > 1 - 1e-9);
            if(!flat[axis][c]) continue;
            for(const Point& p: {curve.points.front(), curve.points.back()}) {
                const auto [it, added] = ends.try_emplace({std::llround(p[0] / samePlace), std::llround(p[1] / samePlace), std::llround(p[2] / samePlace)}, c);
                if(!added) root[find(c)] = find(it->second);
            }
        }
        std::map<int, std::vector<int>> pieces;
        for(int c{}; c < count; ++c)
            if(flat[axis][c]) pieces[find(c)].push_back(c);
        for(const auto& piece: pieces | v::values) {
            std::vector<Point> points;
            for(int c: piece) points.append_range(curves[c].points);
            if(r::none_of(piece, [&](int c) { return curves[c].step != 0; }) && collinear(points)) continue;
            for(int c: piece) drawn[axis][c] = true, planes[axis].insert(level(c, axis));
        }
    }
    for(int c{}; c < count; ++c) {
        if(drawn[0][c] || drawn[1][c] || drawn[2][c]) continue;
        std::array<bool, 3> near;
        for(int axis{}; axis < 3; ++axis) near[axis] = flat[axis][c] && planes[axis].contains(level(c, axis));
        const bool any = near[0] || near[1] || near[2];
        for(int axis{}; axis < 3; ++axis) drawn[axis][c] = any ? near[axis] : bool(flat[axis][c]);
    }
    return drawn;
}

} // namespace

std::vector<SketchPlane> sketchPlanes(const std::vector<Sketch>& sketches, M3d::View view, const std::function<bool(const Sketch&)>& use) {
    const int axis = view == M3d::View::Top || view == M3d::View::Bottom ? 2 : view == M3d::View::Front || view == M3d::View::Back ? 1 : 0;
    std::map<double, Geo::Polylines> heights;
    for(const Sketch& sketch: sketches) {
        if(!use(sketch)) continue;
        const auto drawn = planesOf(sketch.curves);
        for(size_t c{}; c < sketch.curves.size(); ++c) {
            if(!drawn[axis][c]) continue;
            const Curve& curve = sketch.curves[c];
            const double height = M3d::toView(view, curve.points.front()).w;
            auto it = heights.lower_bound(height - samePlace);
            if(it == heights.end() || it->first > height + samePlace) it = heights.emplace_hint(it, height, Geo::Polylines{});
            const double bulge = std::tan(curve.step / 4) * (M3d::toView(view, curve.axis).w < 0 ? -1 : 1);
            Geo::Polyline& line = it->second.emplace_back();
            for(const Point& p: curve.points) line.emplace_back(M3d::toView(view, p).flat(), bulge);
            line.closed = curve.closed;
            if(!line.closed) line.back().bulge = 0;
        }
    }
    std::vector<SketchPlane> result;
    for(auto& [height, lines]: heights | v::reverse) {
        Geo::stitch(lines, samePlace);
        result.emplace_back(height, std::move(lines));
    }
    return result;
}

} // namespace Step
