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
#include "step_threads.h"

#include <cmath>
#include <numbers>

namespace Step {

namespace {

constexpr double touching = 1e-3; // мм: ближе -- одно и то же место
constexpr double turn = 2 * std::numbers::pi;

Point operator-(const Point& a, const Point& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(const Point& a, const Point& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Point cross(const Point& a, const Point& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
double length(const Point& a) { return std::hypot(a[0], a[1], a[2]); }

// Ось отверстия: место точки вдоль неё и поперёк.
struct Axis {
    Point origin, along;
    double at(const Point& p) const { return dot(p - origin, along); }
    Point across(const Point& p) const {
        const double h = at(p);
        const Point d = p - origin;
        return {d[0] - along[0] * h, d[1] - along[1] * h, d[2] - along[2] * h};
    }
    Point point(double h) const { return {origin[0] + along[0] * h, origin[1] + along[1] * h, origin[2] + along[2] * h}; }
};

struct Ring {
    Point center;
    double radius;
};

// Внутренний диаметр резьбы ISO -- номинал без 1.0825 шага.
constexpr double minorOf = 1.0825318;

constexpr double pitches[]{0.2, 0.225, 0.25, 0.3, 0.35, 0.4, 0.45, 0.5, 0.6, 0.7, 0.75, 0.8, 1, 1.25, 1.5, 1.75, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6};
constexpr std::pair<double, double> coarse[]{
    {1,  0.25},
    {1.2, 0.25},
    {1.4, 0.3},
    {1.6, 0.35},
    {2,  0.4},
    {2.5, 0.45},
    {3,  0.5},
    {3.5, 0.6},
    {4,  0.7},
    {5,  0.8},
    {6,  1},
    {8,  1.25},
    {10, 1.5},
    {12, 1.75},
    {14, 2},
    {16, 2},
    {18, 2.5},
    {20, 2.5},
    {22, 2.5},
    {24, 3},
    {27, 3},
    {30, 3.5},
    {36, 4},
    {42, 4.5},
    {48, 5}
};

// Шаг по номиналу и отверстию; ноль -- не узнать. Шаг винтовой линии ничего не
// значит: КОМПАС рисует её с шагом, равным разности диаметров, и не говорит,
// правая ли резьба.
double pitchOf(double nominal, double hole) {
    const double pitch = (nominal - hole) / minorOf;
    const double standard = *std::ranges::min_element(pitches, {}, [pitch](double p) { return std::abs(p - pitch); });
    if(std::abs(standard - pitch) < standard * 0.01) return standard;
    // Отверстие нарисовано под сверло (4.2 у M5) -- только крупная резьба.
    for(const auto& [diameter, p]: coarse)
        if(std::abs(diameter - nominal) < touching) return std::abs(p - pitch) < p * 0.15 ? p : 0;
    return 0;
}

// Наружный диаметр внутренней резьбы больше отверстия самое большее на 37 %
// (M1x0.25).
bool fits(double radius, double hole) { return radius > hole + touching && radius < hole * 1.5; }

// Винтовая линия вокруг оси.
Solid::Thread helixThread(const Axis& axis, const std::vector<Point>& points, double hole) {
    const double radius = length(axis.across(points.front()));
    if(!fits(radius, hole)) return {};
    double turned{}, low = axis.at(points.front()), high = low;
    for(size_t i{1}; i < points.size(); ++i) {
        const Point a = axis.across(points[i - 1]), b = axis.across(points[i]);
        if(std::abs(length(b) - radius) > radius * 0.01 + touching) return {};
        turned += std::atan2(dot(cross(a, b), axis.along), dot(a, b));
        low = std::min(low, axis.at(points[i])), high = std::max(high, axis.at(points[i]));
    }
    const double pitch = pitchOf(radius * 2, hole * 2);
    if(pitch == 0 || std::abs(turned) < turn || high - low < pitch) return {}; // меньше витка -- не резьба
    return {axis.point(low), axis.point(high), radius * 2, pitch};
}

// Без винтовой линии: на обоих концах нарезки по две окружности, наружная и по
// стенке отверстия.
Solid::Thread ringThread(const Axis& axis, const std::vector<Ring>& rings, double hole) {
    std::vector<double> inner;
    std::vector<std::pair<double, double>> outer; // радиус, высота
    for(const Ring& ring: rings) {
        if(length(axis.across(ring.center)) > touching) continue;
        if(std::abs(ring.radius - hole) < touching) inner.push_back(axis.at(ring.center));
        else if(fits(ring.radius, hole)) outer.emplace_back(ring.radius, axis.at(ring.center));
    }
    for(const auto& [radius, height]: outer) {
        const double pitch = pitchOf(radius * 2, hole * 2);
        if(pitch == 0) continue;
        double low = height, high = height;
        for(const auto& [r, h]: outer)
            if(std::abs(r - radius) < touching) low = std::min(low, h), high = std::max(high, h);
        auto paired = [&](double h) { return std::ranges::any_of(inner, [h](double i) { return std::abs(i - h) < touching; }); };
        if(high - low > pitch && paired(low) && paired(high)) return {axis.point(low), axis.point(high), radius * 2, pitch};
    }
    return {};
}

} // namespace

void findThreads(Model& model) {
    for(const Sketch& sketch: model.sketches) {
        std::vector<Ring> rings;
        std::vector<const std::vector<Point>*> helices;
        for(const Sketch::Curve& curve: sketch.curves) {
            if(curve.closed && curve.step != 0 && curve.points.size() == 2) { // полная окружность
                const Point &a = curve.points[0], &b = curve.points[1];
                rings.emplace_back(Point{(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2}, length(a - b) / 2);
            } else if(!curve.closed && curve.step == 0 && curve.points.size() > 12)
                helices.push_back(&curve.points);
        }
        if(rings.empty() && helices.empty()) continue;

        auto look = [&](Solid& solid) {
            for(Solid::Hole& hole: solid.holes) {
                const Point d = hole.to - hole.from;
                const double size = length(d);
                if(size < touching || hole.thread.diameter > 0) continue;
                const Axis axis{hole.from, {d[0] / size, d[1] / size, d[2] / size}};
                auto own = [&](const Solid::Thread& thread) { // не соседнего отверстия на той же оси
                    return thread.diameter > 0 && axis.at(thread.to) > touching && axis.at(thread.from) < size - touching;
                };
                for(const auto* helix: helices)
                    if(const Solid::Thread thread = helixThread(axis, *helix, hole.radius); own(thread)) {
                        hole.thread = thread;
                        break;
                    }
                if(hole.thread.diameter > 0) continue;
                if(const Solid::Thread thread = ringThread(axis, rings, hole.radius); own(thread)) hole.thread = thread;
            }
        };
        if(sketch.solids.empty()) std::ranges::for_each(model.solids, look);
        else
            for(int solid: sketch.solids) look(model.solids[size_t(solid)]);
    }
}

} // namespace Step
