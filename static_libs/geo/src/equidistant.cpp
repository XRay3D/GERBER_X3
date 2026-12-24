// Офсет эквидистантой -- см. geo/equidistant.h.
//
// Весь геометрический счёт здесь идёт в double и в bulge-виде: точный домен
// (CGAL) появляется ровно один раз, в самом конце, когда готовые контуры
// отдаются конструктору Polygons. Так и задумано -- эта схема тем и дешевле
// капсульной, что подаёт свипу только саму границу результата.

#include "geo/equidistant.h"
#include "geo/boolean.h"
#include "geo/cancel.h"
#include "geo/util.h"

#include <cmath>
#include <span>
#include <vector>

namespace Geo::Equidistant {

namespace {

// Угол, ниже которого стык считается ГЛАДКИМ: касательные соседей совпали, и
// разводить их нечем. Берётся по синусу угла между единичными касательными,
// поэтому это прямо радианы. 1e-9 -- заведомо ниже любого настоящего излома
// (даже микрон на метровой детали даёт 1e-6) и заведомо выше шума double.
constexpr double smoothTolerance = 1e-9;

// Запас, с которым точка признаётся лежащей НА элементе. Пересечение считается
// в double по концам, уже прошедшим смещение, поэтому у самых торцов оно
// промахивается на единицы ULP от масштаба координат.
constexpr double spanTolerance = 1e-9;

// Ниже этого ребро исходного контура считается ВЫРОЖДЕННЫМ, а смещённая дуга
// -- съеденной. Порог общий и взят публичным (exitWeldTolerance): что мельче
// него, того нет ни на экране, ни в G-коде, ни в самом bulge-виде после
// выхода из точного домена.
constexpr double vanished = exitWeldTolerance;

// Элемент смещённой цепочки: отрезок или дуга. Дуга держит центр, радиус и
// углы концов -- то есть ту же геометрию, которой она задана, а не только
// пару точек: по ним считаются и касательные, и пересечения, и подрезка.
struct Elem {
    QPointF from, to;
    double bulge{};  // прогиб сегмента; у отрезка 0
    QPointF center;  // дуга
    double radius{}; // дуга, > 0
    double a0{}, a1{};
    QPointF dir; // отрезок: единичное направление
    bool arc{};

