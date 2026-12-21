/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once
// Ширина полилиний DXF (LWPOLYLINE и POLYLINE). Сейчас -- одна ширина на
// всю полилинию: постоянная (код 43 или равные 40/41), переменная -- пока
// наибольшая из ширин вершин. Ширины вершин хранятся в самих сущностях:
// точная переменная ширина (трапеции и клинья вдоль сегментов) ляжет поверх.
#include "geo/boolean.h"

#include <QDebug>
#include <algorithm>
#include <ranges>

namespace Dxf {

// constant > 0 побеждает ширины вершин, как в AutoCAD. Пары (начальная,
// конечная) у вершин; разные -- предупреждение один раз на полилинию.
template <std::ranges::input_range Widths>
double polylineWidth(double constant, Widths&& widths, int id) {
    if(constant > 0) return constant;
    double lo = std::numeric_limits<double>::max(), hi{};
    for(auto [start, end]: widths)
        lo = std::min({lo, start, end}), hi = std::max({hi, start, end});
    if(hi > 0 && hi - lo > 1e-9)
        qWarning("DXF: polyline %d -- variable width %g..%g drawn as %g", id, lo, hi, hi);
    return hi;
}

// Заливка полилинии шириной width. Замкнутая -- ТЕЛО, которое она
// ограничивает (even-odd: ориентация обхода в DXF произвольна), а при
// ширине ещё и полоса по контуру: тело раздувается на половину ширины.
// Открытая -- штрих шириной width, без ширины заливки нет.
inline Geo::Polygons polylineFill(const Geo::Polyline& curve, double width) {
    if(curve.isClosed()) {
        Geo::Polygons body = Geo::evenOdd(Geo::Polylines{curve});
        return width > 0 ? Geo::Inflate(body, width) : body;
    }
    return width > 0 ? Geo::Inflate(Geo::Polylines{curve}, width) : Geo::Polygons{};
}

} // namespace Dxf
