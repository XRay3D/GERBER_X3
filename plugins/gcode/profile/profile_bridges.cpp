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
#include "geo/path.h"
#include "geo/util.h"

#include <algorithm>
#include <ranges>

namespace r = std::ranges;
namespace v = std::views;

namespace Profile {

//------------------------------------------------------------------------------
// Мостики (табы).

// Горб над мостом: подъём / полка / спуск. Короткий мост (периметр не длиннее
// двух скосов) -- треугольник с вершиной посередине, полка пустая; длинный --
// трапеция со скосами по rampLen с каждого конца.
Hump splitBridge(const Geo::Polyline& piece, double rampLen) {
    Hump hump;
    const double perimeter = piece.perimeter();
    if(perimeter <= rampLen * 2.0) { // треугольник
        std::tie(hump.up, hump.down) = Geo::splitAt(piece, perimeter * 0.5);
    } else { // трапеция
        std::tie(hump.up, hump.flat) = Geo::splitAt(piece, rampLen);
        std::tie(hump.flat, hump.down) = Geo::splitAt(hump.flat, perimeter - rampLen * 2.0);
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
