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

// Чтение STEP библиотекой Open CASCADE: тела сборки на своих местах, их
// поверхность треугольниками, окружности рёбер и цилиндрические отверстия. Всё
// в миллиметрах.
//
// Здесь и в step_reader.cpp нет ни Qt, ни прочего кода программы: заголовки Open
// CASCADE тяжёлые и живут отдельно.

#include <array>
#include <functional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <vector>

namespace Step {

using Point = std::array<double, 3>;

struct Solid {
    std::string name; // как в файле; пусто -- имени там нет
    std::vector<Point> points;
    std::vector<std::array<int, 3>> triangles;

    // Ребро-окружность и лежащие на нём вершины.
    struct Circle {
        Point center, axis;
        double radius;
        std::vector<int> points;
    };
    std::vector<Circle> circles;

    // Резьба: у САПР это не тело, а линии вокруг отверстия, см. findThreads().
    struct Thread {
        Point from, to;
        double diameter{}, pitch{}; // номинал; 0 -- резьбы нет
    };
    // Отверстие: вогнутый цилиндр на полный оборот, от -- до по его оси.
    struct Hole {
        Point from, to;
        double radius;
        Thread thread{};
    };
    std::vector<Hole> holes;
};

// Эскизы детали: кривые, которые ни одному телу не принадлежат. САПР складывает
// их одной кучей на деталь, какая из какого эскиза -- в файле не сказано.
struct Sketch {
    struct Curve {
        std::vector<Point> points;
        bool closed{};
        // У дуги звенья равные; угол звена -- против часовой, если смотреть
        // навстречу оси. 0 -- звенья прямые.
        Point axis{};
        double step{};
    };
    std::vector<Curve> curves;
    std::vector<int> solids; // тела той же детали; пусто -- нет их
};

struct Model {
    std::vector<Solid> solids;
    std::vector<Sketch> sketches;
    double deflection{}; // насколько треугольники отходят от поверхности
};

struct ReadError : std::runtime_error {
    enum Kind {
        CannotRead, // не STEP или файл повреждён
        NoShapes,   // ни тел, ни поверхностей
        Failure     // сбой Open CASCADE, подробности в what()
    } kind;
    ReadError(Kind kind, const std::string& what): std::runtime_error{what}, kind{kind} { }
};

// path -- в UTF-8. progress получает проценты, возможно, из рабочего потока.
// Прерванное чтение отдаёт пустую модель.
Model read(const std::string& path, std::stop_token stop, const std::function<void(int)>& progress);

} // namespace Step
