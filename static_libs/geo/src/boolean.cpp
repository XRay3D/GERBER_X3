// Раздувание и булевы операции поверх обёрток Geo::Polygon/Polygons
// (geo/polygon.h) -- то есть поверх точного CGAL-домена: центры и радиусы
// дуг проходят операции неизменными, дискретизации нет вовсе.
//
// Здесь нет ни одного вызова CGAL напрямую: всё выражается операциями
// региона (|, &, -, ^), разложением офсета в сумму Минковского с кругом
// (geo/src/offsetcapsules.h) и деревом слияний из cgal.h.

#include "geo/boolean.h"
#include "cgal.h" // parallelFor
#include "geo/cancel.h"
#include "geo/equidistant.h"
#include "geo/util.h"
#include "offsetcapsules.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>
#include <ranges>

#include <QtGlobal>

#include <map>

namespace Geo {

namespace {

std::atomic<OffsetMethod> currentOffsetMethod{OffsetMethod::Capsules};

// Куски Минковского границы одной полилинии, раздутой на d.
//
// Исходная окружность -- особый случай: её куски (два полусектора) имели бы
// точно совпадающие радиальные торцы, худший вход для булева движка, тогда
// как раздутая окружность -- это просто диск радиуса R0 + d.
Polylines capsulesOf(const Polyline& poly, double d) {
    if(const auto circle = Offset::fullCircleOf(poly))
        return {Offset::disc(circle->first, circle->second + d)};
    return Offset::capsulesFor(poly, d);
}

// Раздутый регион: R (+) диск(d) = R объединить с кусками ВСЕЙ его границы
// -- и внешней, и границ отверстий. Отсюда и берётся то, что дырка при
// раздувании сжимается: куски её границы заполняют ободок изнутри, а дырка
// тоньше 2d исчезает целиком.
//
// Куски берутся из ПОДАННЫХ контуров, а не из границы самого региона:
// лишние (те, что легли внутри R) объединению не мешают, зато так
// раздуваются и открытые контуры, у которых площади нет вовсе.
Polygons grow(Polygons region, const Polylines& boundary, double d) {
    if(d <= 0.0) return region;
    Polylines parts;
    for(const Polyline& contour: boundary) {
        checkCancelled();
        for(Polyline& capsule: capsulesOf(contour, d))
            parts.push_back(std::move(capsule));
    }
    return region | Cgal::unite(parts);
}

} // namespace

void setOffsetMethod(OffsetMethod method) { currentOffsetMethod = method; }
OffsetMethod offsetMethod() { return currentOffsetMethod; }

Polygons Inflate_::operator()(const Polylines& polylines, double delta) const {
    // Сжатие -- через границу САМОГО региона, а не через поданные контуры:
    // у наложившихся друг на друга контуров общий шов границей уже не
    // является, и вычитание его капсул прорезало бы регион насквозь. Для
    // раздувания та же разница безвредна (лишние капсулы и так внутри), а
    // капсулы открытых контуров там ещё и нужны.
    if(delta < 0.0) return operator()(Polygons{polylines}, delta);
    return grow(Polygons{polylines}, polylines, delta * 0.5);
}

Polygons Inflate_::operator()(const Polylines& polylines) const {
    // Каждая полилиния -- на свою собственную ширину; регион собирается
    // один на весь список, поэтому вложенность (тело/пустота) учитывается
    // сразу и целиком.
    Polygons region{polylines};
    Polylines parts;
    for(const Polyline& poly: polylines) {
        checkCancelled();
        const double d = std::abs(poly.width) * 0.5;
        if(d <= 0.0) continue;
        for(Polyline& capsule: capsulesOf(poly, d)) parts.push_back(std::move(capsule));
    }
    return parts.empty() ? region : region | Cgal::unite(parts);
}

Polygons Inflate_::operator()(const Polygons& region, double delta) const {
    const double d = std::abs(delta) * 0.5;
    if(d <= 0.0) return region;

    if(offsetMethod() == OffsetMethod::Equidistant)
        if(std::optional<Polygons> fast = Equidistant::offset(region, delta))
            return std::move(*fast);

    // Одна и та же полоса вдоль границы -- и наружу, и внутрь: снаружи она
    // прирастает к региону, изнутри съедается из него. Во втором случае
    // остаются ровно те точки региона, что дальше d от его границы, --
    // эрозия без всякого приближения.
    // Полоса нужна с одной стороны границы, и половину дисков на изломах можно
    // не строить вовсе -- см. Offset::capsulesFor.
    return delta > 0.0
        ? region | region.boundaryBand(d, Polygons::Band::Outside)
        : region - region.boundaryBand(d, Polygons::Band::Inside);
}

namespace {

// Свести копии region, разведённые по отрезку от -shift до +shift. Удвоением:
// сдвинутая копия уже сведённого закрывает сразу весь пройденный отрезок, и
// операций выходит логарифм от числа копий. Соседние отстоят не дальше gap.
template <typename Combine>
Polygons sweepSpot(const Polygons& region, QPointF shift, double gap, Combine combine) {
    const double length = 2.0 * std::hypot(shift.x(), shift.y());
    const QPointF dir = shift * (2.0 / length); // единичный: shift -- половина длины
    Polygons swept = translated(region, -shift);
    for(double covered{}; covered < length && !swept.empty();) {
        checkCancelled();
        const double step = std::min(covered + gap, length - covered);
        swept = combine(swept, translated(swept, dir * step));
        // Остаток короче шума округления -- уже не сдвиг.
        covered = length - covered - step < exitWeldTolerance ? length : covered + step;
    }
    return swept;
}

} // namespace

Polygons InflateSpot_::operator()(const Polygons& region, double delta, QPointF shift) const {
    Polygons offset = Inflate(region, delta);
    if(shift.isNull() || offset.empty()) return offset;
    const double gap = std::max(std::abs(delta) * 0.25, exitWeldTolerance);
    return delta > 0.0
        ? sweepSpot(offset, shift, gap, [](const Polygons& l, const Polygons& r) { return l | r; })
        : sweepSpot(offset, shift, gap, [](const Polygons& l, const Polygons& r) { return l & r; });
}

Polygons InflateSpot_::operator()(const Polylines& polylines, double delta, QPointF shift) const {
    Polygons offset = Inflate(polylines, delta);
    if(shift.isNull() || offset.empty() || delta <= 0.0) return offset;
    return sweepSpot(offset, shift, std::max(delta * 0.25, exitWeldTolerance),
        [](const Polygons& l, const Polygons& r) { return l | r; });
}

std::vector<Polygons> InflateSeries_::operator()(const Polygons& region, std::span<const double> deltas) const {
    // Каждому потоку -- СВОЙ экземпляр области, и копии делаются ДО потоков.
    // Разделить один нельзя: у General_polygon_set_2 даже разложение на
    // полигоны (polygons_with_holes, оно внутри boundaryBand) только снаружи
    // const -- BFS-обходчик CGAL метит грани общего арранжемента флагом
    // visited, и два одновременных обхода портят друг друга; результат
    // плывёт от прогона к прогону. Копия глубокая на уровне структуры, но
    // сами точные числа остаются общими ссылками -- у CGAL они
    // потокобезопасны (атомарные счётчики, call_once у ленивых вычислений),
    // поэтому стоит она единицы миллисекунд даже на плотной меди.
    std::vector<Polygons> out(deltas.size());
    for(Polygons& mine: out) mine = region;
    // По одному офсету на поток: элемент здесь -- целая операция над
    // регионом, ей не нужен нижний порог пачки, как у перевода контуров.
    Cgal::parallelFor(deltas.size(), [&](std::size_t i) { out[i] = Inflate(out[i], deltas[i]); }, 1);
    return out;
}

Polygons BooleanOp_::operator()(
    BooleanOp_::ClipType cliptype, BooleanOp_::FillRule fillrule,
    const Polylines& subjects, const Polylines& clips) {
    // Правило заливки применимо ровно здесь -- на СЫРЫХ контурах, пока
    // вложенность ещё не разобрана. Дальше её несёт сам регион.
    auto toRegion = [fillrule](const Polylines& contours) {
        return fillrule == FillRule::EvenOdd ? evenOdd(contours) : Polygons{contours};
    };
    return operator()(cliptype, fillrule, toRegion(subjects), toRegion(clips));
}

Polygons BooleanOp_::operator()(
    BooleanOp_::ClipType cliptype, BooleanOp_::FillRule fillrule,
    const Polygons& subjects, const Polygons& clips) {
    // Правило заливки задаётся уже самим регионом (вложенность разобрана
    // при его построении), так что различать здесь нечего. Кому нужен
    // even-odd от СЫРЫХ контуров -- см. Geo::evenOdd: перегрузка от Polylines
    // выше уже пропускает их через него.

    Polygons result = subjects;
    switch(cliptype) {
    case ClipType::NoClip      : break;
    case ClipType::Union       : result |= clips; break;
    case ClipType::Intersection: result &= clips; break;
    case ClipType::Difference  : result -= clips; break;
    case ClipType::Xor         : result ^= clips; break;
    }
    return result;
}

namespace {

// Точки контура: дуги дробятся на хорды. Нужно лишь для следа ПРЯМОУГОЛЬНОГО
// инструмента -- у круглого след строится точно, суммой Минковского с диском
// (Inflate), и дробить там нечего.
std::vector<QPointF> flatten(const Polyline& path) {
    std::vector<QPointF> points;
    if(path.empty()) return points;

    points.push_back(path.front());
    for(auto&& [from, to]: segments(path)) {
        if(const auto arc = arcOf(from, to, from.bulge)) {
            const int steps = std::max(2, static_cast<int>(std::ceil(std::abs(arc->theta) / (pi / 8))));
            for(int i = 1; i <= steps; ++i) points.push_back(arc->pointAt(double(i) / steps));
        } else
            points.push_back(to);
    }
    return points;
}

} // namespace

Polygons sweepRectangle(const Polyline& path, double width, double height) {
    const std::vector<QPointF> points = flatten(path);
    if(points.empty() || width <= 0.0 || height <= 0.0) return {};

    const double w = width / 2.0, h = height / 2.0;
    auto corners = [w, h](QPointF c) {
        return std::array{
            QPointF{c.x() - w, c.y() - h},
            QPointF{c.x() + w, c.y() - h},
            QPointF{c.x() + w, c.y() + h},
            QPointF{c.x() - w, c.y() + h}
        };
    };

    Polylines swept;
    if(points.size() == 1) {
        swept.push_back(rectangle(width, height, points.front()));
    } else {
        swept.reserve(points.size() - 1);
        for(std::size_t i = 1; i < points.size(); ++i) {
            std::vector<QPointF> box;
            box.reserve(8);
            for(QPointF p: corners(points[i - 1])) box.push_back(p);
            for(QPointF p: corners(points[i])) box.push_back(p);
            if(Polyline hull = convexHull(std::move(box)); !hull.empty())
                swept.push_back(std::move(hull));
        }
    }
    // Все куски -- тела, так что регион собирается одним объединением, а не
    // цепочкой из стольких же булевых операций.
    return Polygons{swept};
}

//------------------------------------------------------------------------------
// Нормализация чертёжной геометрии (см. geo/boolean.h).

namespace {

// Обрывок, вернувшийся в свою стартовую точку (в допуске glue), -- контур,
// если тела из него хватает: без хвоста-дубля три вершины, либо две, но с
// дугой: окружность в bulge-виде -- ровно две вершины с прогибом +-1, и
// именно так её приносит гербер (две половинки или один оборот). Две вершины
// без дуг -- линия туда-обратно, не контур. Порог «больше трёх вершин»
// здесь оставлял отверстия открытыми путями: профиль обходил их с обеих
// сторон, карман терял вовсе.
bool returnsToStart(const Polyline& p, double glue) {
    if(p.size() < 3 || distance(p.front(), p.back()) > glue) return false;
    const std::size_t body = p.size() - 1;
    return body >= 3 || std::ranges::any_of(p | std::views::take(body), &Vertex::isArc);
}

// Снимает хвост-дубль (и неточный -- в допуске он тот же старт; у KiCad стык
// линии и дуги расходится на десятки нанометров, и close() сам такой дубль
// не снимет -- остался бы шов-сегмент в доли микрона) и замыкает. Прогиб
// замыкающего сегмента лежит на предпоследней вершине, у хвоста его нет --
// терять нечего. У УЖЕ замкнутого контура хвост -- настоящая вершина, не
// дубль: там только close().
Polyline& closeRing(Polyline& p) {
    if(!p.closed && static_cast<const QPointF&>(p.front()) != p.back()) p.pop_back();
    return p.close();
}

// Петля на конце цепочки: последняя вершина легла на одну из внутренних. Петля
// отрезается от chain и возвращается замкнутой, пусто -- петли нет. Обрывок
// мельче допуска петлёй не считается: это тот же узел, а не контур.
std::optional<Polyline> cutTailLoop(Polyline& chain, double glue) {
    if(chain.size() < 4) return {};
    auto inner = std::ranges::subrange(chain.begin() + 1, chain.end() - 2);
    const auto node = std::ranges::min_element(inner, {}, [&chain](const Vertex& v) { return distance(v, chain.back()); });
    if(distance(*node, chain.back()) > glue) return {};

    Polyline loop;
    loop.width = chain.width;
    loop.assign(node, chain.end());
    const QRectF bounds = loop.boundingRect();
    if(!returnsToStart(loop, glue) || std::max(bounds.width(), bounds.height()) <= glue * 2.0) return {};

    node->bulge = 0.0; // дуга из узла ушла вместе с петлёй
    chain.erase(node + 1, chain.end());
    closeRing(loop);
    return loop;
}

} // namespace

void stitch(Polylines& polylines, double glue, bool loops) {
    // Кусок, приехавший уже кольцом, -- контур: к нему ничего не клеится.
    if(loops)
        for(Polyline& polyline: polylines)
            if(!polyline.closed && returnsToStart(polyline, glue)) closeRing(polyline);

    auto joinable = [glue](QPointF a, QPointF b) { return distance(a, b) <= glue; };

    bool merged;
    do {
        merged = false;
        for(std::size_t i{}; i < polylines.size() && !merged; ++i) {
            if(polylines[i].closed || polylines[i].size() < 2) continue;
            for(std::size_t j{}; j < polylines.size(); ++j) {
                if(i == j || polylines[j].closed || polylines[j].size() < 2) continue;

                Polyline& a = polylines[i];
                Polyline b = polylines[j];

                if(joinable(a.back(), b.front())) {
                } else if(joinable(a.back(), b.back())) {
                    b.reverse();
                } else if(joinable(a.front(), b.back())) {
                    a.reverse(), b.reverse();
                } else if(joinable(a.front(), b.front())) {
                    a.reverse();
                } else
                    continue;

                // Только Polyline::append: прогиб стыка -- у первой вершины
                // куска, и ручной insert(begin() + 1, …) его выбрасывал --
                // дуга габарита уходила хордой, если кусок приклеивался
                // перевёрнутым.
                a.append(b);
                Polylines found;
                if(loops) {
                    if(returnsToStart(a, glue))
                        closeRing(a);
                    else {
                        if(auto loop = cutTailLoop(a, glue)) found.push_back(std::move(*loop));
                        a.reverse(); // узел мог оказаться и у другого конца
                        if(auto loop = cutTailLoop(a, glue)) found.push_back(std::move(*loop));
                        a.reverse();
                    }
                }
                polylines.erase(polylines.begin() + j);
                polylines.append_range(std::move(found));
                merged = true;
                break;
            }
        }
        checkCancelled(); // склейка квадратична по числу обрывков
    } while(merged);

    // Замкнувшийся сам на себя обрывок -- это контур, а не линия.
    for(Polyline& polyline: polylines)
        if(returnsToStart(polyline, glue)) closeRing(polyline);
}

namespace {

// Тот же ли это контур: та же замкнутая граница, возможно начатая с другого
// узла -- стартовая вершина в чертеже произвольна. Оба контура уже приведены
// к одному обходу (ccw в evenOdd), так что встречный дубликат сюда попадает
// тоже. Сверяются и прогибы: у двух разных дуг через одни и те же вершины
// совпадать нечему.
bool sameContour(const Polyline& a, const Polyline& b, double tolerance) {
    if(a.size() != b.size()) return false;
    const std::size_t n = a.size();

    auto matchFrom = [&](std::size_t shift) {
        for(std::size_t i{}; i < n; ++i) {
            const Vertex& va = a[i];
            const Vertex& vb = b[(i + shift) % n];
            if(distance(va, vb) > tolerance) return false;
            if(std::abs(va.bulge - vb.bulge) > tolerance) return false;
        }
        return true;
    };

    for(std::size_t shift{}; shift < n; ++shift)
        if(distance(a.front(), b[shift]) <= tolerance && matchFrom(shift))
            return true;
    return false;
}

} // namespace

Polygons evenOdd(const Polylines& contours) {
    // Годные тела -- в точный домен, в несколько потоков: контуры друг о
    // друге ничего не знают.
    Polylines bodies(contours.size());
    std::vector<std::optional<Cgal::GPoly>> exact(contours.size());
    Cgal::parallelFor(contours.size(), [&](std::size_t i) {
        const Polyline& contour = contours[i];
        // Порога по числу вершин здесь быть не может: в bulge-виде окружность
        // -- это ДВЕ вершины с прогибом 1 (полный оборот прогибом не
        // выражается, см. Geo::circle), и «меньше трёх -- не контур» выкидывало
        // бы ровно её. Годность решает toGPoly; что он не взял, чинится ниже.
        if(!contour.isClosed() || contour.size() < 2) return;
        // Ориентация не значит НИЧЕГО: каждый контур входит телом, а дырки
        // получаются сами -- вложенный контур накрывает точку второй раз.
        bodies[i] = contour;
        if(bodies[i].signedArea() < 0) bodies[i].reverse();
        exact[i] = Cgal::toGPoly(bodies[i], false);
    });

    // Дубликаты отсеиваются до счёта чётности, иначе контур, нарисованный
    // ДВАЖДЫ (обычный мусор чертежа -- новая линия обведена поверх старой),
    // взаимно уничтожился бы: два накрытия -- пустота. Для чертежа же это всё
    // одна линия, поэтому из совпадающих контуров остаётся первый; нечётные
    // копии безвредны и так, но правило одно на всех -- так предсказуемее.
    //
    // Допуск дубликата -- сварочный допуск выхода из точного домена: чьи
    // вершины неотличимы на выходе, те и есть одна линия. У таких контуров и
    // самая левая вершина общая с тем же допуском, поэтому сверять нужно лишь
    // соседей по ней, а не всех со всеми.
    std::vector<Cgal::GPoly> parts;
    Polylines broken; // касаются сами себя: вырез, вставший к краю одной точкой
    std::multimap<double, std::size_t> seen; // левый край -> индекс тела
    for(std::size_t i{}; i < bodies.size(); ++i) {
        const Polyline& body = bodies[i];
        if(body.empty()) continue;
        const double left = std::ranges::min(body | std::views::transform([](const Vertex& v) { return v.x(); }));
        const std::ranges::subrange near{seen.lower_bound(left - exitWeldTolerance), seen.upper_bound(left + exitWeldTolerance)};
        auto seenAlready = [&](std::size_t j) { return sameContour(bodies[j], body, exitWeldTolerance); };
        if(std::ranges::any_of(near | std::views::values, seenAlready)) continue;
        seen.emplace(left, i);
        if(exact[i]) parts.push_back(std::move(*exact[i]));
        else broken.push_back(body);
        checkCancelled();
    }
    Polygons region = Cgal::parity(std::move(parts));
    for(const Polyline& contour: broken) region ^= Cgal::mended(contour);
    return region;
}

Polylines splitSelfTouching(const Polyline& contour) {
    if(!contour.closed || contour.size() < 3) return {contour};

    using Key = std::pair<double, double>;
    auto keyOf = [](const Vertex& v) { return Key{v.x(), v.y()}; };

    // Шип: в вершине b контур разворачивается и идёт назад по той же прямой
    // -- конец короткого плеча лежит на длинном. Площади у шипа нет, а
    // самокасание есть. KiCad оставляет такие в заливке зон: шаг в одну
    // единицу файла (10 нм) назад на стыке прямой со скруглением.
    auto isSpike = [](const Vertex& a, const Vertex& b, const Vertex& c) {
        if(a.isArc() || b.isArc()) return false; // только прямые плечи
        const QPointF ab = a - b, cb = c - b;
        if(QPointF::dotProduct(ab, cb) <= 0.0) return false; // не разворот
        const double longer = std::max(std::hypot(ab.x(), ab.y()), std::hypot(cb.x(), cb.y()));
        return std::abs(ab.x() * cb.y() - ab.y() * cb.x()) <= longer * Cgal::weldTolerance;
    };
    auto trimSpikes = [&](Polyline& loop) {
        for(std::size_t i{}; loop.size() >= 3 && i < loop.size();) {
            const std::size_t n = loop.size();
            if(isSpike(loop[(i + n - 1) % n], loop[i], loop[(i + 1) % n])) {
                loop.erase(loop.begin() + static_cast<std::ptrdiff_t>(i));
                i = i ? i - 1 : 0; // сосед слева мог сам стать шипом
            } else
                ++i;
        }
        // Стык через начало: срезанный в конце шип меняет соседа первой вершины.
        while(loop.size() >= 3 && isSpike(loop.back(), loop.front(), loop[1]))
            loop.erase(loop.begin());
    };

    Polylines loops;
    auto take = [&](Polyline&& loop) {
        trimSpikes(loop);
        if(loop.size() < 2) return;
        loop.closed = true;
        loop.width = contour.width;
        // Перемычка туда и обратно: площади нет, а с лишней вершиной на
        // одном из ходов она выходит ниточкой -- отсюда порог, а не ноль.
        if(std::abs(loop.signedArea()) <= loop.perimeter() * exitWeldTolerance) return;
        loops.push_back(std::move(loop));
    };

    // Незамкнутый пока хвост обхода. Точки в нём попарно различны: всякий
    // повтор тут же снимает петлю.
    Polyline stack;
    std::map<Key, std::size_t> seen; // точка -> её место в stack
    for(const Vertex& v: contour) {
        const auto it = seen.find(keyOf(v));
        if(it == seen.end()) {
            seen.emplace(keyOf(v), stack.size());
            stack.push_back(v);
            continue;
        }
        const auto from = stack.begin() + static_cast<std::ptrdiff_t>(it->second);
        Polyline loop(from, stack.end());
        for(auto gone = from + 1; gone != stack.end(); ++gone) seen.erase(keyOf(*gone));
        stack.erase(from + 1, stack.end());
        // Вершина стыка остаётся в хвосте, но ребро из неё теперь другое --
        // то, что выходит из её ПОВТОРА.
        stack.back().bulge = v.bulge;
        take(std::move(loop));
    }
    take(std::move(stack));
    return loops;
}

Polygons fromSelfTouching(const Polyline& contour) {
    const Polylines loops = splitSelfTouching(contour);
    if(loops.size() == 1) return Polygons{Polygon{loops.front()}};
    return evenOdd(loops);
}

Normalized normalize(Polylines polylines, double glue) {
    std::erase_if(polylines, [](const Polyline& p) { return p.size() < 2; });

    auto isClosed = [glue](const Polyline& p) { return p.closed || returnsToStart(p, glue); };

    // Сперва отбираем уже замкнутое, потом склеиваем остальное: склейка
    // квадратична, и гонять её по тому, что и так замкнуто, незачем.
    Polylines closed;
    for(std::size_t i{}; i < polylines.size();)
        if(isClosed(polylines[i])) {
            closeRing(closed.emplace_back(std::move(polylines[i])));
            polylines.erase(polylines.begin() + i);
        } else
            ++i;

    stitch(polylines, glue);

    Normalized result;
    for(Polyline& p: polylines)
        if(isClosed(p)) closeRing(closed.emplace_back(std::move(p)));
        else result.open.emplace_back(std::move(p));

    result.region = evenOdd(closed);
    return result;
}

Polygons silhouette(const Polygons& region) {
    Polylines outers;
    for(const Polygon& body: region.all())
        outers.push_back(body.outer());
    return Polygons{outers};
}

Polygons withoutSmall(const Polygons& region, double size) {
    const double minArea = size * size * std::numbers::pi;
    const double minPerimeter = size * 4.0;
    std::vector<Polygon> kept;
    for(const Polygon& body: region.all())
        if(std::abs(body.area()) >= minArea || body.perimeter() >= minPerimeter)
            kept.push_back(body);
    return kept.empty() ? Polygons{} : Polygons{std::span<const Polygon>{kept}};
}

} // namespace Geo
