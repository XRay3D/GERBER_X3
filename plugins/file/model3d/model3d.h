/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 11, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

// Поверхность 3D-модели треугольниками и её виды с шести сторон: силуэт,
// видимые контуры, площадки по глубинам. Модель наполняет модуль своего формата
// (DXF -- сетями и 3DFACE, STEP -- телами), слои из видов тоже делает он.
//
// Собирается внутрь каждого такого модуля, а не в общее ядро. Поэтому без
// inline-переменных: в Linux они у двух модулей оказались бы общими.

#include "geo/polygon.h"

#include <QColor>
#include <QVector3D>
#include <array>
#include <functional>
#include <optional>
#include <vector>

namespace M3d {

// Сторона, с которой смотрим на модель.
enum class View {
    Top,    // сверху,  +Z → плоскость XY
    Bottom, // снизу,   -Z
    Front,  // спереди, -Y → плоскость XZ
    Back,   // сзади,   +Y
    Right,  // справа,  +X → плоскость YZ
    Left,   // слева,   -X
    Count
};

// Битовая маска включённых видов (для настроек плагина).
constexpr uint8_t viewBit(View v) { return uint8_t(1u << unsigned(v)); }
constexpr uint8_t AllViews = viewBit(View::Top) | viewBit(View::Bottom)
    | viewBit(View::Front) | viewBit(View::Back)
    | viewBit(View::Right) | viewBit(View::Left);

// Имя синтетического слоя для вида; общий префикс держит слои рядом
// в отсортированном по имени Layers (std::map<QString, Layer*>).
QString viewName(View v);
QColor viewColor(View v);

// Глубина без хвоста от сложения и перевода единиц: она уходит в поле формы и в УП.
double roundDepth(double depth);

// Вид модели с одной стороны -- готовые заготовки слоёв. Глубина NaN -- нет её.
struct Projection {
    View view;
    QString name;
    QColor color;
    // Силуэт -- то, что останется, если обойти модель насквозь, так что глубина
    // его -- до самого низа.
    Geo::Polygons silhouette;
    double depth;
    // Видимые контуры.
    struct Line {
        double depth;
        Geo::Polyline path;
    };
    std::vector<Line> lines;
    // Площадки, от ближней к зрителю к дальней. Имена двух могут совпасть.
    struct Floor {
        QString name;
        QColor color;
        double depth;
        Geo::Polygons region, pits;
    };
    std::vector<Floor> floors;
};

struct Model {
    std::vector<QVector3D> verts;
    struct Face {
        std::array<int, 4> v; // индексы в verts; четвёртый < 0 -- грань треугольная
        uint8_t hidden{};     // биты рёбер k -> k + 1, объявленных скрытыми
        int size() const { return v[3] < 0 ? 3 : 4; }
    };
    std::vector<Face> faces;

    // Окружность, которую грани повторяют хордами. Там, где она видна кругом,
    // хорды в готовых видах заменяются дугой. У сетей DXF о них не известно.
    struct Rim {
        std::array<double, 3> center, axis; // ось единичная
        double radius;
        std::vector<int> points; // какие вершины на ней лежат
    };
    std::vector<Rim> rims;
    double deflection{}; // насколько хорда отходит от своей дуги, самое большее

    bool empty() const { return faces.empty(); }
    void clear() { *this = {}; }
    void scale(double k);

    // Высота самой близкой к зрителю и самой далёкой точек вида. Растёт к
    // зрителю: у вида сверху это Z чертежа.
    struct Extent {
        double top, bottom;
        double height() const { return top - bottom; }
    };
    Extent extent(View v) const;

    // Проекция всех граней на плоскость вида и объединение их в силуэт.
    // Возвращает регион с дырками (пустой -- если проецировать нечего).
    Geo::Polygons project(View v) const;

    // Площадки, обращённые к зрителю: на каждой высоте -- то, что на ней лежит
    // и ничем сверху не закрыто. Кармана в кармане в площадке нет, на его месте
    // отверстие. От ближней к зрителю к дальней.
    struct Level {
        double height;
        Geo::Polygons region;
        // Что из отверстий площадки -- ямы: модель там только глубже или её нет
        // вовсе. Прочее в них торчит выше площадки.
        Geo::Polygons pits;
    };
    std::vector<Level> levels(View v) const;

    // Контуры модели с этой стороны: изломы поверхности и её очертания.
    // Внутренних рёбер триангуляции нет, закрытое гранью отрезано. Сцеплены
    // концами в ломаные; высота есть у ломаной, лежащей на ней целиком.
    struct Wire {
        std::optional<double> height;
        Geo::Polyline path;
    };
    std::vector<Wire> wires(View v) const;

    // Всё вместе по сторонам из маски views. Ноль глубины вида сверху -- topZero,
    // у прочих -- ближняя к зрителю точка модели. Стороны считаются одновременно;
    // ready зовётся после каждой, из рабочего потока, но не двумя сразу.
    std::vector<Projection> projections(uint8_t views, double topZero, const std::function<void()>& ready = {}) const;

private:
    std::optional<Projection> projection(View view, double topZero, const QString& name) const;
    // Номера граней, от которых силуэт и площадки зависят: без закрытых целиком
    // и видимых с ребра. Точная геометрия дорога, а у собранной детали снаружи
    // видна малая доля граней.
    std::vector<int> exposed(View v) const;
};

} // namespace M3d
