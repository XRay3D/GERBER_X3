// Вспомогательная обвязка: примитивы, математика дуг, трансформации, разбор
// пути Qt. Проверяется тем, что известно аналитически, -- площадью, периметром
// и габаритом, а не покоординатным сличением.

#include "geo/polygon.h"
#include "geo/util.h"

#include <QPainterPath>
#include <QTest>

#include <cmath>
#include <numbers>

using namespace Geo;

namespace {
constexpr double eps = 1e-9;

bool near(double a, double b, double tolerance = eps) { return std::abs(a - b) <= tolerance; }
} // namespace

class UtilTest : public QObject {
    Q_OBJECT

private slots:
    void primitivesMatchAnalyticShapes();
    void arcSplitsSweepAndClosesFullCircle();
    void bulgeMathRoundTrips();
    void transformKeepsShapeAndFlipsOnMirror();
    void similarityRejectsNonUniformScale();
    void closeAndReversedKeepArcs();
    void fromPathRecognisesArcsOfEllipse();
    void fromPathToleranceIsAbsolute();
    void fromPathKeepsOpenAfterClosed();
    void transformedPolygonKeepsOrientationCanon();
    void convexHullDropsInnerAndCollinear();
    void splitArcsKeepsShape();
    void healWeldsNoiseAndKeepsArcs();
    void healJoinsPiecesOfOneArc();
    void healStraightensWithinTolerance();
    void healDropsBackAndForth();
    void healDoesNotCreep();
};

void UtilTest::convexHullDropsInnerAndCollinear() {
    const Polyline hull = convexHull({{0, 0}, {4, 0}, {2, 0}, {4, 4}, {0, 4}, {1, 2}, {0, 0}});
    QCOMPARE(hull.size(), std::size_t(4));
    QVERIFY(hull.isClosed() && hull.isPositive());
    QVERIFY(near(hull.area(), 16.0, 1e-12));
    QVERIFY(convexHull({{0, 0}, {1, 1}, {2, 2}}).empty());
    QVERIFY(convexHull({{0, 0}, {1, 1}}).empty());
}

void UtilTest::primitivesMatchAnalyticShapes() {
    constexpr double d = 8.0, r = d / 2.0;
    const Polyline c = circle(d, {3.0, -2.0});
    QVERIFY(c.isClosed());
    QCOMPARE(c.size(), std::size_t(2)); // полный оборот прогибом не выражается -- две полуокружности
    QVERIFY(near(c.area(), pi * r * r, 1e-9));
    QVERIFY(near(c.perimeter(), 2.0 * pi * r, 1e-9));
    QVERIFY(c.isPositive()); // канон внешней границы -- против часовой стрелки
    const QRectF box = c.boundingRect();
    QVERIFY(near(box.width(), d, 1e-9) && near(box.height(), d, 1e-9));

    const Polyline rect = rectangle(10.0, 4.0, {1.0, 1.0});
    QVERIFY(rect.isClosed() && rect.isPositive());
    QVERIFY(near(rect.area(), 40.0));
    QVERIFY(near(rect.perimeter(), 28.0));

    // Стадион: прямая часть плюс два полукруга.
    constexpr double w = 10.0, h = 4.0, rr = h / 2.0;
    const Polyline ob = obround(w, h);
    QVERIFY(ob.isClosed() && ob.isPositive());
    QVERIFY(near(ob.area(), (w - h) * h + pi * rr * rr, 1e-9));
    QVERIFY(near(ob.perimeter(), 2.0 * (w - h) + 2.0 * pi * rr, 1e-9));
    // Вырожденный случай -- окружность, а не прямоугольник с нулевыми прямыми.
    QVERIFY(near(obround(6.0, 6.0).area(), pi * 9.0, 1e-9));
}