    QPointF at(double angle) const {
        return {center.x() + radius * std::cos(angle), center.y() + radius * std::sin(angle)};
    }
    double theta() const { return a1 - a0; }
    // Касательные концов -- по ходу элемента.
    QPointF tangentFrom() const {
        if(!arc) return dir;
        const double s = theta() > 0.0 ? 1.0 : -1.0;
        return {-s * std::sin(a0), s * std::cos(a0)};
    }
    QPointF tangentTo() const {
        if(!arc) return dir;
        const double s = theta() > 0.0 ? 1.0 : -1.0;
        return {-s * std::sin(a1), s * std::cos(a1)};
    }
    QRectF bounds() const {
        if(!arc) return QRectF{from, to}.normalized();
        // Габарит по всей опорной окружности -- грубее нужного, но это лишь
        // предфильтр пар, и промах здесь стоит одной лишней проверки.
        return QRectF{
            QPointF{center.x() - radius, center.y() - radius},
            QPointF{center.x() + radius, center.y() + radius}
        };
    }
};

double cross(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }
double dot(QPointF a, QPointF b) { return a.x() * b.x() + a.y() * b.y(); }

// Смещение одного сегмента исходного контура ВПРАВО по ходу на s.
//
// Отрезок съезжает по правой нормали. Дуга остаётся при своём центре и меняет
// радиус: у дуги против часовой центр лежит СЛЕВА по ходу, и смещение вправо
// её радиус увеличивает, у дуги по часовой -- наоборот. Размах при этом не
// меняется вовсе, поэтому прогиб у смещённой дуги ТОТ ЖЕ -- пересчитывать его
// (а значит, и округлять заново) незачем.
//
// Исход смещения одного ребра. Вырожденное ребро и съеденная дуга -- разные
// беды: у первого концы и так совпали, его просто нет, и соседи сходятся
// напрямую; у второй смещение выело кусок НАСТОЯЩЕЙ границы, и цепочка на
// этом месте рвётся.
enum class Shifted {
    Ok,
    Degenerate, // ребра нет вовсе -- пропустить
    Eaten       // границу съело смещением -- цепочка порвана
};

Shifted shift(const Vertex& from, QPointF to, double s, Elem& e) {
    const double dx = to.x() - from.x();
    const double dy = to.y() - from.y();
    const double chord = std::hypot(dx, dy);

    if(from.bulge == 0.0) {
        if(chord < vanished) return Shifted::Degenerate;
        e = {};
        e.dir = {dx / chord, dy / chord};
        const QPointF nR{e.dir.y() * s, -e.dir.x() * s}; // правая нормаль * s
        e.from = QPointF(from) + nR;
        e.to = to + nR;
        return Shifted::Ok;
    }

    const std::optional<Arc> arc = arcOf(from, to, from.bulge);
    if(!arc) return Shifted::Degenerate;

    const double radius = arc->radius + (arc->theta > 0.0 ? s : -s);
    if(radius <= vanished) return Shifted::Eaten;

    e = {};
    e.arc = true;
    e.bulge = from.bulge;
    e.center = arc->center;
    e.radius = radius;
    e.a0 = arc->startAngle;
    e.a1 = arc->startAngle + arc->theta;
    e.from = e.at(e.a0);
    e.to = e.at(e.a1);
    return Shifted::Ok;
}

// Лежит ли точка в пределах самого элемента, а не только на его опоре.
bool onSpan(const Elem& e, QPointF p) {
    if(!e.arc) {
        const double t = dot(p - e.from, e.dir);
        const double len = distance(e.from, e.to);
        return t >= -spanTolerance && t <= len + spanTolerance;
    }
    const double a = std::atan2(p.y() - e.center.y(), p.x() - e.center.x());
    const double theta = e.theta();
    // Угол от начала дуги, отложенный В СТОРОНУ её обхода: у дуги против
    // часовой это [0, 2*pi), у дуги по часовой -- (-2*pi, 0].
    double rel = std::remainder(a - e.a0, 2.0 * pi);
    if(theta > 0.0 && rel < 0.0) rel += 2.0 * pi;
    if(theta < 0.0 && rel > 0.0) rel -= 2.0 * pi;
    const double tol = spanTolerance / std::max(e.radius, 1e-6);
    return theta > 0.0 ? rel <= theta + tol : rel >= theta - tol;
}

// Пересечения ОПОР двух элементов -- прямых и окружностей, на которых они
// лежат. Отбор по размаху делает уже вызывающий.
std::vector<QPointF> supportCrossings(const Elem& a, const Elem& b) {
    std::vector<QPointF> out;

    if(!a.arc && !b.arc) {
        const double denom = cross(a.dir, b.dir);
        if(std::abs(denom) < 1e-12) return out; // параллельны
        out.push_back(a.from + a.dir * (cross(b.from - a.from, b.dir) / denom));
        return out;
    }

    if(a.arc != b.arc) { // прямая и окружность
        const Elem& line = a.arc ? b : a;
        const Elem& circ = a.arc ? a : b;
        const QPointF f = line.from - circ.center;
        const double base = dot(f, line.dir);
        const double gap = dot(f, f) - circ.radius * circ.radius;
        const double disc = base * base - gap;
        if(disc < 0.0) return out;
        const double sq = std::sqrt(disc);
        out.push_back(line.from + line.dir * (-base + sq));
        if(sq > 1e-15) out.push_back(line.from + line.dir * (-base - sq));
        return out;
    }

    // Две окружности.
    const QPointF delta = b.center - a.center;
    const double span = std::hypot(delta.x(), delta.y());
    if(span < 1e-12) return out; // соосны: либо совпали, либо не встретятся
    if(span > a.radius + b.radius || span < std::abs(a.radius - b.radius)) return out;
    const double mid = (span * span + a.radius * a.radius - b.radius * b.radius) / (2.0 * span);
    const double h2 = a.radius * a.radius - mid * mid;
    if(h2 < 0.0) return out;
    const double h = std::sqrt(h2);
    const QPointF u{delta.x() / span, delta.y() / span};
    const QPointF base = a.center + u * mid;
    out.push_back(base + QPointF{-u.y() * h, u.x() * h});
    if(h > 1e-15) out.push_back(base + QPointF{u.y() * h, -u.x() * h});
    return out;
}

// Пересекаются ли элементы ПО СУЩЕСТВУ -- не в общей вершине, а на просвет.
bool crossesInside(const Elem& a, const Elem& b) {
    if(!a.bounds().intersects(b.bounds())) return false;
    for(QPointF p: supportCrossings(a, b)) {
        if(!onSpan(a, p) || !onSpan(b, p)) continue;
        // Касание в общем конце -- не пересечение: соседние элементы сходятся
        // там законно, а несоседние могли сойтись после подрезки.
        const double tol = exitWeldTolerance;
        if(distance(p, a.from) < tol || distance(p, a.to) < tol) continue;
        if(distance(p, b.from) < tol || distance(p, b.to) < tol) continue;
        return true;
    }
    return false;
}

enum class Joint {
    Smooth, // касательные совпали -- точка одна
    Round,  // угол разошёлся -- разводится дугой скругления
    Trim    // угол сошёлся внахлёст -- соседи подрезаются по пересечению
};

Joint classify(const Elem& prev, const Elem& cur, double s) {
    const QPointF t0 = prev.tangentTo();
    const QPointF t1 = cur.tangentFrom();
    const double turn = cross(t0, t1);
    if(std::abs(turn) < smoothTolerance && dot(t0, t1) > 0.0) return Joint::Smooth;
    // Смещение идёт ВПРАВО по ходу: поворот налево разводит соседей (между
    // ними открывается клин), поворот направо вгоняет их друг в друга. При
    // смещении влево (s < 0) всё зеркально -- отсюда произведение знаков.
    return turn * s > 0.0 ? Joint::Round : Joint::Trim;
}

// Угол точки, РАЗВЁРНУТЫЙ от опорного: atan2 отдаёт (-pi, pi], а у дуги
// больше полуоборота концы за эти рамки выходят, и голый atan2 при подрезке
// уводил бы дугу в другую ветвь -- размах менял знак, а с ним и прогиб, и
// дуга выворачивалась наизнанку.
//
// Отсчёт идёт ОТ anchor В СТОРОНУ обхода dir: результат отстоит от anchor не
// дальше полного оборота и всегда по ходу дуги, так что подрезанный размах
// сохраняет знак и только уменьшается по модулю.
double unwrapped(double anchor, double dir, QPointF center, QPointF p) {
    const double a = std::atan2(p.y() - center.y(), p.x() - center.x());
    double rel = std::remainder(a - anchor, 2.0 * pi);
    if(dir > 0.0 && rel < 0.0) rel += 2.0 * pi;
    if(dir < 0.0 && rel > 0.0) rel -= 2.0 * pi;
    return anchor + rel;
}

// Подрезка вогнутого угла: соседи обрезаются по своему пересечению, и точка
// стыка у них становится ОДНА -- как и у гладкого стыка. Из нескольких
// пересечений берётся ближайшее к исходной вершине: именно оно и есть угол.
//
// false -- пересечения нет вовсе: смещение съело окрестность угла целиком, и
// поправить это здесь, глядя лишь на двух соседей, нельзя.
bool trim(Elem& prev, Elem& cur, QPointF corner) {
    std::optional<QPointF> best;
    double bestDist{};
    for(QPointF p: supportCrossings(prev, cur)) {
        if(!onSpan(prev, p) || !onSpan(cur, p)) continue;
        const double d = distance(p, corner);
        if(!best || d < bestDist) best = p, bestDist = d;
    }
    if(!best) return false;

    // Обе стороны получают ОДНО И ТО ЖЕ значение -- стык совпадает побитно.
    prev.to = *best;
    cur.from = *best;
    // Конец предыдущей дуги отсчитывается от её начала по ходу, начало
    // следующей -- от её конца против хода: подрезка укорачивает дугу с той
    // стороны, где стык, и размах обязан лишь убыть.
    if(prev.arc) {
        prev.a1 = unwrapped(prev.a0, prev.theta(), prev.center, *best);
        prev.bulge = bulgeOf(prev.theta());
    }
    if(cur.arc) {
        cur.a0 = unwrapped(cur.a1, -cur.theta(), cur.center, *best);
        cur.bulge = bulgeOf(cur.theta());
    }
    // Размах, доросший до полного оборота, прогибом не выражается вовсе.
    if(prev.arc && std::abs(prev.theta()) >= maxBulgeSweep) return false;
    if(cur.arc && std::abs(cur.theta()) >= maxBulgeSweep) return false;
    return true;
}

// Дуга скругления вокруг исходной вершины -- полноправный элемент цепочки, а
// не довесок на выводе: пересекаться с чужой границей она умеет ровно так же,
// как смещённое ребро (на гантели схлопнувшийся перешеек ловится именно
// пересечением двух таких дуг), и в проверку она обязана попасть.
//
// Концы берутся У СОСЕДЕЙ как есть, а не считаются заново из центра и угла:
// цепочка должна остаться связной побитно, а угол здесь -- величина
// производная.
Elem roundElem(QPointF corner, QPointF from, QPointF to, double radius) {
    Elem e;
    e.arc = true;
    e.center = corner;
    e.radius = radius;
    e.from = from;
    e.to = to;
    e.a0 = std::atan2(from.y() - corner.y(), from.x() - corner.x());
    const double a1 = std::atan2(to.y() - corner.y(), to.x() - corner.x());
    // Скругление угла короче полуоборота всегда -- сторона выбирается ближняя.
    e.a1 = e.a0 + std::remainder(a1 - e.a0, 2.0 * pi);
    e.bulge = bulgeOf(e.theta());
    return e;
}

// Чем кончилось смещение контура. Всё, кроме Ok и Vanished, -- отказ.
enum class Outcome {
    Ok,
    Vanished,  // контур исчез -- законный исход, а не отказ
    Crossed,   // смещённая граница пересекла сама себя не в углу
    EatenPart, // смещение выело кусок границы
    NoTrim     // вогнутый угол не сошёлся: соседи разминулись
};

Outcome shiftContour(const Polyline& src, double s, Polyline& result) {
    result = {};
    if(!src.closed || src.size() < 2) return Outcome::Vanished;

    std::vector<Elem> elems;
    std::vector<QPointF> corners; // исходная вершина ПЕРЕД каждым элементом
    std::size_t eaten{};
    for(const auto& [from, to]: segments(src)) {
        Elem e;
        switch(shift(from, to, s, e)) {
        case Shifted::Ok:
            elems.push_back(e);
            corners.push_back(from);
            break;
        case Shifted::Degenerate: break; // ребра нет -- соседи сойдутся сами
        case Shifted::Eaten     : ++eaten; break;
        }
    }

    // Съедено всё -- контур исчез, и это законный исход: дырка тоньше офсета
    // пропадает, островок мельче фрезы тоже.
    if(elems.empty()) return Outcome::Vanished;
    // Съедена ЧАСТЬ -- между уцелевшими элементами зияет дыра, и свести их,
    // глядя лишь на соседей, нельзя: там нужен весь остальной контур.
    if(eaten) return Outcome::EatenPart;
    if(elems.size() < 2) return Outcome::EatenPart;

    const std::size_t n = elems.size();

    // Стыки размечаются ДО подрезок: подрезка двигает концы, а с ними и
    // касательные дуг, и разметка соседнего стыка поехала бы следом.
    std::vector<Joint> joints(n);
    for(std::size_t i{}; i < n; ++i)
        joints[i] = classify(elems[(i + n - 1) % n], elems[i], s);

    for(std::size_t i{}; i < n; ++i) {
        Elem& prev = elems[(i + n - 1) % n];
        Elem& cur = elems[i];
        switch(joints[i]) {
        case Joint::Trim:
            if(!trim(prev, cur, corners[i])) return Outcome::NoTrim;
            break;
        case Joint::Smooth:
            // Стык гладкий -- точка на нём математически одна, а посчитана
            // дважды и разными путями. Её даёт ДУГА: у дуги координата выведена
            // из центра, радиуса и угла, то есть из той самой геометрии,
            // которой стык и задан, а у отрезка -- из сложения с нормалью.
            // Отрезок принимает её как есть.
            if(prev.arc && !cur.arc)
                cur.from = prev.to;
            else
                prev.to = cur.from;
            break;
        case Joint::Round: break; // концы разведены законно, их свяжет дуга
        }
    }

    // Полная цепочка: смещённые рёбра вперемешку с дугами скруглений. Дальше
    // всё идёт по ней -- и проверка пересечений, и вывод.
    std::vector<Elem> chain;
    chain.reserve(n * 2);
    for(std::size_t i{}; i < n; ++i) {
        if(joints[i] == Joint::Round)
            chain.push_back(roundElem(corners[i], elems[(i + n - 1) % n].to, elems[i].from, std::abs(s)));
        chain.push_back(elems[i]);
    }

    // Самопересечения, которые подрезкой углов не снимаются: перешеек
    // схлопнулся, кусок области отделился. Соседи по цепочке пропускаются --
    // они сходятся в общей точке законно.
    const std::size_t m = chain.size();
    for(std::size_t i{}; i < m; ++i)
        for(std::size_t j = i + 1; j < m; ++j) {
            if(j == i + 1 || (i == 0 && j + 1 == m)) continue;
            if(crossesInside(chain[i], chain[j])) return Outcome::Crossed;
        }

    // Вывод. Вершина bulge-полилинии И ЕСТЬ стык: соседние элементы делят её
    // физически, а не двумя равными числами, так что разойтись нечему.
    Polyline out;
    out.closed = true;
    out.reserve(m);
    for(const Elem& e: chain)
        out.emplace_back(e.from, e.bulge);

    // Обход развернулся -- контур вывернулся наизнанку, то есть исчез. У
    // цепочки без самопересечений это единственный способ так кончить.
    if(out.size() < 2) return Outcome::Vanished;
    if(out.signedArea() * src.signedArea() < 0.0) return Outcome::Vanished;
    result = std::move(out);
    return Outcome::Ok;
}

} // namespace

std::optional<Polygons> offset(const Polygons& region, double delta) {
    const double s = delta * 0.5; // delta -- полная ширина, контур едет на половину
    if(s == 0.0) return region;

    checkCancelled();

    // Контуры каждого тела -- ОТДЕЛЬНЫМ списком. В общем плоском списке
    // вложенность выражена одной ориентацией, и дырка кольца вычла бы остров,
    // лежащий внутри неё (см. Polygons(std::span<const Polygon>)).
    std::vector<Polylines> bodies;
    for(const Polygon& body: region.all()) {
        // Внешней границы нет (плоскость с дырками) или помечена пустота.
        if(body.isUnbounded() || body.isInverted()) return std::nullopt;
        Polylines shifted;
        bool outer = true; // contours() отдаёт внешнюю границу первой
        for(const Polyline& contour: body.contours()) {
            Polyline chain;
            const Outcome outcome = shiftContour(contour, s, chain);
            if(outcome != Outcome::Ok && outcome != Outcome::Vanished) return std::nullopt;
            if(outer && chain.empty()) break; // тела не стало -- дырки ни к чему
            outer = false;
            if(!chain.empty()) shifted.push_back(std::move(chain));
        }
        if(!shifted.empty()) bodies.push_back(std::move(shifted));
    }
    if(bodies.empty()) return Polygons{};

    // ВЗАИМНЫЕ пересечения контуров одного тела разбираются ориентацией: две
    // разошедшиеся дырки сливаются объединением пустот, две сошедшиеся стенки
    // прорезаются вычитанием. Разбирать руками остаётся только САМО-
    // пересечение одного контура, а его тут уже нет.
    if(bodies.size() == 1) return Polygons{bodies.front()};

    // Разные тела при раздутии могут сойтись -- их сводит объединение.
    std::vector<Polygon> parts;
    for(const Polylines& body: bodies) {
        checkCancelled();
        const Polygons solid{body};
        parts.insert(parts.end(), solid.all().begin(), solid.all().end());
    }
    return Polygons{std::span<const Polygon>{parts}};
}

Result offsetOrFallback(const Polygons& region, double delta) {
    if(std::optional<Polygons> fast = offset(region, delta))
        return {std::move(*fast), true};
    return {Inflate(region, delta), false};
}

Coverage coverage(const Polygons& region, double delta) {
    Coverage out;
    const double s = delta * 0.5;
    for(const Polygon& body: region.all())
        for(const Polyline& contour: body.contours()) {
            Polyline chain;
            switch(shiftContour(contour, s, chain)) {
            case Outcome::Ok       : ++out.taken; break;
            case Outcome::Vanished : ++out.vanished; break;
            case Outcome::Crossed  : ++out.crossed; break;
            case Outcome::EatenPart: ++out.eatenPart; break;
            case Outcome::NoTrim   : ++out.noTrim; break;
            }
        }
    return out;
}

} // namespace Geo::Equidistant
