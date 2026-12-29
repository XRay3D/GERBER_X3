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
#pragma once

#include "ggcore_export.h"

#include <QString>
#include <QVector3D>

#include <vector>

namespace GCode {

// Перемещение УП: прямая (G0/G1) или дуга (G2/G3). Дуги хранятся
// параметрически, чтобы разбивать их на хорды под нужный допуск, а не раз и
// навсегда. Дуга длиннее 90° разрезается парсером на части — так ограничен и
// шаг аппаратной тесселяции.
struct PathMove {
    QVector3D from;
    QVector3D to;
    QVector3D center;   // центр дуги; по нормальной оси совпадает с from
    float startAngle{}; // рад, отсчёт в плоскости дуги
    float sweep{};      // рад со знаком; 0 — прямая
    float radius{};
    float feed{};  // подача F, мм/мин; 0 — не задана (до первого F)
    float dwell{}; // пауза G4 после перемещения, с
    float power{-1.f}; // слово S на этом ходу (мощность лазера, обороты); после M5 -- 0, -1 -- не задано
    int lineNo{};  // номер строки УП, нумерация с нуля
    int plane{};   // 0 — G17 XY, 1 — G18 ZX, 2 — G19 YZ
    bool rapid{};  // G0 — холостой ход
    bool isArc() const { return sweep != 0.f; }
};

// Плоскость дуги: индексы осей плоскости (a0, a1) и нормали (an).
struct ArcPlane {
    int a0, a1, an;
};

inline constexpr ArcPlane arcPlanes[]{
    {0, 1, 2}, // G17 XY
    {2, 0, 1}, // G18 ZX
    {1, 2, 0}, // G19 YZ
};

// Число хорд, при котором прогиб дуги не превышает допуска, мм.
GGCORE_EXPORT int arcSteps(const PathMove& move, double tolerance);
// Точка дуги по параметру t из [0, 1].
GGCORE_EXPORT QVector3D arcPoint(const PathMove& move, double t);

// Разбор текста УП. Поддерживаются G0..G3 (дуги с числом витков P), циклы
// сверления G73, G81..G83 с G98/G99, G17..G19, G20/G21, G90/G91, G90.1/G91.1,
// подача F, мощность S с M3/M4/M5 и пауза G4 P (секунды, как у grbl); строки
// без слов перемещения отрезков не дают.
GGCORE_EXPORT std::vector<PathMove> parseProgram(const QString& text);

// Длина пути перемещения, мм: у дуги -- по дуге с подъёмом.
GGCORE_EXPORT double moveLength(const PathMove& move);
// Время перемещения вместе с паузой после него, с. Холостой ход и рабочий без
// подачи идут со скоростью rapidFeed, мм/мин.
GGCORE_EXPORT double moveSeconds(const PathMove& move, double rapidFeed);

} // namespace GCode
