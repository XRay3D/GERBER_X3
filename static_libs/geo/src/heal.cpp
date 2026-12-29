// Лечение полилинии: всё, что мельче допуска, убирается одним проходом, и
// убирается ПРАВКОЙ ГЕОМЕТРИИ, а не заменой дуг хордами.
//
// Раньше то же самое делали три места порознь: выход из точного домена
// схлопывал микрокривые, отдельный проход сшивал дуги одной окружности, третий
// убирал лишние точки на прямых -- и каждый судил по своему признаку (центр и
// радиус, расстояние до соседа, длина стороны). Отсюда и повторявшиеся
// находки: стык, который один проход считает гладким, а другой нет; дуга,
// оставшаяся двумя кусками, потому что центры пологих дуг разошлись на
// микрон при совпадении самих дуг до нанометра; нитка нулевой ширины,
// пройденная туда и обратно.
//
// Признак здесь один на всё: НА СКОЛЬКО сдвинется линия. Вершины не
// двигаются вовсе -- только пропадают, -- поэтому отклонение не копится: у
// каждого сегмента записано, насколько он уже отошёл от исходной геометрии
// (drift), и правка, которая вывела бы его за допуск, не делается.

#include "geo/util.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Geo {

namespace Heal {

static double cross(QPointF a, QPointF b) { return a.x() * b.y() - a.y() * b.x(); }
static double dot(QPointF a, QPointF b) { return a.x() * b.x() + a.y() * b.y(); }

struct Node {
    QPointF p;
    double bulge{}; // сегмента, начинающегося в этой вершине
    double drift{}; // на сколько этот сегмент уже отошёл от исходной линии
    // Откуда сегмент шёл до сварки: вершина, принявшая в себя соседа, получает
    // его сегмент, а начало у того было в другой точке. Пересчёт прогиба
    // откладывается до тех пор, пока не станет известен конец сегмента.
    QPointF origin;
    std::size_t index{}; // место в исходной полилинии
};

class Healer {
    const Healing& how_;
    const double tol_;
    const bool ring_;
    double sliverBudget_{};
    std::vector<Node> out_;

    double sagitta(const Node& from, QPointF to) const {
        return std::abs(from.bulge) * distance(from.p, to) / 2.0;
    }

    bool micro(const Node& from, QPointF to) const {
        return distance(from.p, to) < tol_ && sagitta(from, to) < tol_;
    }

    // Сегмент from шёл из `oldFrom` в `oldTo`, а теперь идёт из from.p в `to`.
    //
    // Дуга не длиннее полуокружности сохраняет прогиб, то есть размах: между
    // новыми концами это та же дуга, повёрнутая и растянутая на величину сдвига.
    // У дуги длиннее так нельзя -- хорда у неё коротка против радиуса, и
    // растяжение хорды раздуло бы окружность; она проводится через свою
    // прежнюю середину. А если её концы после сдвига сошлись, это почти
    // полный оборот, одним прогибом он не выражается и делится пополам.
    void reroute(Node& from, QPointF oldFrom, QPointF oldTo, QPointF to) {
        from.drift += std::max(distance(oldFrom, from.p), distance(oldTo, to));
        from.origin = from.p;
        if(std::abs(from.bulge) <= 1.0) return;
        const auto arc = arcOf(oldFrom, oldTo, from.bulge);
        if(!arc) {
            from.bulge = 0.0;
            return;
        }
        const QPointF mid = arc->pointAt(0.5);
        if(distance(from.p, to) >= tol_) {
            from.bulge = bulgeThrough(from.p, mid, to);
            return;
        }
        if(2.0 * arc->radius < tol_) { // петля мельче допуска -- точка
            from.bulge = 0.0;
            return;
        }
        from.bulge = bulgeThrough(from.p, arc->pointAt(0.25), mid);
        out_.push_back({mid, bulgeThrough(mid, arc->pointAt(0.75), to), from.drift, mid, from.index});
    }

    // Последний сегмент мельче допуска: один из его концов лишний. Остаётся
    // тот, что уже стоял, -- так цепочка мелких сегментов сваривается вокруг
    // ОДНОЙ точки, а не уползает за каждым следующим. У закреплённого конца
    // выбора нет, уходит вершина перед ним.
    bool weldTail(bool pinnedEnd) {
        const std::size_t n = out_.size();
        if(n < 2 || !micro(out_[n - 2], out_[n - 1].p)) return false;
        if(!pinnedEnd) {
            Node& kept = out_[n - 2];
            kept.bulge = out_[n - 1].bulge;
            kept.origin = out_[n - 1].p;
            kept.drift = 0.0;
            out_.pop_back();
            return true;
        }
        if(n < 3) return false;
        const Node end = out_[n - 1];
        const QPointF gone = out_[n - 2].p;
        out_.resize(n - 2);
        reroute(out_.back(), out_.back().p, gone, end.p);
        out_.push_back(end);
        return true;
    }

