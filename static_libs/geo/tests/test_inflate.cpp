// Офсет региона: наружу, внутрь и замыкание.
//
// Площадь меряется РАСТРОМ, а не разбором точных контуров: проверять надо
// именно то, что видно на экране, а растр ловит и перепутанную ориентацию
// дырки, и потерянный кусок региона -- то, чего сумма площадей контуров не
// заметила бы.

#include "geo/boolean.h"
#include "geo/path.h"
#include "geo/util.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>

using namespace Qt::StringLiterals;

using namespace Geo;

namespace {

constexpr int pixelsPerUnit = 10;
constexpr int rasterSize = 400; // окно [-20, 20] по обеим осям

// Допуск на растр: погрешность идёт по ПЕРИМЕТРУ (полпикселя на краю), и
// на фигурах этого теста укладывается в единицы квадратных единиц.
constexpr double areaTolerance = 0.5;

double rasterArea(const Polygons& region) {
    QImage image(rasterSize, rasterSize, QImage::Format_ARGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        painter.translate(rasterSize / 2, rasterSize / 2);
        painter.scale(pixelsPerUnit, -pixelsPerUnit); // Y вверх, как на чертеже
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        painter.drawPath(region.toPath());
    }
    long long filled = 0;
    for(int y = 0; y < rasterSize; ++y)
        for(int x = 0; x < rasterSize; ++x)
            if(qGray(image.pixel(x, y)) < 128) ++filled;
    return static_cast<double>(filled) / (pixelsPerUnit * pixelsPerUnit);
}

Polyline rectangle(double x0, double y0, double x1, double y1, bool counterClockwise) {
    Polyline poly{Vertex(x0, y0), Vertex(x1, y0), Vertex(x1, y1), Vertex(x0, y1)};
    poly.closed = true;
    if(!counterClockwise) poly.reverse();
    return poly;
}

// Площадь квадрата со стороной `side`, раздутого на `r`: сам квадрат, по
// прямоугольнику на каждую сторону и полный круг, собранный из четырёх
// четвертей в углах.
double grownSquareArea(double side, double r) {
    return side * side + 4.0 * side * r + std::numbers::pi * r * r;
}

} // namespace

class InflateTest : public QObject {
    Q_OBJECT

private slots:
    void outwardGrowsByMinkowskiDisc();
    void inwardShrinksExactly();
    void holeGrowsInwardAndShrinksOutward();
    void closingRestoresOriginalArea();
    void zeroDeltaIsIdentity();
    void erosionThickerThanBodyEmptiesIt();
    void arcSmallerThanOffsetStaysOneArc();
    void shrunkDiscKeepsTwoVertices();
    void rejectedCapsuleLeavesNoGap();
    void secondOffsetLeavesNoSlit();
    void inwardOffsetLeavesNoNeedle();
    void roundSpotIsPlainInflate();
    void spotShrinksRectangle_data();
    void spotShrinksRectangle();
    void longSpotKeepsThinTrackDark();
    void spotStaysOffHole();
    void spotGrowsLineAndBody();
    void rectangleSweepsHexagon();
    void rectangleSweepsJointAndPoint();
    void oneSidedBandMatchesFull();
    void swallowedHolesAndBodies();
};

// Прямоугольник, проведённый по отрезку, заметает шестиугольник: сам
// прямоугольник плюс проекции хода на обе стороны.
void InflateTest::rectangleSweepsHexagon() {
    constexpr double w = 2.0, h = 1.0;
    const Polygons swept = sweepRectangle(Polyline{Vertex(0.0, 0.0), Vertex(5.0, 3.0)}, w, h);
    QCOMPARE(swept.size(), std::size_t{1});
    QVERIFY(std::abs(swept.area() - (w * h + 5.0 * h + 3.0 * w)) < 1e-9);
    QCOMPARE(swept.boundingRect(), QRectF(-1.0, -0.5, 7.0, 4.0));
}

void InflateTest::rectangleSweepsJointAndPoint() {
    // Прямой угол: стык накрыт самим прямоугольником, без щели и скругления.
    const Polygons corner = sweepRectangle(Polyline{Vertex(0.0, 0.0), Vertex(4.0, 0.0), Vertex(4.0, 4.0)}, 1.0, 1.0);
    QCOMPARE(corner.size(), std::size_t{1});
    QVERIFY(std::abs(corner.area() - 9.0) < 1e-9);

    const Polygons point = sweepRectangle(Polyline{Vertex(1.0, 1.0)}, 2.0, 3.0);
    QVERIFY(std::abs(point.area() - 6.0) < 1e-9);
    QVERIFY(sweepRectangle(Polyline{Vertex(0.0, 0.0), Vertex(1.0, 0.0)}, 0.0, 1.0).empty());
}

