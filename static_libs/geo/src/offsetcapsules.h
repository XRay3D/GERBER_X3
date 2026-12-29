#pragma once

// Разложение офсета в сумму Минковского с кругом.
//
// CGAL умеет точные булевы операции над дуговыми полигонами, но не умеет
// офсетить их напрямую. Зато офсет фигуры на d -- это в точности её сумма
// Минковского с кругом радиуса d, а такая сумма для полилинии собирается
// из элементарных кусков: тело каждого ребра (прямоугольник для прямого,
// кольцевой сектор для дугового) плюс диск вокруг каждой вершины. Их
// объединение и есть раздутая фигура -- уже точным движком.
//
// Куски намеренно строятся БЕЗ полуокружных колпачков на торцах рёбер:
// скругления дают отдельные ПОЛНЫЕ диски вокруг вершин, и тогда у общей
// вершины двух рёбер обе стороны получают буквально одну и ту же окружность
// (диск задан лишь центром и радиусом), а не две «почти одинаковые» дуги,
// построенные из разных троек точек, чей микрозигзаг потом ломает
// объединение.
//
// Все дуги результата лежат ТОЧНО на окружностях R0 +- d вокруг исходных
// центров дуг и на окружностях радиуса d вокруг исходных вершин.
//
// Здесь только Qt/Geo-типы -- никаких зависимостей от геометрических
// библиотек.

#include "geo/polyline.h"

#include <cmath>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

