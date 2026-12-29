// Змейка (Geo::zigzagFill): покрытие строками, дырки, поворот штриховки.
//
// Покрытие меряется суммой длин ГОРИЗОНТАЛЬНЫХ сегментов: строки идут через
// step, и их суммарная длина обязана сходиться к площади региона, делённой
// на шаг. Куски границы в эту сумму почти не попадают -- они вертикальные.

#include "geo/boolean.h"
#include "geo/fill.h"
#include "geo/path.h"
#include "geo/util.h"

#include <QTest>

#include <algorithm>
#include <cmath>
#include <ranges>

using namespace Geo;

namespace {

Polyline rect(double x0, double y0, double x1, double y1, bool ccw = true) {
    Polyline poly{Vertex(x0, y0), Vertex(x1, y0), Vertex(x1, y1), Vertex(x0, y1)};
    poly.closed = true;
    if(!ccw) poly.reverse();
    return poly;
}

// Длина сегментов, отклонённых от направления angle° не больше чем на волос.
double directedLength(const Polylines& paths, double angle) {
    const QPointF dir{std::cos(qDegreesToRadians(angle)), std::sin(qDegreesToRadians(angle))};
    double sum{};
    for(const Polyline& p: paths)
        for(size_t i{}; i + 1 < p.size(); ++i) {
            const QPointF d = p[i + 1] - p[i];
            const double len = std::hypot(d.x(), d.y());
            if(len > 0.0 && std::abs(d.x() * dir.x() + d.y() * dir.y()) / len > 1.0 - 1e-9)
                sum += len;
        }
    return sum;
}

} // namespace

class FillTest : public QObject {
    Q_OBJECT

private slots:
    void emptyInputs();
    void squareCoverage();
    void holeSplitsRows();
    void angleRotatesRows();
    void rowsAreCentered();
    void narrowRegionsGetRow();
    void roundedRegionKeepsBoundaryArcs();
    void convexRegionKeepsTool();
    void neverLeavesRegion();
    void tangentRowStaysOutside();
    void bothWallsBehindOuterRows();
};

void FillTest::emptyInputs() {
    QVERIFY(zigzagFill(Polygons{}, 1.0).empty());
    const Polygons square{Polylines{rect(-9, -9, 9, 9)}};
    QVERIFY(zigzagFill(square, 0.0).empty());
    // Шаг много шире региона: одна строка посередине, а не крэш и не пустота.
    const Polylines one = zigzagFill(square, 1000.0);
    QCOMPARE(one.size(), 1u);
    QVERIFY(directedLength(one, 0.0) > 17.0);
}

void FillTest::squareCoverage() {
    const Polygons square{Polylines{rect(-9, -9, 9, 9)}}; // 18 x 18
    const Polylines fill = zigzagFill(square, 1.0);
    QVERIFY(!fill.empty());

    // Строк ~18-20 (центровка добавляет краевые), каждая длиной 18:
    // покрытие площадь/шаг = 324 с запасом на краевые строки.
    const double rows = directedLength(fill, 0.0);
    QVERIFY2(rows > 300.0 && rows < 380.0, qPrintable(QString::number(rows)));
}

void FillTest::holeSplitsRows() {
    const Polygons body{
        Polylines{rect(-10, -10, 10, 10), rect(-3, -3, 3, 3, false)}
    };
    const Polylines fill = zigzagFill(body, 1.0);
    QVERIFY(!fill.empty());

    // 400 - 36 = 364 площади: строки рвутся о дырку, но покрытие сходится.
    const double rows = directedLength(fill, 0.0);
    QVERIFY2(rows > 330.0 && rows < 440.0, qPrintable(QString::number(rows)));
}

