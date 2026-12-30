// Путь как линия: ближайшая точка, разрез, сторона обхода, подвод -- см. path.h.

#include "geo/path.h"

#include "geo/util.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <ranges>
#include <vector>

namespace Geo {

namespace {

double crossOf(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }

QPointF unitOf(QPointF v) {
    const double len = std::hypot(v.x(), v.y());
    return len > 0.0 ? v / len : QPointF{};
}

std::pair<double, QPointF> closestOnSegment(const Vertex& from, const Vertex& to, QPointF point) {
    if(const auto arc = arcOf(from, to, from.bulge)) {
        // Угол точки от центра, отсчитанный от начала дуги ПО ХОДУ дуги: попал
        // в размах -- ближайшая точка на самой окружности, нет -- один из концов.
        const double a = std::atan2(point.y() - arc->center.y(), point.x() - arc->center.x());
        const double sweep = std::abs(arc->theta);
        double rel = std::fmod((a - arc->startAngle) * (arc->theta < 0.0 ? -1.0 : 1.0), 2.0 * pi);
        if(rel < 0.0) rel += 2.0 * pi;
        if(rel <= sweep) {
            const double t = rel / sweep;
            return {t, arc->pointAt(t)};
        }
        return distance(point, from) <= distance(point, to)
            ? std::pair{0.0, QPointF{from}}
            : std::pair{1.0, QPointF{to}};
    }
    const QPointF d = to - from;
    const double len2 = QPointF::dotProduct(d, d);
    const double t = len2 > 0.0 ? std::clamp(QPointF::dotProduct(point - from, d) / len2, 0.0, 1.0) : 0.0;
    return {t, from + d * t};
}

// Точка в доле t длины сегмента.
QPointF pointOf(const Vertex& from, const Vertex& to, double t) {
    if(const auto arc = arcOf(from, to, from.bulge)) return arc->pointAt(t);
    return from + (to - from) * t;
}

enum class Side {
    Left,
    Right,
    End, // торец
};

// С какой стороны от линии лежит точка, для которой ближайшая на линии -- cp.
Side sideOf(const Polyline& path, const ClosestPoint& cp, QPointF point) {
    const std::size_t last = path.size() - 2; // индекс последнего сегмента
    // Доли сегмента, а не миллиметры: середина участка обхода либо проецируется
    // внутрь сегмента, либо попадает ровно в его конец.
    constexpr double eps = 1e-9;
    const bool atStart = cp.t < eps, atEnd = cp.t > 1.0 - eps;
    if((cp.segment == 0 && atStart) || (cp.segment == last && atEnd)) return Side::End;

    if(!atStart && !atEnd) {
        const QPointF dir = tangentAt(path[cp.segment], path[cp.segment + 1], cp.t);
        return crossOf(dir, point - cp.point) > 0.0 ? Side::Left : Side::Right;
    }

    // Излом: вершина ближайшая только с наружной стороны поворота.
    const std::size_t before = atStart ? cp.segment - 1 : cp.segment;
    const QPointF in = tangentAt(path[before], path[before + 1], 1.0);
    const QPointF out = tangentAt(path[before + 1], path[before + 2], 0.0);
    const double turn = crossOf(in, out);
    if(std::abs(turn) > eps) return turn > 0.0 ? Side::Right : Side::Left;
    if(QPointF::dotProduct(in, out) < 0.0) return Side::End; // линия идёт назад по себе же
    return crossOf(in, point - cp.point) > 0.0 ? Side::Left : Side::Right;
}

} // namespace

ClosestPoint closestPoint(const Polyline& polyline, QPointF point) {
    ClosestPoint best;
    std::size_t i{};
    for(const auto& [from, to]: segments(polyline)) {
        const auto [t, pt] = closestOnSegment(from, to, point);
        if(const double d = distance(point, pt); d < best.distance)
            best = {i, t, pt, d};
        ++i;
    }
    // Одинокая вершина сегментов не даёт, но точкой всё же является.
    if(polyline.size() == 1)
        best = {0, 0.0, polyline.front(), distance(point, polyline.front())};
    return best;
}

bool encloses(const Polylines& contours, QPointF point) {
    // Слева ли точка от хорды. Лежащая на самой хорде -- справа по X (у
    // горизонтальной -- выше): у окружности из двух половин хорда общая, и обе
    // должны ответить одинаково. Для того же и счёт от одного и того же конца.
    auto isLeft = [point](QPointF from, QPointF to) {
        const bool swapped = std::pair{to.x(), to.y()} < std::pair{from.x(), from.y()};
        if(swapped) std::swap(from, to);
        const QPointF d = to - from;
        const double side = crossOf(d, point - from);
        return (side != 0.0 ? side > 0.0 : d.y() != 0.0 ? d.y() < 0.0 : true) != swapped;
    };
    bool inside{};
    for(const Polyline& contour: contours)
        for(auto&& [from, to]: segments(contour)) {
            const bool left = isLeft(from, to);
            // Чётность по хордам...
            if((from.y() > point.y()) != (to.y() > point.y()) && left == (to.y() > from.y())) inside = !inside;
            // ...и поправка на сегмент круга между хордой и дугой.
            if(!from.isArc() || left == (from.bulge > 0.0)) continue; // дуга -- по другую сторону хорды
            if(const auto arc = arcOf(from, to, from.bulge); arc && distance(arc->center, point) < arc->radius)
                inside = !inside;
        }
    return inside;
}

QPointF tangentAt(const Vertex& from, const Vertex& to, double t) {
    if(const auto arc = arcOf(from, to, from.bulge)) {
        const double a = arc->startAngle + arc->theta * t;
        const double s = arc->theta > 0.0 ? 1.0 : -1.0;
        return {-std::sin(a) * s, std::cos(a) * s};
    }
    return unitOf(to - from);
}

std::pair<Polyline, Polyline> splitAt(const Polyline& path, double length) {
    std::pair<Polyline, Polyline> halves;
    auto& [head, tail] = halves;

    if(length <= 0.0) {
        tail = path;
        return halves;
    }

    double rest = length;
    std::size_t i{};
    for(; i + 1 < path.size(); ++i) {
        const double len = segmentLength(path[i], path[i + 1]);
        if(rest < len) break;
        rest -= len;
        head.push_back(path[i]);
    }
    if(i + 1 >= path.size()) { // длины не хватило -- всё в голову
        head = path;
        tail.clear();
        return halves;
    }

    const Vertex from = path[i];
    const Vertex to = path[i + 1];
    const double len = segmentLength(from, to);
    const double t = len > 0.0 ? rest / len : 0.0;

    // Вершина реза: голове достаётся без прогиба (она замыкающая), хвосту --
    // с прогибом остатка дуги.
    Vertex cut{from};
    if(auto arc = arcOf(from, to, from.bulge)) {
        static_cast<QPointF&>(cut) = arc->pointAt(t);
        cut.bulge = bulgeOf(arc->theta * (1.0 - t));
        head.emplace_back(static_cast<const QPointF&>(from), bulgeOf(arc->theta * t));
    } else {
        static_cast<QPointF&>(cut) = from + (to - from) * t;
        cut.bulge = 0.0;
        head.push_back(from);
    }
    head.emplace_back(static_cast<const QPointF&>(cut));
    tail.push_back(cut);
    tail.insert(tail.end(), path.begin() + i + 1, path.end());
    return halves;
}

Polyline openedAt(const Polyline& contour, double length) {
    if(!contour.closed || contour.size() < 2) return contour;
    Polyline open = contour;
    open.closed = false;
    open.emplace_back(static_cast<const QPointF&>(contour.front()));
    auto [head, tail] = splitAt(open, length);
    if(head.empty() || tail.empty()) return open;
    tail.append(head);
    tail.width = contour.width;
    return tail;
}

Polylines oneSide(const Polylines& contours, const Polylines& paths, bool left) {
    std::vector<QRectF> boxes;
    boxes.reserve(paths.size());
    for(const Polyline& path: paths) boxes.push_back(path.boundingRect());

    // Расстояние до габарита -- оценка снизу: линий много, а рядом одна-две.
    auto toBox = [](const QRectF& box, QPointF p) {
        return std::hypot(std::max({box.left() - p.x(), 0.0, p.x() - box.right()}),
            std::max({box.top() - p.y(), 0.0, p.y() - box.bottom()}));
    };
    auto wanted = [&](const Vertex& from, const Vertex& to) {
        const QPointF middle = pointOf(from, to, 0.5);
        ClosestPoint best;
        const Polyline* nearest{};
        for(auto&& [path, box]: std::views::zip(paths, boxes)) {
            if(path.closed || path.size() < 2 || toBox(box, middle) >= best.distance) continue;
            if(const ClosestPoint cp = closestPoint(path, middle); cp.distance < best.distance)
                best = cp, nearest = &path;
        }
        return nearest && sideOf(*nearest, best, middle) == (left ? Side::Left : Side::Right);
    };

    Polylines sides;
    for(const Polyline& contour: contours) {
        const std::size_t n = contour.size();
        if(!contour.closed || n < 2) continue;
        std::vector<char> keep(n);
        for(std::size_t i{}; i < n; ++i) keep[i] = wanted(contour[i], contour[(i + 1) % n]);

        const auto gap = std::ranges::find(keep, char{});
        if(gap == keep.end()) {
            sides.push_back(contour);
            continue;
        }
        // Обход с выброшенного участка: иначе кусок, идущий через начало
        // контура, распался бы надвое.
        const auto start = static_cast<std::size_t>(gap - keep.begin());
        Polyline side;
        auto flush = [&] {
            if(!side.empty()) sides.push_back(std::move(side));
            side = {};
        };
        for(std::size_t k = 1; k <= n; ++k) {
            const std::size_t i = (start + k) % n;
            if(!keep[i]) {
                flush();
                continue;
            }
            if(side.empty()) side.push_back(contour[i]);
            side.back().bulge = contour[i].bulge;
            side.emplace_back(static_cast<const QPointF&>(contour[(i + 1) % n]));
        }
        flush();
    }
    return sides;
}

LeadPath withLeads(const Polyline& contour, double at, double gap, double radius, bool left) {
    if(!contour.closed || contour.size() < 2 || gap <= 0.0 || radius <= 0.0) return {};
    const double turn = left ? 1.0 : -1.0;

    // Размах дуги, конец которой отстоит от сегмента на gap. От прямой:
    // R·(1 - cos) == gap; от окружности -- та же мерка по теореме косинусов.
    auto sweep = [&](const Vertex& from, const Vertex& to) -> std::optional<double> {
        double cosine = 1.0 - gap / radius;
        if(const auto arc = arcOf(from, to, from.bulge)) {
            const double rho = arc->radius;
            if((arc->theta > 0.0) == left) { // отходим к центру
                const double q = rho - radius, end = rho - gap;
                if(q <= 0.0 || end <= 0.0) return {};
                cosine = (end * end - q * q - radius * radius) / (2.0 * q * radius);
            } else {
                const double q = rho + radius, end = rho + gap;
                cosine = (q * q + radius * radius - end * end) / (2.0 * q * radius);
            }
        }
        // Дальше четверти оборота дуга заворачивает назад: радиус мал.
        if(cosine < -1e-9 || cosine >= 1.0) return {};
        return std::acos(cosine);
    };
    // Конец дуги, касающейся контура в point; dir -- от точки касания по ходу
    // (+1, отвод) или против (-1, подвод).
    auto away = [&](QPointF point, QPointF tangent, double angle, double dir) {
        const QPointF normal = QPointF{-tangent.y(), tangent.x()} * turn;
        return point + normal * (radius * (1.0 - std::cos(angle))) + tangent * (dir * radius * std::sin(angle));
    };

    Polyline lap = openedAt(contour, at);
    const auto in = sweep(lap[0], lap[1]);
    if(!in) return {};
    const double lead = radius * *in;
    if(lap.perimeter() <= lead * 2.0) return {};
    // Перекрытие шва -- начало круга ещё раз.
    lap.append(splitAt(lap, lead).first);
    const std::size_t n = lap.size();
    const auto out = sweep(lap[n - 2], lap[n - 1]);
    if(!out) return {};

    LeadPath result{.path = {}, .lead = lead};
    Polyline& path = result.path;
    path.width = contour.width;
    path.emplace_back(away(lap.front(), tangentAt(lap[0], lap[1], 0.0), *in, -1.0), bulgeOf(*in * turn));
    path.insert(path.end(), lap.begin(), lap.end());
    path.back().bulge = bulgeOf(*out * turn);
    path.emplace_back(away(lap.back(), tangentAt(lap[n - 2], lap[n - 1], 1.0), *out, +1.0));
    return result;
}

} // namespace Geo
