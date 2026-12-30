/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                                *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "rounding.h"
#include "viewpoint.h"

#include "geo/util.h"

#include <cmath>
#include <map>
#include <set>

namespace M3d {

namespace {

constexpr double grid = 1e4; // точки ближе 1 / grid -- одна

quint64 key(QPointF p) {
    const auto x = quint64(std::llround(p.x() * grid)), y = quint64(std::llround(p.y() * grid));
    return x * 0x9E3779B97F4A7C15ull ^ y;
}

} // namespace

Rounding::Rounding(const Model& model, View view)
    : tolerance_{model.deflection * 1.2 + 1e-4} {
    // Верхняя и нижняя кромки одного отверстия в проекции совпадают.
    std::map<std::array<qint64, 3>, int> known;
    std::set<std::pair<quint64, int>> added;
    for(const Model::Rim& rim: model.rims) {
        if(std::abs(toView(view, rim.axis).w) < 1.0 - 1e-9) continue; // видна не кругом
        if(rim.radius < tolerance_ * 4) continue;
        const QPointF center = toView(view, rim.center).flat();
        const auto [it, fresh] = known.try_emplace({std::llround(center.x() * grid), std::llround(center.y() * grid), std::llround(rim.radius * grid)}, int(circles_.size()));
        if(fresh) circles_.push_back({center, rim.radius});
        for(int i: rim.points) {
            const quint64 k = key(toView(view, model.verts[size_t(i)]).flat());
            if(added.emplace(k, it->second).second) at_[k].push_back(it->second);
        }
    }
}

double Rounding::sweep(const Circle& circle, QPointF from, QPointF to) const {
    const QPointF a = from - circle.center, b = to - circle.center, m = (a + b) / 2;
    auto off = [&](QPointF p) { return std::hypot(p.x(), p.y()) - circle.radius; };
    if(std::abs(off(a)) > tolerance_ || std::abs(off(b)) > tolerance_ || std::abs(off(m)) > tolerance_ * 2) return 0;
    return std::atan2(a.x() * b.y() - a.y() * b.x(), QPointF::dotProduct(a, b));
}

void Rounding::apply(Geo::Polyline& path) const {
    const int n = int(path.size()), edges = path.closed ? n : n - 1;
    if(circles_.empty() || edges < 1) return;
    auto next = [&](int i) { return (i + 1) % n; };

    // Каждому звену -- своя окружность, а отрезки одной подряд -- один ход.
    struct Run {
        int first, count;
        int circle;
        double angle;
    };
    std::vector<Run> runs;
    std::vector<char> taken(size_t(edges), 0);
    for(int i{}; i < edges; ++i) {
        if(taken[i] || path[i].isArc()) continue;
        std::vector<int> candidates;
        for(int v: {i, next(i)})
            if(auto it = at_.find(key(path[v])); it != at_.end()) candidates.append_range(it->second);
        Run best{i, 0, -1, 0};
        for(int c: candidates) {
            const Circle& circle = circles_[c];
            auto on = [&](int e, double like) {
                if(taken[e] || path[e].isArc()) return 0.0;
                const double angle = sweep(circle, path[e], path[next(e)]);
                return angle * like > 0 ? angle : 0.0;
            };
            const double start = sweep(circle, path[i], path[next(i)]);
            if(start == 0) continue;
            Run run{i, 1, c, start};
            for(int e = i + 1; run.count < edges; ++e, ++run.count) {
                if(e == edges && !path.closed) break;
                const double angle = on(e % edges, start);
                if(angle == 0 || std::abs(run.angle + angle) > 2 * pi + 1e-3) break;
                run.angle += angle;
            }
            for(int e = i - 1; run.count < edges; --e, ++run.count) {
                if(e < 0 && !path.closed) break;
                const double angle = on((e + edges) % edges, start);
                if(angle == 0 || std::abs(run.angle + angle) > 2 * pi + 1e-3) break;
                run.angle += angle, run.first = (e + edges) % edges;
            }
            if(std::abs(run.angle) > std::abs(best.angle)) best = run;
        }
        if(best.circle < 0) continue;
        for(int k{}; k < best.count; ++k) taken[(best.first + k) % edges] = 1;
        runs.push_back(best);
    }
    if(runs.empty()) return;

    // Ход целиком -- дуга между его концами. Концы остаются на месте: у них есть
    // соседи. Больше полуоборота -- половинами, прогиб полный круг не выражает.
    std::map<int, const Run*> starts;
    for(const Run& run: runs) starts.emplace(run.first, &run);
    Geo::Polyline result;
    result.closed = path.closed;
    result.width = path.width;
    const int origin = path.closed ? runs.front().first : 0;
    for(int done{}; done < edges;) {
        const int i = (origin + done) % n;
        const auto it = starts.find(i);
        if(it == starts.end()) {
            result.push_back(path[i]);
            ++done;
            continue;
        }
        const Run& run = *it->second;
        const Circle& circle = circles_[run.circle];
        const bool full = std::abs(run.angle) > 2 * pi - 1e-3;
        const QPointF arm = path[i] - circle.center;
        const double from = std::atan2(arm.y(), arm.x());
        const int parts = std::abs(run.angle) > pi ? 2 : 1;
        const double angle = full ? std::copysign(2 * pi, run.angle) : run.angle;
        for(int k{}; k < parts; ++k) {
            const double at = from + angle * k / parts;
            const QPointF p = k || full ? circle.center + QPointF{std::cos(at), std::sin(at)} * circle.radius : QPointF{path[i]};
            result.emplace_back(p, Geo::bulgeOf(angle / parts));
        }
        done += run.count;
    }
    if(!path.closed) {
        const auto last = starts.find(0); // открытый круг кончается там же, где начат
        const bool round = last != starts.end() && last->second->count == edges && std::abs(last->second->angle) > 2 * pi - 1e-3;
        result.emplace_back(round ? QPointF{result.front()} : QPointF{path.back()});
    }
    path = std::move(result);
}

void Rounding::apply(Geo::Polygons& region) const {
    if(circles_.empty()) return;
    bool changed{};
    auto round = [&](Geo::Polyline contour) {
        Geo::Polyline arcs = contour;
        apply(arcs);
        if(!Geo::hasArcs(arcs) || !Geo::isExactContour(arcs)) return contour;
        changed = true;
        return arcs;
    };
    // Тело и дырки -- порознь и точной разностью: округлённая дырка может
    // коснуться края, а такой полигон с дырками составить нельзя.
    std::vector<Geo::Polygon> bodies, holes;
    for(const Geo::Polygon& polygon: region) {
        bodies.emplace_back(round(polygon.outer()));
        for(const Geo::Polyline& hole: polygon.holes()) holes.emplace_back(round(hole.signedArea() < 0 ? hole.reversed() : hole));
    }
    if(!changed) return;
    region = Geo::Polygons{std::span<const Geo::Polygon>{bodies}};
    if(!holes.empty()) region -= Geo::Polygons{std::span<const Geo::Polygon>{holes}};
}

} // namespace M3d
