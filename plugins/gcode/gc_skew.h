/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.14                                                          *
 * Date      :  December 27, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <QTransform>
#include <cmath>
#include <numbers>

namespace GCode {

// Перекос осей станка, измеренный по вырезанному на нём прямоугольнику.
//
// Ось X считается прямой, Y наклонена к ней на угол phi от перпендикуляра
// (плюс -- в сторону +X), длины по обеим осям верны. Станок, которому сказано
// (x, y), приходит в (x + y*sin(phi), y*cos(phi)), и прямоугольник a на b
// выходит параллелограммом с диагоналями
//     d1^2 = a^2 + b^2 + 2*a*b*sin(phi)   -- от ближнего левого угла к дальнему правому,
//     d2^2 = a^2 + b^2 - 2*a*b*sin(phi)   -- другая,
// откуда sin(phi) = (d1^2 - d2^2) / (4*a*b). Ошибку длин (шагов на миллиметр)
// диагонали не отличают от ошибки измерения, и здесь она не правится.
struct Skew {
    double width{100.0};  // сторона прямоугольника по X, мм
    double height{100.0}; // по Y
    double diagonal1{};   // от ближнего левого угла к дальнему правому; 0 -- не мерили
    double diagonal2{};

    enum State {
        Off,      // чего-то не хватает -- поправки нет
        Mismatch, // диагонали не от этого прямоугольника
        TooLarge, // наклон, какого у станка не бывает
        Active,
    };

    // Измерение с такими отклонениями -- опечатка, а не станок.
    static constexpr double maxAngle = 3.0;      // градусов
    static constexpr double maxMismatch = 0.05;  // доля диагонали

    double sine() const { return (diagonal1 * diagonal1 - diagonal2 * diagonal2) / (4.0 * width * height); }

    State state() const {
        if(!(width > 0.0 && height > 0.0 && diagonal1 > 0.0 && diagonal2 > 0.0)) return Off;
        // Сумма квадратов диагоналей от перекоса не зависит.
        const double measured = std::sqrt((diagonal1 * diagonal1 + diagonal2 * diagonal2) / 2.0);
        const double expected = std::hypot(width, height);
        if(std::abs(measured - expected) > maxMismatch * expected) return Mismatch;
        if(std::abs(sine()) > std::sin(maxAngle * std::numbers::pi / 180.0)) return TooLarge;
        return Active;
    }

    // Отклонение осей от прямого угла, градусы: угол между ними 90 - angle().
    double angle() const { return state() == Active ? std::asin(sine()) * 180.0 / std::numbers::pi : 0.0; }

    // Что сказать станку, чтобы он пришёл куда надо: обратное к его перекосу.
    // Начало координат на месте. Нет поправки -- тождественное.
    QTransform toMachine() const {
        if(state() != Active) return {};
        const double sin = sine(), cos = std::sqrt(1.0 - sin * sin);
        return {1.0, 0.0, -sin / cos, 1.0 / cos, 0.0, 0.0};
    }

    bool operator==(const Skew&) const = default;
};

} // namespace GCode