// Дуга РАДИУСОМ МЕНЬШЕ офсета -- случай, на котором внутренняя окружность
// вырождается. Прежде её резали на хорды и раздували каждую отдельно: вместо
// одной дуги на выходе была цепочка колпачков, разделённых прямыми. Проверяем
// обе стороны дела -- и форму (площадь полукруга считается точно), и то, что
// дуга осталась ОДНОЙ.
void InflateTest::arcSmallerThanOffsetStaysOneArc() {
    constexpr double R = 1.0, delta = 6.0, r = delta / 2; // r = 3 > R
    // Полукруг: две вершины, дуга сверху (прогиб +1 -- полуокружность) и
    // прямая обратно.
    Polyline half{Vertex(-R, 0.0, 1.0), Vertex(R, 0.0)};
    half.closed = true;
    const Polygons base{Polylines{half}};
    QVERIFY(std::abs(rasterArea(base) - std::numbers::pi * R * R / 2) < areaTolerance);

    const Polygons grown = Inflate(base, +delta);

    // Раздутый полукруг: круг радиуса R + r сверху, снизу -- прямоугольник
    // 2R x r и два четвертькруга по концам диаметра.
    const double expected = std::numbers::pi * (R + r) * (R + r) / 2 // верх
        + 2 * R * r                                                  // полоса под диаметром
        + std::numbers::pi * r * r / 2;                              // два конца
    QVERIFY(std::abs(rasterArea(grown) - expected) < areaTolerance);

    // Дуг в контуре ровно столько, сколько их в фигуре: одна снаружи и по
    // одной на конец диаметра. Цепочка хорд дала бы их десятки.
    const Polylines contours = grown.contours(); // отдаётся ЗНАЧЕНИЕМ
    QCOMPARE(contours.size(), 1u);
    const auto arcs = std::ranges::count_if(contours.front(), &Vertex::isArc);
    QVERIFY2(arcs <= 3, qPrintable(QString::number(arcs)));
}

void InflateTest::outwardGrowsByMinkowskiDisc() {
    constexpr double side = 20.0, delta = 4.0, r = delta / 2;
    const Polygons base{Polylines{rectangle(-10, -10, 10, 10, true)}};

    QVERIFY(std::abs(rasterArea(base) - side * side) < areaTolerance);
    QVERIFY(std::abs(rasterArea(Inflate(base, +delta)) - grownSquareArea(side, r)) < areaTolerance);
}

void InflateTest::inwardShrinksExactly() {
    constexpr double side = 20.0, delta = 4.0, r = delta / 2;
    const Polygons base{Polylines{rectangle(-10, -10, 10, 10, true)}};

    // Эрозия квадрата диском -- снова квадрат, с ОСТРЫМИ углами: скругление
    // при сжатии уходит внутрь и срезает не углы, а ничего.
    const double expected = (side - 2 * r) * (side - 2 * r);
    QVERIFY(std::abs(rasterArea(Inflate(base, -delta)) - expected) < areaTolerance);
}

void InflateTest::holeGrowsInwardAndShrinksOutward() {
    constexpr double side = 20.0, hole = 6.0, delta = 4.0, r = delta / 2;
    // Дырка -- контур обратной ориентации: в плоском списке вложенность
    // выражается только ею.
    const Polygons base{
        Polylines{
                  rectangle(-10, -10, 10, 10, true),
                  rectangle(-3, -3, 3, 3, false)}
    };
    QVERIFY(std::abs(rasterArea(base) - (side * side - hole * hole)) < areaTolerance);

    // Сжатие тела растит дырку -- по тем же правилам, что тело сжимается.
    const double shrunk = (side - 2 * r) * (side - 2 * r) - grownSquareArea(hole, r);
    QVERIFY(std::abs(rasterArea(Inflate(base, -delta)) - shrunk) < areaTolerance);

    // Раздувание, наоборот, дырку ужимает: 6x6 минус по r с каждой стороны.
    const double grown = grownSquareArea(side, r) - (hole - 2 * r) * (hole - 2 * r);
    QVERIFY(std::abs(rasterArea(Inflate(base, +delta)) - grown) < areaTolerance);
}