namespace Geo::Offset {

// Замкнутый контур против часовой стрелки (канон для тела).
inline Polyline ccw(Polyline poly) {
    poly.closed = true;
    if(poly.size() > 1 && poly.signedArea() < 0.0) poly.reverse();
    return poly;
}

// Полный круг радиуса d вокруг точки -- скругление вершины, а заодно и
// цельный офсет исходной окружности.
inline Polyline disc(QPointF center, double d) {
    Polyline out;
    out.closed = true;
    out.emplace_back(QPointF(center.x() - d, center.y()), 1.0);
    out.emplace_back(QPointF(center.x() + d, center.y()), 1.0);
    return out;
}

// Замкнутая полилиния из двух вершин с одинаковым прогибом +-1 -- полная
// окружность; возвращает её центр и радиус. Офсет такой полилинии -- сразу
// один диск радиуса R0 + d вместо пары полусекторов, чьи точно совпадающие
// радиальные торцы -- худший случай для любого булева движка.
inline std::optional<std::pair<QPointF, double>> fullCircleOf(const Polyline& poly) {
    if(!poly.closed || poly.size() != 2) return std::nullopt;
    const double b = poly[0].bulge;
    if(poly[1].bulge != b || std::abs(std::abs(b) - 1.0) > 1e-12) return std::nullopt;
    const QPointF center((poly[0].x() + poly[1].x()) / 2.0, (poly[0].y() + poly[1].y()) / 2.0);
    const double radius = std::hypot(poly[1].x() - poly[0].x(), poly[1].y() - poly[0].y()) / 2.0;
    if(radius <= 0.0) return std::nullopt;
    return std::pair{center, radius};
}

// Тело одного ребра (from -> to, прогиб у from), раздутое на d. Торцы --
// прямые; скругления концов дают диски вершин, см. capsulesFor(poly, d).
inline Polylines capsulesFor(const Vertex& from, QPointF to, double d) {
    Polylines out;
    const double dx = to.x() - from.x();
    const double dy = to.y() - from.y();
    const double chord = std::hypot(dx, dy);

    if(chord < 1e-12) return out; // вырожденное ребро: хватит дисков вершин

    if(from.bulge == 0.0) {
        // Прямое ребро -- прямоугольник (против часовой стрелки: первая
        // сторона справа по ходу).
        const QPointF nR(dy / chord * d, -dx / chord * d); // правая нормаль * d
        Polyline quad;
        quad.closed = true;
        quad.emplace_back(QPointF(from) + nR, 0.0);
        quad.emplace_back(to + nR, 0.0);
        quad.emplace_back(to - nR, 0.0);
        quad.emplace_back(QPointF(from) - nR, 0.0);
        out.push_back(std::move(quad));
        return out;
    }

    // Дуговое ребро -- кольцевой сектор между R0 - d и R0 + d.
    const double theta = 4.0 * std::atan(from.bulge);
    const double sagitta = from.bulge * chord / 2.0;
    const double radius = chord / (2.0 * std::abs(std::sin(theta / 2.0)));
    const QPointF n(dy / chord, -dx / chord);
    const QPointF mid((QPointF(from) + to) / 2.0);
    const QPointF center = mid + n * (sagitta - std::copysign(radius, from.bulge));

    const double a0 = std::atan2(from.y() - center.y(), from.x() - center.x());
    const double a1 = a0 + theta;
    auto at = [&](double a, double r) {
        return QPointF(center.x() + r * std::cos(a), center.y() + r * std::sin(a));
    };

    if(radius - d < 1e-9) {
        // Внутренняя окружность вырождается (R0 <= d): до дуги достаёт и сам
        // центр, так что дырке взяться неоткуда. Тело такого ребра -- СЕКТОР:
        // внешняя дуга R0 + d того же размаха, замкнутая на центр двумя
        // радиусами.
        //
        // Он и есть точная часть суммы Минковского. Точка внутри сектора лежит
        // под тем же углом, что и дуга, на расстоянии r <= R0 + d от центра, а
        // значит не дальше |r - R0| <= d от самой дуги (при R0 <= d нижняя
        // граница не мешает: r >= 0 >= R0 - d). Всё, что осталось -- точки ВНЕ
        // углового размаха, -- накрыто дисками вершин, а их вызывающий ставит
        // на каждый конец ребра.
        //
        // Прежде дугу здесь резали на хорды по 0.3 рад и раздували каждую как
        // прямую. Это и было то самое крошево: вместо одной дуги R0 + d --
        // цепочка колпачков радиуса d вокруг точек разбиения, разделённых
        // прямыми (gerber1.gbr, фреза 0.5 мм: исходная дуга R = 0.127 в 36
        // градусов выходила ЧЕТЫРЬМЯ дугами радиуса 0.25 с прямыми между
        // ними). Ради этого точный домен и заводили.
        //
        // Прогиб берётся ИСХОДНЫЙ: theta = 4*atan(bulge), обратное к нему
        // tan(theta/4) -- он же и есть, только через два округления.
        Polyline pie;
        pie.closed = true;
        pie.emplace_back(at(a0, radius + d), from.bulge); // внешняя дуга
        pie.emplace_back(at(a1, radius + d), 0.0);        // радиус к центру
        pie.emplace_back(center, 0.0);                    // и обратно к началу
        out.push_back(ccw(std::move(pie)));
        return out;
    }

    Polyline sector;
    sector.closed = true;
    sector.emplace_back(at(a0, radius + d), from.bulge);  // внешняя дуга (тот же размах)
    sector.emplace_back(at(a1, radius + d), 0.0);         // торец у to
    sector.emplace_back(at(a1, radius - d), -from.bulge); // внутренняя дуга (обратно)
    sector.emplace_back(at(a0, radius - d), 0.0);         // торец у from
    out.push_back(ccw(std::move(sector)));
    return out;
}

// Торцевые точки соседних капсул, сошедшиеся на ГЛАДКОМ стыке, сводятся в
// одну побитно.
//
// На таком стыке (дуга переходит в отрезок по касательной) торец одной
// капсулы и торец другой -- это математически один и тот же отрезок поперёк
// границы. Считаются же они разными путями: у дуги -- из центра, радиуса и
// угла, у отрезка -- сложением с нормалью, -- и расходятся в последних битах.
// Для объединения это не «почти одно и то же», а два разных места: у стыка
// заводится микрогрань, и наружу она выходит вырожденной кривой. На меди
// такие микрокривые составляли пятую часть всего, что материализовалось из
// точного домена.
//
// Порог здесь НЕ станочный и НЕ выходной (exitWeldTolerance, 1e-4 мм, шаг
// сетки G-кода), хотя соблазн взять его велик: мол, точнее пятого знака
// механика всё равно не отработает. Сводятся тут не «достаточно близкие»
// точки, а ОДНА И ТА ЖЕ точка, посчитанная дважды разными формулами, и
// расходятся её копии на единицы ULP. Порог обязан накрыть этот разброс и
// больше ничего.
//
// Замерено на меди (микрокривых на выходе из точного домена, меньше --
// лучше): 1e-15 -- 2076, 1e-12 -- 1413, 1e-9 -- 1401, 1e-8 -- 1403,
// 1e-7 -- 1610, от 1e-6 до 1e-4 -- 1660. Слева от плато порог не дотягивается
// до собственного разброса копий, справа начинает слеплять РАЗНЫЕ точки:
// короткое ребро схлопывается торцами, и объединение получает новый мусор
// вместо убранного. Взято 1e-9 -- середина плато, оно же с запасом накрывает
// ULP координат размером с любую плату.
//
// Сводится БЛИЖАЙШАЯ точка, а не первая подошедшая: у стыка сходятся два
// торца, и промах отправил бы точку на чужой.
//
// Точку даёт та капсула, что построена от ДУГИ: её координата выведена из той
// самой геометрии, которой стык и задан.
inline constexpr double coincident = 1e-9;

inline void weldJoint(const Polyline& donor, Polyline& taker) {
    for(Vertex& t: taker) {
        const Vertex* best{};
        double bestDist = coincident;
        for(const Vertex& s: donor)
            if(const double d = std::hypot(s.x() - t.x(), s.y() - t.y()); d < bestDist)
                best = &s, bestDist = d;
        if(best) t.rx() = best->x(), t.ry() = best->y();
    }
}

// Все куски офсета одной полилинии: тела рёбер плюс диски стыков. Сам
// полигон замкнутой полилинии вызывающий добавляет отдельно.
//
// Диск -- скругление стыка: он заполняет клин, который тела соседей на изломе
// оставляют между собой. На ГЛАДКОМ стыке (касательные соседей совпали --
// дуга переходит в отрезок) клина нет, и диск там не просто лишний: его
// окружность КАСАЕТСЯ рельсов обоих соседей, а касание -- худший вход для
// свипа, вместо честного пересечения он получает пару почти совпавших точек и
// плодит на них микрограни. Гладкому стыку диск не ставится, торцы соседей
// сводятся в один (weldJoint).
//
// Диск всё же нужен, когда сосед:
//   * дуга радиусом не больше d. Её тело -- сектор от центра (см. выше), и
//     то, что вне углового размаха, держится только на дисках концов;
//   * короче допуска вывода. Тело строится по хорде, а хорда такой длины
//     состоит из округления координат: торец на расстоянии d уходит от
//     соседнего дальше порога сварки, и между телами остаётся щель на весь
//     радиус. Вылеченный контур таких рёбер не несёт, но полилинию сюда
//     подают и как есть.
//
// `side` -- с какой стороны от хода полоса нужна вызывающему. Когда нужна одна,
// половина дисков лишняя: на изломе клин открывается только с ВНЕШНЕЙ стороны
// поворота, а с внутренней тела соседей перекрываются сами. Точка внутренней
// стороны не дальше d от вершины смотрит на одно из двух рёбер под углом
// меньше прямого, значит её проекция легла на это ребро, а до него ближе d --
// она в его теле. Верно это, пока ребро не короче d (иначе проекция уходит за
// его дальний конец) и пока оба соседа -- отрезки; в прочих случаях диск
// остаётся. Остаётся он и на изломе в доли микрорадиана: там знак поворота
// состоит из округления.
enum class Side {
    Both,
    Left,
    Right
};

inline Polylines capsulesFor(const Polyline& poly, double d, Side side = Side::Both) {
    Polylines out;
    if(poly.empty()) return out;
    const std::size_t n = poly.size();

    // Окружность радиусом не больше d: полоса вдоль неё -- сплошной круг.
    if(const auto circle = fullCircleOf(poly); circle && circle->second - d < 1e-9) {
        out.push_back(disc(circle->first, circle->second + d));
        return out;
    }

    struct Edge {
        QPointF leave, arrive; // касательные в начале и в конце, по ходу
        bool rough{true};      // стыку с этим ребром диск нужен всегда
        bool covers{};         // отрезок не короче d: внутреннюю сторону излома накрывает сам
    };
    const std::size_t edges = poly.closed && n > 1 ? n : n - 1;
    std::vector<Edge> info(edges);
    Polylines bodies;
    std::vector<char> fromArc;

    for(std::size_t i{}; i < edges; ++i) {
        const Vertex& from = poly[i];
        const QPointF to = poly[(i + 1) % n];
        const double dx = to.x() - from.x(), dy = to.y() - from.y();
        const double chord = std::hypot(dx, dy);
        for(Polyline& body: capsulesFor(from, to, d)) {
            bodies.push_back(std::move(body));
            fromArc.push_back(from.isArc());
        }
        if(chord < 1e-4) continue;

        // Касательная дуги -- хорда, повёрнутая на половину размаха: в начале
        // назад, в конце вперёд. Центр для этого не нужен, а он у пологой
        // дуги и есть самое шаткое число.
        const double half = 2.0 * std::atan(from.bulge);
        const double c = std::cos(half), s = std::sin(half);
        const QPointF dir{dx / chord, dy / chord};
        Edge& edge = info[i];
        edge.leave = {dir.x() * c + dir.y() * s, dir.y() * c - dir.x() * s};
        edge.arrive = {dir.x() * c - dir.y() * s, dir.y() * c + dir.x() * s};
        edge.rough = from.isArc() && chord / (2.0 * std::abs(s)) - d < 1e-9;
        edge.covers = !from.isArc() && chord >= d;
    }

    for(std::size_t i{}; i < n; ++i) {
        const bool end = !poly.closed && (i == 0 || i + 1 == n);
        bool spared{};
        if(!end && edges > 1) {
            const Edge& prev = info[(i + edges - 1) % edges];
            const Edge& next = info[i];
            const QPointF t0 = prev.arrive, t1 = next.leave;
            const double turn = t0.x() * t1.y() - t0.y() * t1.x(); // > 0 -- поворот влево
            const bool smooth = !prev.rough && !next.rough
                && std::abs(turn) < 1e-9 && t0.x() * t1.x() + t0.y() * t1.y() > 0.0;
            const bool inner = prev.covers && next.covers
                && (side == Side::Left ? turn > 1e-6 : side == Side::Right && turn < -1e-6);
            spared = smooth || inner;
        }
        if(!spared) out.push_back(disc(poly[i], d));
    }

    // Точку стыка отдаёт та капсула, что построена от ДУГИ.
    for(std::size_t i = 0; i + 1 < bodies.size(); ++i)
        if(fromArc[i] && !fromArc[i + 1])
            weldJoint(bodies[i], bodies[i + 1]);
        else
            weldJoint(bodies[i + 1], bodies[i]);
    // Замыкающий стык -- последнее ребро с первым.
    if(poly.closed && bodies.size() > 2) {
        if(fromArc.back() && !fromArc.front())
            weldJoint(bodies.back(), bodies.front());
        else
            weldJoint(bodies.front(), bodies.back());
    }

    for(Polyline& c: bodies) out.push_back(std::move(c));
    return out;
}

} // namespace Geo::Offset
