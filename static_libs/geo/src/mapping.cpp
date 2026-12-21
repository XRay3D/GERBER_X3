#include "geo/mapping.h"

#include "geo/util.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace Geo {

namespace {

// Доли куска, в которых меряется отклонение. Середина не входит: через неё
// дуга проведена. Набор нечётный по смыслу ошибки -- у «трёхточечной» дуги она
// наибольшая как раз около четвертей.
constexpr std::array samples{0.125, 0.25, 0.375, 0.625, 0.75, 0.875};

// Предел дробления: 2^14 кусков на сегмент -- это уже не кривая, а разрыв в
// отображении, и дальше делить бессмысленно.
constexpr int maxDepth = 14;

double toChord(QPointF p, QPointF a, QPointF b) {
    const QPointF d = b - a;
    const double len2 = QPointF::dotProduct(d, d);
    if(len2 <= 0.0) return distance(p, a);
    const double t = std::clamp(QPointF::dotProduct(p - a, d) / len2, 0.0, 1.0);
    return distance(p, a + d * t);
}

// Прогиб дуги a -> b, проходящей через m. По теореме о вписанном угле поворот
// хода в ЛЮБОЙ точке дуги равен половине её размаха, а прогиб -- тангенс
// четверти размаха.
double bulgeThrough(QPointF a, QPointF m, QPointF b) {
    const QPointF in = m - a, out = b - m;
    const double turn = std::atan2(in.x() * out.y() - in.y() * out.x(), QPointF::dotProduct(in, out));
    return std::tan(turn * 0.5);
}

class Fitter {
public:
    Fitter(double tolerance, Polyline& out)
        : tolerance_{tolerance}
        , out_{out} { }

    // Кусок [t0, t1] кривой, заданной параметрически; a и b -- его концы.
    // straight -- в оригинале это прямая. В out_ кладётся начальная вершина каждого получившегося куска,
    // конечную положит следующий.
    template <typename Point>
    void fit(const Point& point, bool straight, double t0, double t1, QPointF a, QPointF b, int depth = 0) {
        const QPointF m = point(std::midpoint(t0, t1));
        std::array<QPointF, samples.size()> probe;
        std::ranges::transform(samples, probe.begin(), [&](double k) { return point(std::lerp(t0, t1, k)); });

        auto onChord = [&](double tolerance) {
            return toChord(m, a, b) <= tolerance
                && std::ranges::all_of(probe, [&](QPointF p) { return toChord(p, a, b) <= tolerance; });
        };
        // Прямая остаётся прямой, пока укладывается в допуск. Дуге хорда
        // полагается только при настоящем вырождении: иначе мелкие скругления
        // размером с допуск превращались бы в изломы.
        if(onChord(straight ? tolerance_ : exitWeldTolerance * 1e-3)) {
            out_.emplace_back(a);
            return;
        }

        const double bulge = bulgeThrough(a, m, b);
        // Больше полуокружности одной дугой не берём: середина на ней плохо
        // держит форму.
        if(std::abs(bulge) <= 1.0 + 1e-6)
            if(const auto arc = arcOf(a, b, bulge); arc
                && std::ranges::all_of(probe, [&](QPointF p) { return std::abs(distance(p, arc->center) - arc->radius) <= tolerance_; })) {
                out_.emplace_back(a, bulge);
                return;
            }

        if(depth == maxDepth) {
            out_.emplace_back(a);
            return;
        }
        const double mid = std::midpoint(t0, t1);
        fit(point, straight, t0, mid, a, m, depth + 1);
        fit(point, straight, mid, t1, m, b, depth + 1);
    }

private:
    const double tolerance_;
    Polyline& out_;
};

} // namespace

Polyline mapped(const Polyline& polyline, const Mapping& map, double tolerance) {
    Polyline out;
    out.closed = polyline.closed;
    out.width = polyline.width;
    if(polyline.empty()) return out;
    out.reserve(polyline.size());

    Fitter fitter{std::max(tolerance, exitWeldTolerance), out};
    for(auto&& [from, to]: segments(polyline)) {
        const QPointF a = from, b = to;
        if(const auto arc = arcOf(a, b, from.bulge))
            fitter.fit([&](double t) { return map(arc->pointAt(t)); }, false, 0.0, 1.0, map(a), map(b));
        else
            fitter.fit([&](double t) { return map(a + (b - a) * t); }, true, 0.0, 1.0, map(a), map(b));
    }
    // Последняя вершина незамкнутой (или единственная) сегмента не начинает.
    if(!polyline.closed || polyline.size() == 1)
        out.emplace_back(map(polyline.back()));
    return out;
}

Polylines mapped(const Polylines& polylines, const Mapping& map, double tolerance) {
    Polylines out;
    out.reserve(polylines.size());
    for(const Polyline& polyline: polylines) out.emplace_back(mapped(polyline, map, tolerance));
    return out;
}

Polyline fitted(const std::function<QPointF(double)>& curve, double from, double to, double tolerance) {
    Polyline out;
    const QPointF a = curve(from), b = curve(to);
    Fitter{tolerance, out}.fit(curve, false, from, to, a, b);
    out.emplace_back(b);
    return out;
}

} // namespace Geo
