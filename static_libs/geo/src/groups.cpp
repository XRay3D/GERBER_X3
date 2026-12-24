// Булевы операции по ГРУППАМ соприкасающихся тел -- без общего на весь слой
// разбиения плоскости.
//
// Свип CGAL проходит оба операнда целиком, сколько бы их ни пересеклось, и
// вершина дерева слияний (joinAll) обходит весь слой одним ядром: на плате в
// сотню тысяч объектов ради полусотни вычитаемых площадок пересобиралось всё.
// Между тем слой почти всегда распадается: дорожка влияет лишь на то, чего
// касается. Тела, чьи габариты не соприкасаются, друг друга не касаются тоже,
// поэтому каждая группа считается сама по себе, в своём потоке, а незадетые
// тела не трогаются вовсе.
//
// Габарит -- оценка с запасом: в группу может попасть и лишнее тело. На
// результат это не влияет, только на её величину.

#include "cgal.h"
#include "geo/cancel.h"

#include <CGAL/box_intersection_d.h>

#include <algorithm>
#include <numeric>
#include <ranges>

namespace Geo::Cgal {

namespace {

using Box = CGAL::Box_intersection_d::Box_with_info_d<double, 2, std::size_t>;

std::vector<Box> boxesOf(std::size_t count, auto&& bodyAt, std::size_t firstId) {
    std::vector<Box> boxes(count);
    parallelFor(count, [&](std::size_t i) { boxes[i] = Box(bodyAt(i).outer_boundary().bbox(), firstId + i); }, 1024);
    return boxes;
}

// Система непересекающихся множеств; корень -- всегда НАИМЕНЬШИЙ номер, так что
// порядок групп задан порядком тел, а не порядком находок.
class Groups {
    std::vector<std::size_t> parent_;

public:
    explicit Groups(std::size_t count)
        : parent_(count) { std::iota(parent_.begin(), parent_.end(), std::size_t{}); }
    std::size_t root(std::size_t i) {
        while(parent_[i] != i) i = parent_[i] = parent_[parent_[i]];
        return i;
    }
    void link(std::size_t a, std::size_t b) {
        a = root(a), b = root(b);
        if(a != b) parent_[std::max(a, b)] = std::min(a, b);
    }
    // Члены групп по возрастанию номеров; группы -- по первому своему члену.
    std::vector<std::vector<std::size_t>> collect() {
        std::vector<std::vector<std::size_t>> all;
        std::vector<std::size_t> place(parent_.size());
        for(std::size_t i{}; i < parent_.size(); ++i) {
            const std::size_t r = root(i);
            if(r == i) {
                place[i] = all.size();
                all.emplace_back();
            }
            all[place[r]].push_back(i);
        }
        return all;
    }
};

// Задачи -- параллельно, от тяжёлых к лёгким: громада, взятая последней,
// оставила бы прочие потоки ждать её одну.
template <typename Task>
void runHeavyFirst(std::vector<Task>& tasks, const std::function<void(Task&)>& body) {
    std::ranges::stable_sort(tasks, std::greater{}, &Task::weight);
    parallelFor(tasks.size(), [&](std::size_t i) { body(tasks[i]); }, 1);
}

std::size_t curvesIn(const GPolyWH& body) {
    std::size_t count = body.outer_boundary().size();
    for(auto it = body.holes_begin(); it != body.holes_end(); ++it) count += it->size();
    return count;
}

std::vector<GPolyWH> piecesOf(const PolySet& region) {
    std::vector<GPolyWH> pieces;
    region.polygons_with_holes(std::back_inserter(pieces));
    std::erase_if(pieces, isSliver); // куски пойдут в следующую операцию сами по себе
    return pieces;
}

std::vector<GPolyWH> flatten(std::vector<std::vector<GPolyWH>>&& results) {
    std::vector<GPolyWH> all;
    all.reserve(results.size());
    for(std::vector<GPolyWH>& pieces: results) {
        std::ranges::move(pieces, std::back_inserter(all));
        pieces = {};
    }
    return all;
}

} // namespace

bool isSliver(const GPolyWH& body) {
    constexpr double degenerateArea = weldTolerance * weldTolerance;
    return !body.is_unbounded() && std::abs(area(body)) < degenerateArea;
}

std::vector<GPolyWH> joinGroups(std::vector<GPolyWH> bodies, const std::vector<const GPolyWH*>& others) {
    const std::size_t n = bodies.size();
    auto bodyAt = [&](std::size_t i) -> const GPolyWH& { return i < n ? bodies[i] : *others[i - n]; };

    Groups links(n + others.size());
    std::vector<Box> boxes = boxesOf(n + others.size(), bodyAt, 0);
    // Свои тела между собой не пересекаются: соседство их габаритов ничего не
    // значит, связывает их только кто-то из чужих.
    CGAL::box_self_intersection_d(boxes.begin(), boxes.end(), [&](const Box& a, const Box& b) {
        if(a.info() >= n || b.info() >= n) links.link(a.info(), b.info());
    });
    checkCancelled();

    struct Task {
        std::vector<std::size_t> members;
        std::size_t weight;
    };
    std::vector<Task> tasks;
    for(auto& members: links.collect()) {
        const std::size_t weight = members.size();
        tasks.emplace_back(std::move(members), weight);
    }

    // Место результата -- номер первого тела группы: порядок не зависит от
    // того, какой поток успел раньше.
    std::vector<std::vector<GPolyWH>> results(n + others.size());
    runHeavyFirst<Task>(tasks, [&](Task& task) {
        std::vector<GPolyWH> parts;
        parts.reserve(task.members.size());
        for(const std::size_t i: task.members) parts.push_back(i < n ? std::move(bodies[i]) : *others[i - n]);
        std::vector<GPolyWH>& result = results[task.members.front()];
        if(parts.size() == 1) { // никем не задето
            result = std::move(parts);
            return;
        }
        PolySet region;
        joinAll(region, std::move(parts));
        result = piecesOf(region);
    });
    return flatten(std::move(results));
}

std::vector<GPolyWH> subtractGroups(std::vector<GPolyWH> bodies, const std::vector<const GPolyWH*>& others) {
    const std::size_t n = bodies.size();

    // Кто кого касается. Пары «чужой -- чужой» не нужны: общего у них -- только
    // тело, из которого оба вычитаются.
    std::vector<std::vector<std::size_t>> touching(n);
    Groups links(n + others.size());
    std::vector<Box> mine = boxesOf(n, [&](std::size_t i) -> const GPolyWH& { return bodies[i]; }, 0);
    std::vector<Box> theirs = boxesOf(others.size(), [&](std::size_t i) -> const GPolyWH& { return *others[i]; }, n);
    CGAL::box_intersection_d(mine.begin(), mine.end(), theirs.begin(), theirs.end(), [&](const Box& a, const Box& b) {
        touching[a.info()].push_back(b.info());
        links.link(a.info(), b.info());
    });
    checkCancelled();

    struct Task {
        std::vector<std::size_t> own, foreign;
        std::size_t weight{};
    };
    std::vector<Task> tasks;
    std::vector<std::vector<GPolyWH>> results(n);

    for(auto& members: links.collect()) {
        const auto split = std::ranges::lower_bound(members, n);
        if(split == members.begin()) continue; // чужое, которое ничего не задело
        if(split == members.end()) { // своё, не задетое никем
            for(const std::size_t i: members) results[i].push_back(std::move(bodies[i]));
            continue;
        }
        const std::ranges::subrange own{members.begin(), split}, foreign{split, members.end()};

        // Свои тела между собой не пересекаются, так что вычитать можно из
        // каждого ПОРОЗНЬ, и только то, что касается его самого. Группа в тысячи
        // тел распадается на столько же мелких независимых задач. Невыгодно это
        // лишь там, где одно громоздкое чужое тело накрывает габаритом многих:
        // его пришлось бы обходить заново для каждого -- такая группа идёт целиком.
        constexpr std::size_t maxRepeat = 8;
        std::size_t whole{}, apart{};
        for(const std::size_t i: own) whole += curvesIn(bodies[i]);
        apart = whole;
        for(const std::size_t j: foreign) whole += curvesIn(*others[j - n]);
        for(const std::size_t i: own)
            for(const std::size_t j: touching[i]) apart += curvesIn(*others[j - n]);

        if(apart <= whole * maxRepeat)
            for(const std::size_t i: own) {
                std::ranges::sort(touching[i]); // порядок находок -- не порядок списка
                std::size_t weight = curvesIn(bodies[i]);
                for(const std::size_t j: touching[i]) weight += curvesIn(*others[j - n]);
                tasks.push_back({{i}, std::move(touching[i]), weight});
            }
        else
            tasks.push_back({{own.begin(), own.end()}, {foreign.begin(), foreign.end()}, whole});
    }

    runHeavyFirst<Task>(tasks, [&](Task& task) {
        std::vector<GPolyWH> own, foreign;
        for(const std::size_t i: task.own) own.push_back(std::move(bodies[i]));
        for(const std::size_t j: task.foreign) foreign.push_back(*others[j - n]);
        PolySet region, removed;
        joinAll(region, std::move(own));
        joinAll(removed, std::move(foreign));
        region.difference(removed);
        results[task.own.front()] = piecesOf(region);
    });
    return flatten(std::move(results));
}

} // namespace Geo::Cgal
