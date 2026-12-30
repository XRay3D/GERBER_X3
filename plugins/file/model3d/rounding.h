/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                                *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

// Дуги вместо хорд. Виды модели считаются по треугольникам, и окружность выходит
// из них ломаной. Но что это окружность, модель знает точно (Model::rims), так
// что подбирать её по точкам не нужно: остаётся узнать, какие звенья лежат на
// какой.

#include "model3d.h"

#include <unordered_map>

namespace M3d {

class Rounding {
public:
    Rounding(const Model& model, View view);

    void apply(Geo::Polyline& path) const;
    void apply(Geo::Polygons& region) const;

private:
    struct Circle {
        QPointF center;
        double radius;
    };
    // Звено from -> to повторяет окружность: концы и середина от неё не дальше
    // хорды. Возвращает угол со знаком обхода, 0 -- не повторяет.
    double sweep(const Circle& circle, QPointF from, QPointF to) const;

    double tolerance_;
    std::vector<Circle> circles_;
    std::unordered_map<quint64, std::vector<int>> at_; // вершина модели -> окружности через неё
};

} // namespace M3d
