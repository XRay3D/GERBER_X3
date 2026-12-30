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
#include "snaptargets.h"

#include "geo/path.h"
#include "geo/util.h"
#include "gi.h"

namespace {

// Центр окружности: она лежит двумя половинами.
std::optional<QPointF> centerOf(const Geo::Polyline& curve) {
    if(!curve.closed || curve.size() != 2 || r::any_of(curve, [](const Geo::Vertex& v) { return std::abs(std::abs(v.bulge) - 1.0) > 1e-6; })) return {};
    return (curve.front() + curve.back()) / 2;
}

} // namespace

void SnapTargets::add(const std::vector<Gi::Item*>& items) {
    for(const Gi::Item* item: items) {
        std::vector<Line>& lines = items_[item];
        lines.clear();
        for(Geo::Polyline& curve: item->curves())
            if(!curve.empty()) lines.emplace_back(curve.boundingRect(), std::move(curve));
    }
}

void SnapTargets::refresh() {
    std::vector<Gi::Item*> items;
    for(const Gi::Item* item: items_ | v::keys) items.push_back(const_cast<Gi::Item*>(item));
    add(items);
}

std::optional<SnapTargets::Hit> SnapTargets::find(QPointF pos, double radius) const {
    std::optional<Hit> vertex, border;
    double toVertex = radius, toBorder = radius;
    auto tryVertex = [&](QPointF point) {
        if(const double d = Geo::distance(pos, point); d <= toVertex) toVertex = d, vertex = {point, true};
    };
    for(const auto& [item, lines]: items_) {
        if(!item->isVisible()) continue;
        for(const Line& line: lines) {
            if(!line.bounds.adjusted(-radius, -radius, radius, radius).contains(pos)) continue;
            for(const Geo::Vertex& v: line.curve) tryVertex(v);
            if(const auto center = centerOf(line.curve)) tryVertex(*center);
            if(vertex) continue;
            if(const auto closest = Geo::closestPoint(line.curve, pos); closest.distance <= toBorder)
                toBorder = closest.distance, border = {closest.point, false};
        }
    }
    return vertex ? vertex : border;
}