void UtilTest::arcSplitsSweepAndClosesFullCircle() {
    constexpr double r = 5.0;

    const Polyline quarter = arc({}, r, 0.0, pi / 2.0);
    QVERIFY(!quarter.isClosed());
    QVERIFY(near(quarter.perimeter(), r * pi / 2.0, 1e-9));

    // Больше полуокружности -- режется, иначе прогиб уходит в бесконечность.
    const Polyline threeQuarters = arc({}, r, 0.0, 1.5 * pi);
    QVERIFY(threeQuarters.size() > 2);
    QVERIFY(near(threeQuarters.perimeter(), r * 1.5 * pi, 1e-9));
    for(const Vertex& v: threeQuarters)
        QVERIFY(std::abs(v.bulge) <= 1.0 + eps); // ни один кусок не длиннее полуокружности

    const Polyline full = arc({}, r, 0.0, 2.0 * pi);
    QVERIFY(full.isClosed());
    QVERIFY(near(full.area(), pi * r * r, 1e-9));
    QVERIFY(full.isPositive());

    const Polyline reversedFull = arc({}, r, 0.0, -2.0 * pi);
    QVERIFY(reversedFull.isClosed());
    QVERIFY(!reversedFull.isPositive()); // отрицательный размах -- обход по часовой

    // Полный оборот начинается ТАМ, ГДЕ ЗАКАЗАНО: вызывающий стыкует с началом
    // обхода остальной контур (в Gerber окружность приходит серединой пути), и
    // подменять его точкой на оси нельзя.
    for(const double start: {0.0, pi / 3.0, -2.0}) {
        const Polyline turn = arc({3.0, -1.0}, r, start, 2.0 * pi);
        const QPointF expected{3.0 + r * std::cos(start), -1.0 + r * std::sin(start)};
        QVERIFY(near(QPointF(turn.front()).x(), expected.x(), 1e-9));
        QVERIFY(near(QPointF(turn.front()).y(), expected.y(), 1e-9));
        QVERIFY(near(turn.area(), pi * r * r, 1e-9));
    }
}

void UtilTest::bulgeMathRoundTrips() {
    const QPointF p1{0.0, 0.0}, p2{10.0, 0.0};
    constexpr double bulge = 0.4;

    const auto a = arcOf(p1, p2, bulge);
    QVERIFY(a.has_value());
    QVERIFY(near(a->theta, 4.0 * std::atan(bulge)));
    QVERIFY(near(a->radius * std::abs(a->theta), Polyline{
                                                     Vertex{p1, bulge},
                                                     Vertex{p2}
    }
                                                     .perimeter(),
        1e-9));
    // Концы дуги лежат на ней самой.
    QVERIFY(near(a->pointAt(0.0).x(), p1.x(), 1e-9) && near(a->pointAt(0.0).y(), p1.y(), 1e-9));
    QVERIFY(near(a->pointAt(1.0).x(), p2.x(), 1e-9) && near(a->pointAt(1.0).y(), p2.y(), 1e-9));

    // Обратная задача: по центру и направлению получается тот же прогиб.
    QVERIFY(near(bulgeOf(p1, p2, a->center, a->dir()), bulge, 1e-9));

    QVERIFY(!arcOf(p1, p2, 0.0).has_value());   // прямая
    QVERIFY(!arcOf(p1, p1, bulge).has_value()); // вырожденная хорда
}

void UtilTest::transformKeepsShapeAndFlipsOnMirror() {
    Polyline poly = obround(10.0, 4.0);
    const double area = poly.area(), perimeter = poly.perimeter();

    rotate(poly, 37.0, {2.0, 3.0});
    QVERIFY(near(poly.area(), area, 1e-9));
    QVERIFY(near(poly.perimeter(), perimeter, 1e-9));
    QVERIFY(poly.isPositive()); // поворот ориентацию не трогает

    Polyline moved = rectangle(4.0, 2.0);
    translate(moved, {5.0, -7.0});
    QVERIFY(near(moved.boundingRect().center().x(), 5.0, 1e-9));
    QVERIFY(near(moved.boundingRect().center().y(), -7.0, 1e-9));

    // Зеркало сохраняет форму, но разворачивает обход дуг.
    Polyline mirrored = obround(10.0, 4.0);
    const double bulgeBefore = mirrored[1].bulge;
    transform(mirrored, QTransform::fromScale(-1.0, 1.0));
    QVERIFY(near(mirrored.area(), area, 1e-9));
    QVERIFY(near(mirrored.perimeter(), perimeter, 1e-9));
    QVERIFY(near(mirrored[1].bulge, -bulgeBefore, 1e-9));
    QVERIFY(!mirrored.isPositive());

    // Равномерный масштаб: площадь по квадрату коэффициента, периметр -- линейно.
    Polyline scaled = obround(10.0, 4.0);
    scaled.width = 0.5;
    transform(scaled, QTransform::fromScale(3.0, 3.0));
    QVERIFY(near(scaled.width, 1.5, 1e-12)); // линия толстеет вместе с чертежом
    QVERIFY(near(scaled.area(), area * 9.0, 1e-8));
    QVERIFY(near(scaled.perimeter(), perimeter * 3.0, 1e-9));
}