void FillTest::roundedRegionKeepsBoundaryArcs() {
    // Диск: вся граница -- дуги, и каждый кусок границы между строками
    // начинается дугой. Склейка обязана сохранить прогиб первой вершины
    // куска: в змейке любой НЕгоризонтальный сегмент -- это граница, и у
    // диска он не может быть прямым.
    Polyline circle{Vertex(9.0, 0.0, 1.0), Vertex(-9.0, 0.0, 1.0)};
    circle.closed = true;
    const Polylines fill = zigzagFill(Polygons{Polylines{circle}}, 3.0);
    QVERIFY(!fill.empty());

    std::size_t boundarySegments{};
    for(const Polyline& p: fill)
        for(size_t i{}; i + 1 < p.size(); ++i) {
            if(std::abs(p[i + 1].y() - p[i].y()) < 1e-9) continue; // строка змейки
            ++boundarySegments;
            QVERIFY2(p[i].isArc(), qPrintable(QString(u"прямой кусок границы диска в точке (%1, %2)").arg(p[i].x()).arg(p[i].y())));
        }
    QVERIFY(boundarySegments > 0);
}

// У выпуклого тела змейка идёт строка за строкой, без отрыва. Вторым проходом
// может оказаться только крайний сегмент диска: его кромка сходится сама в себя.
void FillTest::convexRegionKeepsTool() {
    Polyline disc{Vertex(9.0, 0.0, 1.0), Vertex(-9.0, 0.0, 1.0)};
    disc.closed = true;
    for(const Polyline& body: {rect(-9, -9, 9, 9), disc})
        for(double step: {1.0, 0.7, 3.0})
            for(double angle: {0.0, 30.0, 90.0})
                QVERIFY(zigzagFill(Polygons{Polylines{body}}, step, angle).size() <= 2);
}

// Паз шириной ровно в фрезу после сжатия на её радиус -- острие между двумя
// дугами, касающимися друг друга. От поворота штриховки такой вырез становился
// негодным и пропадал, а строки шли прямо через него.
void FillTest::neverLeavesRegion() {
    Polyline window{
        Vertex(22, 17),
        Vertex(26, 17), Vertex(26, 11), Vertex(18, 11), Vertex(18, 17), Vertex(21, 17), Vertex(21, 15), Vertex(22, 15)
    };
    window.closed = true;
    QVERIFY(window.signedArea() < 0.0);
    const Polygons pocket = Inflate(Polygons{Polylines{rect(0, 0, 30, 20), window}}, -1.0);
    const Polylines contours = pocket.contours();
    for(double step: {0.5, 2.0})
        for(double angle{}; angle < 180.0; angle += 5.0)
            for(const Polyline& path: zigzagFill(pocket, step, angle))
                for(const auto& [from, to]: segments(path)) {
                    if(from.isArc()) continue;
                    const double length = distance(from, to);
                    for(double at = 0.1; at < length; at += 0.1) {
                        const QPointF point = from + (to - from) * (at / length);
                        if(encloses(contours, point)) continue;
                        const auto near = std::ranges::min(contours | std::views::transform([point](const Polyline& c) { return closestPoint(c, point).distance; }));
                        QVERIFY2(near < 1e-3, qPrintable(QString(u"угол %1, шаг %2: строка вышла за границу на %3 мм").arg(angle).arg(step).arg(near)));
                    }
                }
}

// Дорожка дугой: строка касается внутреннего края зазора ровно посередине
// между пересечениями с внешним. Точка касания принадлежит области, и строка
// шла через саму дорожку.
void FillTest::tangentRowStaysOutside() {
    const Polyline track{Vertex(14, 8, 1.0), Vertex(14, 4)};
    const Polygons field{Polylines{rect(0, 0, 30, 20)}};
    const Polygons copper = Inflate(Polylines{track}, 0.4);
    const Polygons pocket = Inflate(field - copper, -0.4);
    // Строки ровно через касания: край зазора на 14 ± 1.6.
    for(double x: {12.4, 15.6}) {
        const Polylines rows = clipOpen(BooleanOp_::Intersection, {{Vertex(x, 0), Vertex(x, 20)}}, pocket);
        for(const Polyline& row: rows)
            for(const auto& [from, to]: segments(row))
                for(double at = 0.05; at < 1.0; at += 0.05)
                    QVERIFY(!copper.contains(from + (to - from) * at));
    }
    for(double angle: {0.0, 90.0})
        for(double step = 0.1; step < 1.0; step += 0.05)
            for(const Polyline& path: zigzagFill(pocket, step, angle))
                for(const auto& [from, to]: segments(path))
                    for(double at = 0.05; at < 1.0 && !from.isArc(); at += 0.05)
                        QVERIFY2(!copper.contains(from + (to - from) * at), qPrintable(QString(u"угол %1, шаг %2").arg(angle).arg(step)));
}