    // Вершина между двумя последними сегментами: нужна ли она.
    bool dropMiddle() {
        const std::size_t n = out_.size();
        if(n < 3) return false;
        Node& a = out_[n - 3];
        const Node& b = out_[n - 2];
        const Node& c = out_[n - 1];
        const double carried = std::max(a.drift, b.drift);
        const QPointF u = b.p - a.p, v = c.p - b.p;
        const double lenU = std::hypot(u.x(), u.y()), lenV = std::hypot(v.x(), v.y());

        auto replace = [&](double bulge, double drift) {
            a.bulge = bulge;
            a.drift = drift;
            out_.erase(out_.end() - 2);
            return true;
        };

        // Ход туда и обратно по одной линии. У границы области ширины он не
        // имеет: это след полосы тоньше допуска, округлённой в ноль.
        if(ring_ && how_.spikes) {
            if(distance(a.p, c.p) < tol_ && std::abs(a.bulge + b.bulge) * lenU / 2.0 <= tol_)
                return replace(0.0, carried);
            if(a.bulge == 0.0 && b.bulge == 0.0 && dot(u, v) < 0.0) {
                const double gap = lenV <= lenU
                    ? std::abs(cross(u, c.p - a.p)) / lenU
                    : std::abs(cross(v, a.p - b.p)) / lenV;
                if(gap <= tol_) return replace(0.0, carried + gap);
            }
        }

        // Два куска одной дуги. Судим не по центрам -- у пологой дуги центр
        // уезжает на миллиметры от сдвига конца на нанометр, -- а по самой
        // линии: общая дуга обязана пройти через стык и середины обоих кусков.
        if(a.bulge != 0.0 && b.bulge != 0.0 && (a.bulge > 0.0) == (b.bulge > 0.0)) {
            const double theta = 4.0 * (std::atan(a.bulge) + std::atan(b.bulge));
            if(std::abs(theta) < maxBulgeSweep && distance(a.p, c.p) >= tol_) {
                const double bulge = std::tan(theta / 4.0);
                const auto whole = arcOf(a.p, c.p, bulge);
                const auto first = arcOf(a.p, b.p, a.bulge);
                const auto second = arcOf(b.p, c.p, b.bulge);
                if(whole && first && second) {
                    auto off = [&](QPointF p) { return std::abs(distance(whole->center, p) - whole->radius); };
                    const double gap = std::max({off(b.p), off(first->pointAt(0.5)), off(second->pointAt(0.5))});
                    if(carried + gap <= tol_) return replace(bulge, carried + gap);
                }
            }
            return false;
        }

        if(a.bulge != 0.0 || b.bulge != 0.0) return false;

        // Точка на прямой между соседями.
        const QPointF w = c.p - a.p;
        const double base = std::hypot(w.x(), w.y());
        if(base < 1e-12) return false;
        const double gap = std::abs(cross(u, w)) / base;
        if(carried + gap <= tol_) {
            const double along = dot(u, w);
            if(along > 0.0 && along < base * base) return replace(0.0, carried + gap);
        }
        // Шов объединения: точка в микронах от прямой, а сторона при ней сама в
        // микроны. Формы не меняет, а тех, кто не терпит вырожденно коротких
        // сторон (диаграмма Вороного), ломает.
        if(how_.sliver > 0.0 && std::min(lenU, lenV) < how_.sliver && gap < how_.sliver
            && carried + gap <= sliverBudget_)
            return replace(0.0, carried + gap);
        return false;
    }

    void push(const Node& node, bool pinnedEnd) {
        if(!out_.empty()) {
            Node& last = out_.back();
            if(last.origin != last.p) reroute(last, last.origin, node.p, node.p);
        }
        out_.push_back(node);
        while(weldTail(pinnedEnd) || dropMiddle()) { }
    }

public:
    Healer(const Healing& how, const Polyline& poly)
        : how_{how}
        , tol_{how.tolerance}
        , ring_{poly.closed} {
        // Контур, который весь меньше шва, чертой платы быть не может --
        // обрывок схлопывается без оглядки на накопленное.
        if(!(how.sliver > 0.0)) return;
        const QRectF bounds = poly.boundingRect();
        sliverBudget_ = std::hypot(bounds.width(), bounds.height()) < how.sliver
            ? std::numeric_limits<double>::infinity()
            : how.sliver;
    }

