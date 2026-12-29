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

// Сборка 3D-геометрии DXF (многогранные/полигональные сети POLYLINE, 3DFACE)
// и построение по ней ортогональных проекций-силуэтов.
// Плоские сущности сюда не попадают: они, как и раньше, рисуются в свой слой.

#include "geo/polygon.h"

#include <QVector3D>
#include <array>
#include <optional>
#include <vector>

namespace Dxf {

struct Face3D;
struct PolyLine;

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

struct Model3D {
    std::vector<QVector3D> verts;
    struct Face {
        std::array<int, 4> v; // индексы в verts; четвёртый < 0 -- грань треугольная
        uint8_t hidden{};     // биты рёбер k -> k + 1, объявленных скрытыми
        int size() const { return v[3] < 0 ? 3 : 4; }
    };
    std::vector<Face> faces;

    // POLYLINE с флагом 64 (многогранная сеть) или 16 (полигональная сеть).
    void addPolyLine(const PolyLine& pl);
    // 3DFACE с ненулевой Z.
    void addFace3D(const Face3D& face);

    bool empty() const { return faces.empty(); }
    void clear() { verts.clear(), faces.clear(); }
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
};

} // namespace Dxf