void InflateTest::closingRestoresOriginalArea() {
    // Замыкание выпуклой фигуры -- тождество: скруглять нечего, затягивать
    // тоже. Заодно проверяется, что регион переживает цепочку операций, не
    // выходя из точного домена.
    constexpr double side = 20.0, delta = 4.0;
    const Polygons base{Polylines{rectangle(-10, -10, 10, 10, true)}};

    const Polygons closed = Inflate(Inflate(base, +delta), -delta);
    QVERIFY(std::abs(rasterArea(closed) - side * side) < areaTolerance);
}

void InflateTest::zeroDeltaIsIdentity() {
    const Polygons base{Polylines{rectangle(-10, -10, 10, 10, true)}};
    const double area = rasterArea(base);

    QVERIFY(std::abs(rasterArea(Inflate(base, 0.0)) - area) < areaTolerance);
}

void InflateTest::erosionThickerThanBodyEmptiesIt() {
    // Полоса шириной 4 при сжатии на 6 (по 3 с каждой стороны) исчезает
    // целиком -- пустой регион здесь законный ответ, а не сбой.
    const Polygons strip{Polylines{rectangle(-10, -2, 10, 2, true)}};
    QVERIFY(rasterArea(strip) > 0.0);

    const Polygons eroded = Inflate(strip, -6.0);
    QCOMPARE(rasterArea(eroded), 0.0);
    QCOMPARE(eroded.all().size(), std::size_t(0));
}

// Круглая дырка, которую заливает pocket концентрическими витками: каждый
// виток -- Inflate ИСХОДНОГО диска внутрь на свою глубину. Свип режет
// окружность на несколько x-монотонных кусков, и при материализации они
// сшиваются обратно в одну дугу; размах кусков считается по округлённым
// концам и в сумме недобирает до 2*pi на ~1e-8 -- порог полного оборота это
// пропускало, и окружность схлопывалась в ОДНУ вершину с прогибом ~1e8, а
// contours() её потом браковал как вырожденную. В pocket так пропадали все
// витки заливки, кроме первого. Окружность обязана оставаться двумя вершинами.
void InflateTest::shrunkDiscKeepsTwoVertices() {
    // Диск с дыркой -- как приходит из чертежа; дырка -- как её отдаёт
    // разность «граница минус медь» (Polygon без дырок).
    const Polygons disc{Polylines{circle(6.0)}};
    const Polygons ring = Polygons{Polylines{circle(30.0)}} - disc;
    const Polygons hole = Polygons{Polylines{circle(30.0)}} - ring;
    QCOMPARE(hole.all().size(), 1u);

    const Polygons region = Inflate(hole, -0.5); // r = 2.75
    for(int i = 1; i <= 10; ++i) {
        const Polygons loop = Inflate(region, -0.5 * i);
        const double r = 2.75 - 0.25 * i;
        QVERIFY2(!loop.empty(), qPrintable(u"виток %1 пуст"_s.arg(i)));
        QVERIFY(std::abs(loop.area() - std::numbers::pi * r * r) < 1e-6);
        const Polylines contours = loop.contours();
        QCOMPARE(contours.size(), 1u);
        // Канон окружности -- две половины (прогиб +-1): такой её пишет
        // одной командой вывод УП, и такой её пересобирает поворот начала.
        const Polyline& loop0 = contours.front();
        QVERIFY2(loop0.size() == 2, qPrintable(u"виток %1: вершин %2"_s.arg(i).arg(loop0.size())));
        const bool halves = std::abs(std::abs(loop0.front().bulge) - 1.0) < 1e-9
            && std::abs(std::abs(loop0.back().bulge) - 1.0) < 1e-9;
        QVERIFY2(halves, qPrintable(u"виток %1: прогибы %2 и %3"_s.arg(i).arg(loop0.front().bulge).arg(loop0.back().bulge)));
        QVERIFY(std::abs(loop0.perimeter() - 2.0 * std::numbers::pi * r) < 1e-6);
    }
}