void FillTest::angleRotatesRows() {
    const Polygons square{Polylines{rect(-9, -9, 9, 9)}};
    const Polylines fill = zigzagFill(square, 1.0, 90.0);
    QVERIFY(!fill.empty());

    // Строки встали вертикально; горизонтальных осталось всего ничего.
    QVERIFY(directedLength(fill, 90.0) > 300.0);
    QVERIFY(directedLength(fill, 0.0) < 50.0);
}

// Высоты строк -- горизонтальных сегментов змейки внутри региона.
static std::vector<double> rowLevels(const Polylines& fill, double bottom, double top) {
    std::vector<double> ys;
    for(const Polyline& p: fill)
        for(std::size_t i{}; i + 1 < p.size(); ++i)
            if(const double y = p[i].y(); std::abs(y - p[i + 1].y()) < 1e-9 && y > bottom + 1e-6 && y < top - 1e-6)
                ys.push_back(y);
    std::ranges::sort(ys);
    return ys;
}

void FillTest::rowsAreCentered() {
    for(auto [height, step]: {std::pair{5.0, 0.8}, {2.0, 0.7}, {0.45, 0.3}, {18.0, 1.0}, {0.5, 0.5}}) {
        const std::vector ys = rowLevels(zigzagFill(Polygons{Polylines{rect(0, 0, 10, height)}}, step), 0.0, height);
        QVERIFY(!ys.empty());
        QVERIFY(std::abs(ys.front() - (height - ys.back())) < 1e-6); // зазоры равны
        QVERIFY(ys.front() <= step * 0.5 + 1e-6);
    }
}

void FillTest::narrowRegionsGetRow() {
    for(auto [height, step]: {std::pair{1.2, 3.0}, {0.3, 0.7}, {0.1, 1.5}}) {
        const std::vector ys = rowLevels(zigzagFill(Polygons{Polylines{rect(0, 0, 10, height)}}, step), 0.0, height);
        QCOMPARE(ys.size(), 1u);
        QVERIFY(std::abs(ys.front() - height * 0.5) < 1e-6);
    }
    // Узкий остров рядом с большим: строка есть и в нём.
    const Polygons both{Polylines{rect(0, 0, 10, 10), rect(20, 4.1, 30, 4.3)}};
    const Polylines fill = zigzagFill(both, 1.0);
    QVERIFY(std::ranges::any_of(fill, [](const Polyline& p) { return p.front().x() > 15.0; }));
}

// Кусок границы за крайней строкой идёт так, как шёл контур, и к хвосту пути
// он подходил через раз -- по чётности числа строк: полоса у дальней стенки то
// выбиралась, то нет. Обе стенки обязаны быть в пути при любом числе строк и
// любом повороте.
void FillTest::bothWallsBehindOuterRows() {
    for(double height: {19.0, 19.5, 20.0, 20.5})
        for(double angle: {0.0, 90.0, 180.0, 270.0}) {
            const Polygons region{Polylines{rect(0, 0, 29, height)}};
            const Polylines fill = zigzagFill(region, 0.5, angle);
            QCOMPARE(fill.size(), std::size_t{1});
            const QRectF box = fill.front().boundingRect();
            QVERIFY2(std::abs(box.width() - 29.0) < 1e-6 && std::abs(box.height() - height) < 1e-6,
                qPrintable(QString(u"высота %1, угол %2: путь %3 x %4").arg(height).arg(angle).arg(box.width()).arg(box.height())));
        }
}

QTEST_APPLESS_MAIN(FillTest)
#include "test_fill.moc"
