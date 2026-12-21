/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "profile_bridges.h"

#include "geo/boolean.h"
#include "geo/util.h"

#include <algorithm>
#include <ranges>

namespace r = std::ranges;
namespace v = std::views;

namespace Profile {

//------------------------------------------------------------------------------
// Мостики (табы).

// Режет разомкнутый кусок в точке на расстоянии `length` вдоль дуги от начала.
// Логика вершины реза та же, что в trimFront: у остатка дуги свой прогиб.
// `length` вне (0, периметр) отдаёт весь кусок одной половиной.
std::pair<Geo::Polyline, Geo::Polyline> splitAt(const Geo::Polyline& path, double length) {
    std::pair<Geo::Polyline, Geo::Polyline> halves;
    auto& [head, tail] = halves;

    if(length <= 0.0) {
        tail = path;
        return halves;
    }

    double rest = length;
    std::size_t i{};
    for(; i + 1 < path.size(); ++i) {
        const double len = Geo::segmentLength(path[i], path[i + 1]);
        if(rest < len) break;
        rest -= len;
        head.push_back(path[i]);
    }
    if(i + 1 >= path.size()) { // длины не хватило -- всё в голову
        head = path;
        tail.clear();
        return halves;
    }

    const Geo::Vertex from = path[i];
    const Geo::Vertex to = path[i + 1];
    const double len = Geo::segmentLength(from, to);
    const double t = len > 0.0 ? rest / len : 0.0;

    // Вершина реза: голове достаётся без прогиба (она замыкающая), хвосту --
    // с прогибом остатка дуги.
    Geo::Vertex cut{from};
    if(auto arc = Geo::arcOf(from, to, from.bulge)) {
        static_cast<QPointF&>(cut) = arc->pointAt(t);
        cut.bulge = Geo::bulgeOf(arc->theta * (1.0 - t));
        head.emplace_back(static_cast<const QPointF&>(from), Geo::bulgeOf(arc->theta * t));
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

// Горб над мостом: подъём / полка / спуск. Короткий мост (периметр не длиннее
// двух скосов) -- треугольник с вершиной посередине, полка пустая; длинный --
// трапеция со скосами по rampLen с каждого конца.
Hump splitBridge(const Geo::Polyline& piece, double rampLen) {
    Hump hump;
    const double perimeter = piece.perimeter();
    if(perimeter <= rampLen * 2.0) { // треугольник
        std::tie(hump.up, hump.down) = splitAt(piece, perimeter * 0.5);
    } else { // трапеция
        std::tie(hump.up, hump.flat) = splitAt(piece, rampLen);
        std::tie(hump.flat, hump.down) = splitAt(hump.flat, perimeter - rampLen * 2.0);
    }
    return hump;
}

// Куски пути по кругам мостов в порядке обхода. Порядок держит сама резка:
// сцеплять куски по совпадению концов ненадёжно -- путь, проходящий через одну
// точку дважды, рвал цепь, и мосты пропадали.
std::vector<Piece> chainPieces(const Geo::Polyline& path, const Geo::Polygons& region) {
    auto pieces = Geo::splitByRegion(path, region);

    // Замкнутый путь можно начать с любого куска: берётся небриджевый
    // (врезаться на мосту незачем), ближайший к прежнему началу. У
    // разомкнутого выбора нет -- начало там, где начинается путь.
    if(path.closed && pieces.size() > 1)
        r::rotate(pieces, r::min_element(pieces, {}, [&path](const Geo::PathPiece& piece) {
            return std::pair{piece.inside, Geo::distance(piece.path.front(), path.front())};
        }));

    return pieces
        | v::as_rvalue
        | v::transform([](Geo::PathPiece&& piece) { return Piece{std::move(piece.path), piece.inside}; })
        | r::to<std::vector>();
}

} // namespace Profile