// Капсула этой дуги в точный домен не собирается: невезучая тройка точек.
// Прежде она просто выпадала, и полоса вокруг дуги рвалась на её середине.
void InflateTest::rejectedCapsuleLeavesNoGap() {
    const Polyline arc{
        Vertex{265.61281983800558, -61.392169301496168, 0.037386380040878471},
        Vertex{265.61281259820697, -61.391097975624319}
    };
    const QPointF underOuterArc{265.62328675041039, -61.391562880868882}; // на 1 нм внутри
    QVERIFY(Inflate(Polylines{arc}, 2.0 * 0.010450745428949942).contains(underOuterArc));
}

// Пятно width x height, повёрнутое на angle против часовой: сдвиг его концов.
static QPointF spotShift(double width, double height, double angle) {
    const double half = std::abs(width - height) / 2;
    const double a = (angle + (height > width ? 90.0 : 0.0)) * std::numbers::pi / 180.0;
    return {half * std::cos(a), half * std::sin(a)};
}

void InflateTest::roundSpotIsPlainInflate() {
    const Polygons base{
        Polylines{rectangle(-10, -10, 10, 10, true), rectangle(-3, -3, 3, 3, false)}
    };
    for(double delta: {-2.0, 2.0}) {
        const Polylines plain = Inflate(base, delta).contours(), spot = InflateSpot(base, delta, {}).contours();
        QCOMPARE(spot.size(), plain.size());
        for(auto&& [l, r]: std::views::zip(spot, plain))
            QVERIFY(std::ranges::equal(l, r, [](const Vertex& a, const Vertex& b) {
                return a.x() == b.x() && a.y() == b.y() && a.bulge == b.bulge;
            }));
    }
}

void InflateTest::spotShrinksRectangle_data() {
    QTest::addColumn<double>("width");
    QTest::addColumn<double>("height");
    QTest::addColumn<double>("angle");
    for(double angle: {0.0, 30.0, 45.0, 90.0, 137.0}) {
        QTest::addRow("6x2 %g", angle) << 6.0 << 2.0 << angle;
        QTest::addRow("2x6 %g", angle) << 2.0 << 6.0 << angle;
        QTest::addRow("2.5x2 %g", angle) << 2.5 << 2.0 << angle;
        QTest::addRow("12x1 %g", angle) << 12.0 << 1.0 << angle;
    }
}

// Середина пятна не подходит к стороне ближе половины его размаха поперёк неё,
// и ровно на столько подойти может.
void InflateTest::spotShrinksRectangle() {
    QFETCH(double, width);
    QFETCH(double, height);
    QFETCH(double, angle);
    const Polygons base{Polylines{rectangle(-10, -8, 10, 8, true)}};
    const QPointF shift = spotShift(width, height, angle);
    const double r = std::min(width, height) / 2;
    const double halfX = r + std::abs(shift.x()), halfY = r + std::abs(shift.y());

    const Polygons centers = InflateSpot(base, -2 * r, shift);
    QVERIFY(std::abs(centers.area() - (20 - 2 * halfX) * (16 - 2 * halfY)) < 1e-6);
    const QRectF rect = centers.boundingRect();
    QVERIFY(std::abs(rect.right() - (10 - halfX)) < 1e-6);
    QVERIFY(std::abs(rect.bottom() - (8 - halfY)) < 1e-6);
}

// Дорожка втрое уже пятна лежит между его концами: оба конца её не видят, а
// луч засветил бы. Середина пятна должна обойти её с запасом во всю длину.
void InflateTest::longSpotKeepsThinTrackDark() {
    const Polygons base = Polygons{Polylines{rectangle(-15, -10, 15, 10, true)}}
        - Polygons{Polylines{rectangle(-0.1, -9, 0.1, 9, true)}};
    const QPointF shift = spotShift(6.0, 1.0, 0.0);
    const Polygons centers = InflateSpot(base, -1.0, shift);
    for(double x = -3.09; x <= 3.09; x += 0.103)
        QVERIFY2(!centers.contains(QPointF{x, 0.0}), qPrintable(QString::number(x)));
    QVERIFY(centers.contains(QPointF{-3.11, 0.0}));
    QVERIFY(centers.contains(QPointF{3.11, 0.0}));
}