void UtilTest::similarityRejectsNonUniformScale() {
    QVERIFY(isSimilarity(QTransform{}));
    QVERIFY(isSimilarity(QTransform::fromScale(2.0, 2.0)));
    QVERIFY(isSimilarity(QTransform::fromScale(-1.0, 1.0))); // зеркало -- тоже подобие
    QVERIFY(isSimilarity(QTransform{}.rotate(30.0)));
    QVERIFY(isSimilarity(QTransform::fromTranslate(5.0, 5.0)));
    QVERIFY(!isSimilarity(QTransform::fromScale(2.0, 3.0))); // дуга стала бы эллипсом
    QVERIFY(!isSimilarity(QTransform{}.shear(0.5, 0.0)));

    QVERIFY(hasArcs(circle(4.0)));
    QVERIFY(!hasArcs(rectangle(4.0, 4.0)));
}

void UtilTest::closeAndReversedKeepArcs() {
    // Контур с повторённой замыкающей точкой -- ровно то, что приносят парсеры.
    Polyline poly{
        Vertex{0.0, 0.0},
        Vertex{10.0, 0.0},
        Vertex{10.0, 10.0, 1.0},
        Vertex{0.0, 0.0}
    };
    poly.close();
    QVERIFY(poly.isClosed());
    QCOMPARE(poly.size(), std::size_t(3));
    QVERIFY(near(poly[2].bulge, 1.0)); // прогиб замыкающего сегмента остался на месте

    const double area = poly.area();
    const Polyline back = poly.reversed();
    QVERIFY(near(back.area(), area, 1e-9));
    QVERIFY(back.isPositive() != poly.isPositive());
    QVERIFY(near(poly[2].bulge, 1.0)); // reversed() не трогает исходник
}

void UtilTest::fromPathRecognisesArcsOfEllipse() {
    constexpr double r = 6.0;
    QPainterPath path;
    path.addEllipse(QPointF{1.0, 2.0}, r, r);

    const Polylines contours = fromPath(path);
    QCOMPARE(contours.size(), std::size_t(1));
    const Polyline& c = contours.front();
    QVERIFY(c.isClosed());
    // Каждый кубик Qt опознан как дуга, а не раздроблен на отрезки.
    QCOMPARE(c.size(), std::size_t(4));
    QVERIFY(hasArcs(c));
    QVERIFY(near(c.area(), pi * r * r, 1e-3));
    QVERIFY(near(c.perimeter(), 2.0 * pi * r, 1e-3));

    QPainterPath rectPath;
    rectPath.addRect(QRectF{0.0, 0.0, 8.0, 3.0});
    const Polylines rectContours = fromPath(rectPath);
    QCOMPARE(rectContours.size(), std::size_t(1));
    QVERIFY(rectContours.front().isClosed());
    QCOMPARE(rectContours.front().size(), std::size_t(4));
    QVERIFY(near(rectContours.front().area(), 24.0, 1e-9));
}

// Допуск -- в единицах пути: сплюснутый эллипс дугами не становится, а
// настоящая окружность обязана, даже когда её кубики отходят дальше допуска.
void UtilTest::fromPathToleranceIsAbsolute() {
    auto contourOf = [](double rx, double ry) {
        QPainterPath path;
        path.addEllipse(QPointF{}, rx, ry);
        return fromPath(path).front();
    };
    const Polyline ellipse = contourOf(50.0, 50.2);
    for(const Vertex& v: ellipse) {
        const double level = std::hypot(v.x() / 50.0, v.y() / 50.2);
        QVERIFY(near(level, 1.0, 5e-4));
    }
    QVERIFY(!hasArcs(ellipse));
    QCOMPARE(contourOf(100.0, 100.0).size(), std::size_t(4));
}

