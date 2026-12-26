#pragma once

// Операции над ПУТЁМ, а не над областью: точка на нём, разрез, одна сторона
// обхода, подвод к контуру. Точный домен здесь не нужен: у пути нет площади, и
// всё считается в прогибах, как он и хранится.

#include "geo/polyline.h"

#include <cstddef>
#include <limits>
#include <utility>

namespace Geo {

// Ближайшая к `point` ТОЧКА КОНТУРА -- не вершина, а точка на сегменте, дуги
// включительно: у офсетной петли из двух дуг вершины могут стоять где угодно,
// а ближе всего к соседу почти всегда середина дуги.
struct ClosestPoint {
    std::size_t segment{}; // индекс начальной вершины сегмента
    double t{};            // параметр на сегменте: 0 -- начало, 1 -- конец
    QPointF point;
    double distance{std::numeric_limits<double>::max()};
};
ClosestPoint closestPoint(const Polyline& polyline, QPointF point);

// Внутри ли точка области с такими границами (even-odd). Polygons::contains
// отвечает точно, но на тысячах точек стоит секунд; для точек, которым граница
// не важна до микрона, хватает этого.
bool encloses(const Polylines& contours, QPointF point);

// Единичная касательная к сегменту в доле t его длины. У дуги хорда врёт:
// направление задаёт сама окружность.
QPointF tangentAt(const Vertex& from, const Vertex& to, double t);

// Режет РАЗОМКНУТЫЙ путь в точке на расстоянии `length` от начала, считая по
// дуге. `length` вне (0, периметр) отдаёт весь путь одной половиной.
std::pair<Polyline, Polyline> splitAt(const Polyline& path, double length);

// Замкнутый контур -> разомкнутый путь, который начинается и кончается в точке
// на расстоянии `length` от первой вершины.
Polyline openedAt(const Polyline& contour, double length);

// Одна сторона обхода РАЗОМКНУТЫХ линий. contours -- граница их офсета (обход
// кругом), paths -- сами линии; остаётся то, что лежит слева (left) или справа
// от них, если идти от начала линии к концу. Торцы -- участки, ближайшая точка
// которых -- конец линии, -- выбрасываются, и путь тянется ровно вдоль линии.
//
// Тесные места решать не нужно: их уже решил сам офсет. Контур, целиком
// лежащий по одну сторону (дырка у почти замкнутой линии), остаётся замкнутым.
// Обход -- как у contours.
Polylines oneSide(const Polylines& contours, const Polylines& paths, bool left);

// Контур, пройденный с точки `at` (длина вдоль него), с подводом и отводом:
// короткие дуги радиуса `radius`, касательные к контуру и отстоящие концом от
// него на `gap` -- по нормали к сегменту, и у дуги тоже. left -- свободное место
// слева по ходу. Конец круга на длину подвода заходит за начало, чтобы на шве
// не осталось следа. Не вышло (радиус мал для такого отхода, контур короче
// подводов) -- путь пуст.
struct LeadPath {
    Polyline path;
    double lead{}; // длина подвода; столько же у отвода
    bool operator!() const { return path.empty(); }
};
LeadPath withLeads(const Polyline& contour, double at, double gap, double radius, bool left);

} // namespace Geo