// Перебором: из любой разрешённой точки пятно не достаёт ни до круглой
// площадки посреди области, ни до края. И наоборот -- запрещено не лишнее.
void InflateTest::spotStaysOffHole() {
    constexpr double hole = 2.0, r = 0.5;
    const Polygons base{Polylines{circle(40.0)}};
    const Polygons region = base - Polygons{Polylines{circle(2 * hole)}};
    const QPointF shift = spotShift(3.0, 1.0, 30.0);
    const Polygons centers = InflateSpot(region, -2 * r, shift);
    for(double x = -6; x <= 6; x += 0.21)
        for(double y = -6; y <= 6; y += 0.21) {
            // расстояние от начала координат до отрезка пятна
            const double len2 = QPointF::dotProduct(shift, shift);
            const double t = std::clamp(-(x * shift.x() + y * shift.y()) / len2, -1.0, 1.0);
            const double gap = std::hypot(x + t * shift.x(), y + t * shift.y()) - r - hole;
            const bool allowed = centers.contains(QPointF{x, y});
            if(gap < -r / 30) QVERIFY2(!allowed, qPrintable(u"%1 %2"_s.arg(x).arg(y)));
            if(gap > 1e-6) QVERIFY2(allowed, qPrintable(u"%1 %2"_s.arg(x).arg(y)));
        }
}

void InflateTest::spotGrowsLineAndBody() {
    // Линия поперёк пятна: полоса шириной в его длину, концы -- полукапсулы.
    const Polygons line = InflateSpot(Polylines{Polyline{Vertex(0, -5), Vertex(0, 5)}}, 2.0, spotShift(6.0, 2.0, 0.0));
    const QRectF rect = line.boundingRect();
    QVERIFY(std::abs(rect.width() - 6.0) < 1e-6 && std::abs(rect.height() - 12.0) < 1e-6);
    QVERIFY(line.contains(QPointF{1.0, 0.0}));

    const Polygons body = InflateSpot(Polygons{Polylines{rectangle(-5, -5, 5, 5, true)}}, 2.0, spotShift(6.0, 2.0, 90.0));
    const QRectF grown = body.boundingRect();
    QVERIFY(std::abs(grown.width() - 12.0) < 1e-6 && std::abs(grown.height() - 16.0) < 1e-6);
}

// Повторный офсет скруглённого угла: на стыке дуги с отрезком первый оставляет
// кривую в сотую нанометра, и второй открывал там щель до самой стенки. Контур
// шёл по ней туда и обратно -- фреза заезжала в деталь на свой радиус.
void InflateTest::secondOffsetLeavesNoSlit() {
    auto reversals = [](const Polyline& contour) {
        int count{};
        for(std::size_t i{}; i < contour.size(); ++i) {
            const Vertex& from = contour[i];
            const Vertex& tip = contour[(i + 1) % contour.size()];
            const QPointF in = QPointF{tip} - from;
            const QPointF out = QPointF{contour[(i + 2) % contour.size()]} - tip;
            const double scale = std::hypot(in.x(), in.y()) * std::hypot(out.x(), out.y());
            count += !from.isArc() && !tip.isArc() && scale > 1e-6
                && QPointF::dotProduct(in, out) < -0.999 * scale;
        }
        return count;
    };

    const double quarter = std::tan(std::numbers::pi / 8.0);
    for(const double x: {1.1, 13.37})
        for(const double first: {0.01, 0.02, 0.05}) {
            const double y = -91.1, r = 0.1;
            Polyline body{Vertex(x, y - 0.635), Vertex(x + 1.27, y - 0.635), Vertex(x + 1.27, y + 0.635 - r, quarter),
                Vertex(x + 1.27 - r, y + 0.635), Vertex(x, y + 0.635)};
            body.closed = true;
            const Polygons grown = Inflate(Inflate(Polygons{Polylines{body}}, first), 0.15);
            for(const Polyline& contour: grown.contours())
                QVERIFY2(!reversals(contour), qPrintable(u"x %1, припуск %2"_s.arg(x).arg(first)));
        }
}