// Замкнутость одного контура пути не переходит на следующий.
void UtilTest::fromPathKeepsOpenAfterClosed() {
    QPainterPath path;
    path.addRect(QRectF{0.0, 0.0, 8.0, 3.0});
    path.moveTo(20.0, 0.0);
    path.lineTo(30.0, 0.0);
    path.lineTo(30.0, 5.0);
    const Polylines contours = fromPath(path);
    QCOMPARE(contours.size(), std::size_t(2));
    QVERIFY(contours[0].isClosed());
    QVERIFY(!contours[1].isClosed());
}

void UtilTest::transformedPolygonKeepsOrientationCanon() {
    Polyline outer = rectangle(20.0, 20.0);
    Polyline hole = circle(8.0);
    hole.reverse(); // дырка -- по часовой стрелке
    const Polygon polygon{outer, {hole}};
    const double area = polygon.area();
    QVERIFY(near(area, 400.0 - pi * 16.0, 1e-6));

    const Polygon rotated = transformed(polygon, QTransform{}.rotate(23.0));
    QVERIFY(near(rotated.area(), area, 1e-6));

    // Зеркало меняет знак обхода у КАЖДОГО контура, и без восстановления канона
    // внешняя граница стала бы дыркой, а дырка -- телом.
    const Polygon mirrored = transformed(polygon, QTransform::fromScale(-1.0, 1.0));
    QVERIFY(near(mirrored.area(), area, 1e-6));
    QVERIFY(mirrored.outer().isPositive());
    QCOMPARE(mirrored.holes().size(), std::size_t(1));
    QVERIFY(!mirrored.holes().front().isPositive());

    const Polygons region = transformed(Polygons{polygon}, QTransform::fromScale(-1.0, 1.0));
    QVERIFY(near(region.area(), area, 1e-6));
}

// Дуги больше предела режутся, форма, замкнутость и ширина остаются прежними.
void UtilTest::splitArcsKeepsShape() {
    // Сектор-«пакман»: дуга в 270 градусов замыкает контур.
    Polyline pacman{{0.0, 10.0, bulgeOf(1.5 * pi)}, {10.0, 0.0}, {0.0, 0.0}};
    pacman.close();
    pacman.width = 0.5;
    const double area = pacman.signedArea(), length = pacman.perimeter();
    QVERIFY(near(area, 75.0 * pi, 1e-9));

    Polyline split = pacman;
    splitArcs(split, pi);
    QCOMPARE(split.size(), std::size_t{4}); // дуга -- двумя половинами
    QVERIFY(split.closed);
    QCOMPARE(split.width, 0.5);
    QVERIFY(near(split.signedArea(), area, 1e-9));
    QVERIFY(near(split.perimeter(), length, 1e-9));
    for(auto&& [from, to]: segments(split))
        if(const auto arc = arcOf(from, to, from.bulge)) QVERIFY(std::abs(arc->theta) <= pi + 1e-12);

    // Замыкающая дуга (на последней вершине) режется так же.
    Polyline tail{{10.0, 0.0}, {0.0, 0.0}, {0.0, 10.0, bulgeOf(1.5 * pi)}};
    tail.close();
    splitArcs(tail, pi);
    QCOMPARE(tail.size(), std::size_t{4});
    QVERIFY(near(tail.signedArea(), area, 1e-9));

    // Полуокружности предел pi не трогает, прогиб последней вершины открытой
    // линии ничего не значит.
    Polyline circled = circle(8.0);
    splitArcs(circled, pi + 1e-9);
    QCOMPARE(circled.size(), std::size_t{2});
    Polyline open{{0.0, 0.0, 1.0}, {4.0, 0.0, 5.0}};
    splitArcs(open, pi / 2 + 1e-9);
    QCOMPARE(open.size(), std::size_t{3});
    QVERIFY(!open.closed);
}