    // Один проход. Концы закреплены: у замкнутой в конец дописывается копия
    // первой вершины, так что замыкающий сегмент проверяется наравне с прочими,
    // а сама первая вершина остаётся на месте.
    void run(std::vector<Node>& nodes) {
        if(nodes.size() < 2) return;
        out_.clear();
        out_.reserve(nodes.size() + 2);
        for(std::size_t i{}; i < nodes.size(); ++i)
            push(nodes[i], !ring_ && i + 1 == nodes.size());
        if(ring_) {
            Node end = nodes.front();
            end.origin = end.p;
            push(end, true);
            out_.pop_back();
        }
        nodes.swap(out_);
    }

    // Дуга со стрелой меньше допуска -- прямая. После сшивки: мелко нарезанная
    // окружность сперва собирается в дуги, и выпрямлять остаётся нечего.
    bool straighten(std::vector<Node>& nodes) const {
        bool changed{};
        const std::size_t count = ring_ ? nodes.size() : nodes.size() - 1;
        for(std::size_t i{}; i < count; ++i) {
            Node& from = nodes[i];
            if(from.bulge == 0.0) continue;
            const double sag = sagitta(from, nodes[(i + 1) % nodes.size()].p);
            if(from.drift + sag > tol_) continue;
            from.bulge = 0.0;
            from.drift += sag;
            changed = true;
        }
        return changed;
    }

    // Проход по кольцу без закреплённого начала: второй заход начинается с
    // середины, и стык через начало проверяется как любой другой.
    void runRing(std::vector<Node>& nodes) {
        run(nodes);
        if(!ring_ || how_.keepStart || nodes.size() < 3) return;
        std::ranges::rotate(nodes, nodes.begin() + static_cast<std::ptrdiff_t>(nodes.size() / 2));
        run(nodes);
        std::ranges::rotate(nodes, std::ranges::min_element(nodes, {}, &Node::index));
    }

    // Замкнутый контур из двух дуг одной окружности -- окружность. Держится
    // она двумя ПОЛОВИНАМИ с прогибом ровно +-1: по ним её узнают и офсет, и
    // вывод УП.
    void canonCircle(std::vector<Node>& nodes) const {
        if(!ring_ || nodes.size() != 2) return;
        Node &a = nodes[0], &b = nodes[1];
        if(a.bulge == 0.0 || b.bulge == 0.0 || (a.bulge > 0.0) != (b.bulge > 0.0)) return;
        const double theta = 4.0 * (std::atan(a.bulge) + std::atan(b.bulge));
        if(std::abs(std::abs(theta) - 2.0 * pi) > 1e-6) return;
        const auto first = arcOf(a.p, b.p, a.bulge);
        const auto second = arcOf(b.p, a.p, b.bulge);
        if(!first || !second) return;
        const bool byFirst = std::abs(first->theta) >= std::abs(second->theta);
        const Arc& lead = byFirst ? *first : *second;
        const QPointF probe = (byFirst ? *second : *first).pointAt(0.5);
        if(std::abs(distance(lead.center, probe) - lead.radius) > tol_) return;
        a.bulge = b.bulge = std::copysign(1.0, theta);
        b.p = lead.center * 2.0 - a.p;
    }
};

} // namespace Heal

void heal(Polyline& poly, const Healing& how) {
    if(poly.size() < 2 || !(how.tolerance > 0.0)) return;
    // Окружность в каноне не пересчитывается вовсе: её вторая точка получила
    // бы новую ошибку округления.
    if(poly.closed && poly.size() == 2 && std::abs(poly[0].bulge) == 1.0 && poly[1].bulge == poly[0].bulge) return;

    std::vector<Heal::Node> nodes;
    nodes.reserve(poly.size());
    for(std::size_t i{}; i < poly.size(); ++i)
        nodes.push_back({poly[i], poly[i].bulge, 0.0, poly[i], i});

    Heal::Healer healer{how, poly};
    healer.runRing(nodes);
    if(healer.straighten(nodes)) healer.runRing(nodes);
    healer.canonCircle(nodes);

    // Замкнутый контур, от которого осталась точка или отрезок туда-обратно,
    // -- пустое место.
    const bool collapsed = poly.closed && how.spikes
        && (nodes.size() < 2 || (nodes.size() == 2 && nodes[0].bulge == 0.0 && nodes[1].bulge == 0.0));

    Polyline healed;
    healed.closed = poly.closed;
    healed.width = poly.width;
    if(!collapsed) {
        healed.reserve(nodes.size());
        for(const Heal::Node& node: nodes) healed.emplace_back(node.p, node.bulge);
        if(!healed.closed) healed.back().bulge = poly.back().bulge;
    }
    poly = std::move(healed);
}

} // namespace Geo