// Контур образца Ucamco (4.11.6): вершины округлены до формата файла, и на
// стыке двух дуг одной окружности свип оставляет кривую в 6e-9 мм. Щель у её
// торца пускала смещённый внутрь контур иглой до стенки.
void InflateTest::inwardOffsetLeavesNoNeedle() {
    Polyline body{Vertex(0.6830127018922194, 7.383974602786356, 0.5773502779506822),
        Vertex(1.0580127018922192, 7.167468245269451, 0.4142135623730958),
        Vertex(1.881569860407207, 10.241025403784437, 0.41421356237310114),
        Vertex(1.5400635094610968, 10.332531754730548),
        Vertex(-1.0580127018922192, 8.832531754730548, 0.9999999999999994),
        Vertex(-0.8080127018922193, 8.399519052838329),
        Vertex(1.5580127018922194, 9.765544456622766, -0.3728246916689544),
        Vertex(0.8080127104279318, 7.600480952089766, 0.2679491959524032)};
    body.closed = true;
    for(const double shift: {0.05, 0.1, 0.15, 0.2, 0.225}) {
        const Polygons inner = Inflate(Polygons{Polylines{body}}, -2 * shift);
        QVERIFY(!inner.empty());
        for(const Polyline& contour: inner.contours())
            for(const Vertex& v: contour)
                QVERIFY2(closestPoint(body, v).distance > shift - 1e-4, qPrintable(u"отступ %1: %2 %3"_s.arg(shift).arg(v.x()).arg(v.y())));
    }
}

// Офсету полоса нужна с одной стороны границы, и строит он её не всю: без
// дисков на внутренней стороне изломов. Результат обязан совпасть с тем, что
// даёт полная полоса, -- на фигуре с выпуклыми и вогнутыми углами, дугами и
// сторонами короче радиуса.
void InflateTest::oneSidedBandMatchesFull() {
    const double k = std::tan(std::numbers::pi / 8.0);
    Polyline body{{-8, -6}, {8, -6}, {8, 0}, {7.9, 0}, {7.9, 0.1}, {8, 0.1}, {8, 6, k}, {6, 8}, {1, 8}, {1, 2}, {-1, 2}, {-1, 8}, {-8, 8}};
    body.closed = true;
    Polyline hole{{-5, -4}, {-5, -1}, {-2, -1, -k}, {-1, -2}, {-1, -4}};
    hole.closed = true;
    const Polygons region{Polylines{body, hole}};

    for(double d: {0.05, 0.3, 0.9}) {
        const Polygons band = region.boundaryBand(d);
        const Polygons grown = Inflate(region, 2 * d), shrunk = Inflate(region, -2 * d);
        QVERIFY(std::abs(((region | band) ^ grown).area()) < 1e-9);
        QVERIFY(std::abs(((region - band) ^ shrunk).area()) < 1e-9);
    }
}

// Вырез уже двух радиусов зарастает целиком, узкое тело целиком пропадает --
// в полосу они идут как есть, без капсул. Тело с перетяжкой в одну точку при
// этом не должно ронять вычитание: его граница проходит через точку дважды.
void InflateTest::swallowedHolesAndBodies() {
    Polylines sieve{rectangle(-10, -10, 10, 10, true)};
    for(int x{-8}; x <= 8; x += 2)
        for(int y{-8}; y <= 8; y += 2)
            sieve.push_back(rectangle(x - 0.3, y - 0.2, x + 0.3, y + 0.2, false));
    const Polygons region{sieve};
    QCOMPARE(region.all().front().holes().size(), std::size_t{81});

    const Polygons grown = Inflate(region, 0.5);
    QCOMPARE(grown.size(), std::size_t{1});
    QVERIFY(grown.all().front().holes().empty());
    QVERIFY(std::abs(grown.area() - (400.0 + 4 * 20 * 0.25 + std::numbers::pi * 0.0625)) < 1e-6);

    // Щель шире двух радиусов остаётся, и ровно на свою ширину.
    const Polygons slot = Inflate(region, 0.3);
    QCOMPARE(slot.all().front().holes().size(), std::size_t{81});
    QVERIFY(std::abs(slot.area() - (400.0 + 4 * 20 * 0.15 + std::numbers::pi * 0.0225 - 81 * 0.3 * 0.1)) < 1e-6);

    // Два квадрата углом к углу и полоска между двумя кругами.
    Polygons knot{Polylines{rectangle(0, 0, 1, 1, true)}};
    knot |= Polygons{Polylines{rectangle(1, 1, 2, 2, true)}};
    knot |= Polygons{Polylines{rectangle(5, 5, 9, 9, true)}};
    const Polygons left = Inflate(knot, -1.5);
    QCOMPARE(left.size(), std::size_t{1});
    QVERIFY(std::abs(left.area() - 2.5 * 2.5) < 1e-9);
    QVERIFY(Inflate(knot, -4.5).empty());
}

QTEST_APPLESS_MAIN(InflateTest)
#include "test_inflate.moc"