// Скруглённый прямоугольник, в каждый стык которого вставлен обрывок в
// нанометры -- так выглядит контур после точного разбиения. Лечение обязано
// вернуть ровно исходные восемь вершин, и дуги -- дугами, не хордами.
void UtilTest::healWeldsNoiseAndKeepsArcs() {
    const double k = std::tan(pi / 8.0);
    const Polyline clean{{2, 0}, {8, 0, k}, {10, 2}, {10, 6, k}, {8, 8}, {2, 8, k}, {0, 6}, {0, 2, k}};
    Polyline noisy;
    noisy.closed = true;
    for(std::size_t i{}; i < clean.size(); ++i) {
        const Vertex& v = clean[i];
        // Обрывок перед вершиной: то отрезок, то микродуга.
        noisy.emplace_back(QPointF{v.x() + 3e-6, v.y() - 2e-6}, i % 2 ? 0.3 : 0.0);
        noisy.push_back(v);
    }
    Polyline exact = clean;
    exact.closed = true;

    heal(noisy, {.keepStart = false});

    QCOMPARE(noisy.size(), clean.size());
    QCOMPARE(std::ranges::count_if(noisy, &Vertex::isArc), 4);
    QVERIFY(near(noisy.signedArea(), exact.signedArea(), 1e-4));
    QVERIFY(near(noisy.perimeter(), exact.perimeter(), 1e-4));
    for(auto&& [from, to]: segments(noisy))
        if(const auto arc = arcOf(from, to, from.bulge)) QVERIFY(near(arc->radius, 2.0, 1e-4));
}

// Дуга приходит нарезанной, и куски из разных построений сходятся центром
// лишь численно. У пологой дуги центр и вовсе гуляет на миллиметры от шума в
// конце на нанометр -- сшивка судит по самой линии.
void UtilTest::healJoinsPiecesOfOneArc() {
    auto pieces = [](double radius, double from, double sweep, int count, double noise) {
        Polyline out;
        for(int i{}; i <= count; ++i) {
            const double a = from + sweep * i / count;
            const double r = radius + (i % 2 ? noise : -noise);
            out.emplace_back(QPointF{r * std::cos(a), r * std::sin(a)}, bulgeOf(sweep / count));
        }
        return out;
    };

    Polyline arc = pieces(5.0, 0.3, 4.0, 7, 2e-8); // 229 градусов семью кусками
    heal(arc);
    QCOMPARE(arc.size(), std::size_t{2});
    QVERIFY(near(arc.front().bulge, bulgeOf(4.0), 1e-6));

    Polyline shallow = pieces(5000.0, 0.0, 0.004, 5, 2e-8); // хорда 20 мм, стрела 10 мкм
    heal(shallow);
    QCOMPARE(shallow.size(), std::size_t{2});
    QVERIFY(shallow.front().isArc());

    // Разные окружности не сшиваются, как бы плавно ни переходили.
    Polyline fillets{{0.0, 0.0, bulgeOf(pi / 2)}, {1.0, 1.0, bulgeOf(pi / 2)}, {3.0, 3.0}};
    heal(fillets);
    QCOMPARE(fillets.size(), std::size_t{3});

    // Окружность четырьмя кусками -- канон: две половины с прогибом ровно 1,
    // первая вершина на месте.
    Polyline ring = pieces(3.0, 0.5, 2.0 * pi, 4, 0.0);
    ring.pop_back();
    ring.closed = true;
    const QPointF start = ring.front();
    heal(ring);
    QCOMPARE(ring.size(), std::size_t{2});
    QCOMPARE(ring[0].bulge, 1.0);
    QCOMPARE(ring[1].bulge, 1.0);
    QCOMPARE(QPointF{ring[0]}, start);
    QVERIFY(near(distance(ring[0], ring[1]), 6.0, 1e-9));

    // Канон не пересчитывается вовсе.
    Polyline canon = circle(6.0, {1.0, 2.0});
    const Polyline before = canon;
    heal(canon);
    QVERIFY(std::ranges::equal(canon, before, [](const Vertex& a, const Vertex& b) {
        return QPointF{a} == QPointF{b} && a.bulge == b.bulge;
    }));
}

