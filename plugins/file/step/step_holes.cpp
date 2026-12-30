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
#include "step_holes.h"

#include "viewpoint.h"

#include <cmath>

namespace Step {

namespace {

constexpr double same = 1e-3; // мм: ближе -- одно и то же место

// Отверстие в координатах вида. Детали сборки, стянутые одним болтом, дают
// несколько цилиндров на одной оси -- это одно отверстие.
struct Shaft {
    QPointF center;
    double radius, top, bottom;
    // По проколам вдоль оси: в центре и по кругу у самой стенки.
    static constexpr int ring = 12;
    std::array<double, ring + 1> floor; // ближайшая поверхность под устьем
    bool covered{};
    HoleThread thread{};

    QPointF probe(int i) const {
        if(i == ring) return center;
        const double angle = 2 * std::numbers::pi * (i + 0.37) / ring;
        return center + QPointF{std::cos(angle), std::sin(angle)} * radius * 0.95;
    }
};

} // namespace

std::vector<Hole> openHoles(const M3d::Model& mesh, const std::vector<Solid::Hole>& holes, M3d::View view, double zero) {
    std::vector<Shaft> shafts;
    for(const Solid::Hole& hole: holes) {
        const auto from = M3d::toView(view, hole.from), to = M3d::toView(view, hole.to);
        if(std::hypot(from.x - to.x, from.y - to.y) > same) continue; // ось наискосок
        Shaft& shaft = shafts.emplace_back(from.flat(), hole.radius, std::max(from.w, to.w), std::min(from.w, to.w));
        if(const Solid::Thread& thread = hole.thread; thread.diameter > 0) {
            const double a = M3d::toView(view, thread.from).w, b = M3d::toView(view, thread.to).w;
            shaft.thread = {M3d::roundDepth(thread.diameter), thread.pitch, M3d::roundDepth(std::max(zero - std::max(a, b), 0.0)), M3d::roundDepth(std::max(zero - std::min(a, b), 0.0))};
        }
    }
    if(shafts.empty()) return {};
    r::sort(shafts, {}, [](const Shaft& s) { return s.center.x(); });
    const double widest = r::max(shafts, {}, &Shaft::radius).radius;
    for(Shaft& shaft: shafts) shaft.floor.fill(-std::numeric_limits<double>::infinity());

    for(const auto& face: mesh.faces) {
        const auto a = M3d::toView(view, mesh.verts[face.v[0]]), b = M3d::toView(view, mesh.verts[face.v[1]]), c = M3d::toView(view, mesh.verts[face.v[2]]);
        const double area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if(std::abs(area) < 1e-12) continue; // видна с ребра
        const auto [left, right] = std::minmax({a.x, b.x, c.x});
        const auto [low, high] = std::minmax({a.y, b.y, c.y});
        auto it = r::lower_bound(shafts, left - widest, {}, [](const Shaft& s) { return s.center.x(); });
        for(; it != shafts.end() && it->center.x() <= right + widest; ++it) {
            Shaft& shaft = *it;
            if(shaft.covered || shaft.center.x() + shaft.radius < left || shaft.center.x() - shaft.radius > right
                || shaft.center.y() + shaft.radius < low || shaft.center.y() - shaft.radius > high) continue;
            for(int i{}; i <= Shaft::ring; ++i) {
                const QPointF p = shaft.probe(i);
                const double u = ((p.x() - a.x) * (c.y - a.y) - (p.y() - a.y) * (c.x - a.x)) / area;
                const double w = ((b.x - a.x) * (p.y() - a.y) - (b.y - a.y) * (p.x() - a.x)) / area;
                if(u < 0 || w < 0 || u + w > 1) continue;
                const double height = a.w + u * (b.w - a.w) + w * (c.w - a.w);
                if(height > shaft.top + same) {
                    shaft.covered = true;
                    break;
                }
                shaft.floor[i] = std::max(shaft.floor[i], height);
            }
        }
    }

    // Сверху вниз: у стопки деталей открыто верхнее устье, глубина же -- до дна.
    std::erase_if(shafts, [](const Shaft& shaft) { return shaft.covered; });
    r::stable_sort(shafts, r::greater{}, &Shaft::top);
    std::vector<Shaft> open;
    for(const Shaft& shaft: shafts) {
        auto it = r::find_if(open, [&](const Shaft& s) {
            return std::abs(s.radius - shaft.radius) < same && std::hypot(s.center.x() - shaft.center.x(), s.center.y() - shaft.center.y()) < same;
        });
        if(it == open.end()) open.push_back(shaft);
        else {
            it->bottom = std::min(it->bottom, shaft.bottom), it->floor = shaft.floor;
            if(!it->thread.exists()) it->thread = shaft.thread;
        }
    }

    std::vector<Hole> result;
    for(const Shaft& shaft: open) {
        // Глубина -- до конца цилиндра: конус под сверлом в неё не входит.
        const bool through = r::all_of(shaft.floor, [](double h) { return std::isinf(h); });
        result.push_back({shaft.center, M3d::roundDepth(shaft.radius * 2), M3d::roundDepth(std::max(zero - shaft.bottom, 0.0)), through, shaft.thread});
    }
    return result;
}

} // namespace Step
