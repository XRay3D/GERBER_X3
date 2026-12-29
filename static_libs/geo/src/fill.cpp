// Змейка (Geo::zigzagFill) -- растровое заполнение региона, собранное из
// clipOpen: строки -- открытая змейка ∩ регион, куски границы между
// строками -- контуры региона, разрезанные ГРЕБЁНКОЙ (замкнутая змейка как
// площадь), сшивка -- жадная, направленная, по совпадению концов в пределах
// сварочного допуска.

#include "geo/fill.h"

#include "geo/boolean.h"
#include "geo/cancel.h"
#include "geo/util.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <optional>
#include <ranges>

namespace Geo {

namespace {

// Змейка по габариту: строки через step, соединители за левым/правым краем
// (запас 1 мм), чтобы в регион попадали только горизонтальные куски.
//
// Строки стоят симметрично по высоте, и зазор до края -- не больше половины
// шага. Строк столько, сколько шагов НЕПОЛНЫХ в высоте, но не меньше одной: в
// области уже шага она идёт посередине. Ровно на границу строка не встаёт --
// резка там неустойчива, и строка могла бы пропасть.
//
// К нечётному числу добавляется ещё одна, уже за областью: змейка должна
// вернуться к левому краю, чтобы замкнуться гребёнкой.
std::optional<Polyline> calcZigzag(QRectF rect, double step) {
    const double height = rect.height();
    if(!(height > 0.0) || !std::isfinite(height)) return std::nullopt;
    const int rows = std::max(1, static_cast<int>(std::ceil(height / step - 1e-9)));
    const double top = rect.top() + (height - (rows - 1) * step) * 0.5;
    rect.adjust(-1.0, 0.0, +1.0, 0.0);
    Polyline zigzag;
    for(int row{}; row < rows + rows % 2; ++row) {
        const double y = top + row * step;
        const bool back = row % 2;
        zigzag.emplace_back(back ? rect.right() : rect.left(), y);
        zigzag.emplace_back(back ? rect.left() : rect.right(), y);
    }
    // Замыкающее ребро гребёнки должно пройти ещё левее соединителей.
    zigzag.front().rx() -= step;
    zigzag.back().rx() -= step;
    return zigzag;
}

// Строки: змейка ∩ регион. Куски одной строки наследуют y своего сегмента
// змейки ТОЧНО (интерполяция горизонтали не трогает y), поэтому группировка
// строк по равенству y законна и в double. Направление строк чередуется --
// боустрофедон.
Polylines calcScanLines(const Polygons& region, const Polyline& zigzag) {
    Polylines sl = clipOpen(BooleanOp_::Intersection, {zigzag}, region);
    auto rowY = [](const Polyline& p) { return p.front().y(); };
    auto rowX = [](const Polyline& p) { return p.front().x(); };

    std::ranges::sort(sl, {}, rowY); // vertical sort

    bool toRight{};
    for(auto&& row: sl | std::views::chunk_by([rowY](const Polyline& l, const Polyline& r) { return rowY(l) == rowY(r); })) {
        for(Polyline& piece: row) // fix direction
            if(toRight != (piece.front().x() < piece.back().x()))
                piece.reverse();
        if(toRight) // horizontal sort
            std::ranges::sort(row, {}, rowX);
        else
            std::ranges::sort(row, std::greater{}, rowX);
        toRight = !toRight;
    }
    return sl;
}

// Куски границы региона между соседними строками: контуры, разрезанные
// гребёнкой с ОБЕИХ сторон (внутри неё и вне) -- то есть на каждом
// пересечении со строкой. Направление -- снизу вверх.
Polylines calcFrames(const Polylines& contours, const Polygons& comb) {
    Polylines frames = clipOpen(BooleanOp_::Intersection, contours, comb);
    frames.append_range(clipOpen(BooleanOp_::Difference, contours, comb));

    std::ranges::sort(frames, {}, [](const Polyline& p) { return p.front().y(); }); // vertical sort
    for(auto& path: frames)
        if(path.front().y() > path.back().y())
            path.reverse(); // fix vertical direction
    return frames;
}

// Точки совпадают в пределах сварочного допуска: точки разреза считаются в
// double, и куски строки и границы сходятся не бит-в-бит, как это было на
// целочисленной сетке клиппера, а с погрешностью ~1e-12.
bool joined(const QPointF& a, const QPointF& b) {
    return distance(a, b) <= exitWeldTolerance;
}

// Крышка -- кусок границы ЗА крайней строкой: оба его конца на ней же. Прочим
// кускам направление выставлено снизу вверх, а у крышки низа и верха нет, и
// идёт она так, как шёл контур: к хвосту пути она подходила через раз, по
// чётности числа строк, и полоса у дальней стенки то выбиралась, то нет.
// Крышка берётся в любую сторону.
bool isCap(const Polyline& frame) {
    return std::abs(frame.front().y() - frame.back().y()) <= exitWeldTolerance;
}

// Куда кусок уходит от своего начала: середина первого сегмента выше начала.
// По второй вершине судить нельзя -- у крышки из одной дуги она на той же
// высоте, что и первая.
bool leadsUp(const Polyline& frame) {
    const Vertex &from = frame.front(), &to = frame.at(1);
    const auto arc = arcOf(from, to, from.bulge);
    return (arc ? arc->pointAt(0.5).y() : (from.y() + to.y()) * 0.5) > from.y();
}

// Жадная НАПРАВЛЕННАЯ сшивка (в отличие от Geo::stitch куски не
// переворачиваются -- направление строк уже выставлено): к хвосту пути
// клеится следующая строка, между ними -- восходящий кусок границы; к началу
// пути -- нисходящий. Всё, что не склеилось, остаётся отдельным проходом.
Polylines merge(Polylines&& scanLines, Polylines&& frames) {
    Polylines merged;
    merged.reserve(scanLines.size() / 10);
    std::list<Polyline> bList;
    for(auto&& path: scanLines)
        bList.emplace_back(std::move(path));

    std::list<Polyline> fList;
    for(auto&& path: frames)
        fList.emplace_back(std::move(path));

    while(bList.begin() != bList.end()) {
        merged.resize(merged.size() + 1);
        auto& path = merged.back();
        // Шаг -- только когда кандидат не подошёл: после склейки конец пути
        // новый, и перебор идёт заново, начиная с ПЕРВОГО из оставшихся.
        for(auto bit = bList.begin(); bit != bList.end();) {
            checkCancelled();
            if(!path.empty() && !joined(path.back(), bit->front())) {
                ++bit;
                continue;
            }
            // Polyline::append, не append_range(drop(1)): кусок границы
            // скруглённого кармана начинается дугой, и её прогиб сидит на
            // той самой первой вершине.
            path.append(*bit);
            bList.erase(bit);
            for(auto fit = fList.begin(); fit != fList.end(); ++fit) {
                if(isCap(*fit) && !joined(path.back(), fit->front()) && joined(path.back(), fit->back()))
                    fit->reverse();
                if(joined(path.back(), fit->front()) && (isCap(*fit) ? leadsUp(*fit) : fit->front().y() < fit->at(1).y())) {
                    path.append(*fit);
                    fList.erase(fit);
                    break;
                }
            }
            bit = bList.begin();
        }
        for(auto fit = fList.begin(); fit != fList.end(); ++fit) {
            if(isCap(*fit) && !joined(path.front(), fit->back()) && joined(path.front(), fit->front()))
                fit->reverse();
            if(joined(path.front(), fit->back()) && (isCap(*fit) ? !leadsUp(*fit) : fit->front().y() > fit->at(1).y())) {
                fit->append(path);
                std::swap(*fit, path);
                fList.erase(fit);
                break;
            }
        }
    }
    merged.shrink_to_fit();
    return merged;
}

// Одно связное тело. Каждому -- своя змейка: общая на весь регион центрировалась
// бы по общему габариту, и узкий остров мог бы попасть между её строк.
Polylines fillOne(const Polygon& region, double step, double angle) {
    // Регион подставляется ПОД горизонтальную змейку: поворачиваются его
    // контуры (bulge-вид поворот переживает точно по форме), а регион для
    // резки пересобирается из них.
    Polylines contours = region.contours();
    if(!qFuzzyIsNull(angle)) rotate(contours, angle);
    const Polygons rotated{contours};

    const auto zigzag = calcZigzag(rotated.boundingRect(), step);
    if(!zigzag) return {};

    Polyline combContour{*zigzag};
    combContour.closed = true;
    if(combContour.signedArea() < 0) combContour.reverse();
    const Polygons comb{Polylines{std::move(combContour)}};

    Polylines scanLines = calcScanLines(rotated, *zigzag);
    Polylines frames = calcFrames(contours, comb);
    if(scanLines.empty() || frames.empty()) return {};

    Polylines merged = merge(std::move(scanLines), std::move(frames));
    if(!qFuzzyIsNull(angle)) rotate(merged, -angle);
    return merged;
}

} // namespace

Polylines zigzagFill(const Polygons& region, double step, double angle) {
    if(step <= 0.0) return {};
    Polylines fill;
    for(const Polygon& polygon: region)
        fill.append_range(fillOne(polygon, step, angle));
    return fill;
}

} // namespace Geo