void UtilTest::healStraightensWithinTolerance() {
    // Точки в сотых микрона от прямой пропадают, дуга со стрелой 0.05 мкм
    // становится прямой.
    Polyline line{{0.0, 0.0}, {1.0, 2e-5}, {2.0, -1e-5}, {3.0, 0.0, 1e-7 / 2.0}, {5.0, 0.0}};
    heal(line);
    QCOMPARE(line.size(), std::size_t{2});
    QVERIFY(!line.front().isArc());

    // Стрела в микрон -- настоящая дуга.
    Polyline bow{{0.0, 0.0, 1e-3}, {2.0, 0.0}};
    heal(bow);
    QVERIFY(bow.front().isArc());

    // Первая вершина замкнутой -- врезка: остаётся, даже лёжа на прямой.
    Polyline square{{1.0, 0.0}, {2.0, 0.0}, {2.0, 2.0}, {0.0, 2.0}, {0.0, 0.0}};
    square.closed = true;
    Polyline pinned = square;
    heal(pinned);
    QCOMPARE(pinned.size(), std::size_t{5});
    QCOMPARE(QPointF{pinned.front()}, QPointF(1.0, 0.0));
    heal(square, {.keepStart = false});
    QCOMPARE(square.size(), std::size_t{4});

    // Шов объединения: точка в микронах от прямой при стороне в микроны.
    Polyline seam{{0.0, 0.0}, {4.0, 0.0}, {4.0, 3.0}, {2.0, 3.0}, {1.996, 3.003}, {0.0, 3.0}};
    seam.closed = true;
    Polyline kept = seam;
    heal(kept, {.keepStart = false});
    QCOMPARE(kept.size(), std::size_t{6});
    heal(seam, {.sliver = 1e-2, .keepStart = false});
    QCOMPARE(seam.size(), std::size_t{5});
    for(auto&& [from, to]: segments(seam)) QVERIFY(distance(from, to) > 1e-2);
}

// Ход туда и обратно -- след полосы тоньше допуска. У замкнутого контура он
// выбрасывается; контур, от которого не осталось площади, отдаётся пустым. В
// пути фрезы такой ход может быть задуман и остаётся.
void UtilTest::healDropsBackAndForth() {
    Polyline antenna{{0.0, 0.0}, {4.0, 0.0}, {4.0, 2.0}, {9.0, 2.0}, {4.0, 2.00003}, {4.0, 4.0}, {0.0, 4.0}};
    antenna.closed = true;
    heal(antenna);
    QCOMPARE(antenna.size(), std::size_t{4});
    QVERIFY(near(antenna.signedArea(), 16.0, 1e-3));

    // Линза нулевой ширины: по дуге туда, по ней же обратно.
    Polyline lens{{0.0, 0.0, 0.4}, {5.0, 0.0, -0.39999}};
    lens.closed = true;
    Polyline path = lens;
    heal(lens);
    QVERIFY(lens.empty());
    heal(path, {.spikes = false});
    QCOMPARE(path.size(), std::size_t{2});

    Polyline open{{0.0, 0.0}, {5.0, 0.0}, {0.0, 0.0}};
    heal(open);
    QCOMPARE(open.size(), std::size_t{3});
}

// Вершины не двигаются, а только пропадают, и отклонение не копится: дуга,
// нарезанная хордами мельче допуска, не съедается целиком.
void UtilTest::healDoesNotCreep() {
    constexpr double radius = 1.0;
    constexpr int count = 20000; // хорда 0.08 мкм
    Polyline chain;
    for(int i{}; i <= count; ++i) {
        const double a = pi / 2.0 * i / count;
        chain.emplace_back(QPointF{radius * std::cos(a), radius * std::sin(a)});
    }
    heal(chain);
    QVERIFY(chain.size() > 20 && chain.size() < 400);
    QCOMPARE(QPointF{chain.front()}, QPointF(1.0, 0.0));
    for(auto&& [from, to]: segments(chain)) {
        const QPointF mid = (QPointF{from} + QPointF{to}) / 2.0;
        QVERIFY(radius - std::hypot(mid.x(), mid.y()) < 2.0 * exitWeldTolerance);
    }
}

QTEST_APPLESS_MAIN(UtilTest)
#include "test_util.moc"
