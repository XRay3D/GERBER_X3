// Путь как линия: разрез, одна сторона обхода, подвод к контуру.

#include "geo/boolean.h"
#include "geo/path.h"
#include "geo/util.h"

#include <QTest>

#include <cmath>
#include <numeric>

using namespace Geo;

namespace {
bool near(double a, double b, double tolerance = 1e-6) { return std::abs(a - b) <= tolerance; }

Polyline line(std::initializer_list<Vertex> points) { return Polyline{points}; }

double total(const Polylines& paths) {
    return std::accumulate(paths.begin(), paths.end(), 0.0,
        [](double sum, const Polyline& path) { return sum + path.perimeter(); });
}

// Обход линий кругом на расстоянии distance.
Polylines around(const Polylines& lines, double distance) { return Inflate(lines, distance * 2.0).contours(); }
} // namespace

class PathTest : public QObject {
    Q_OBJECT

private slots:
    void splitKeepsArcs();
    void openedStartsAtPoint();
    void enclosesLikeRegion();
    void enclosesOnChord();
    void sideOfStraightLine();
    void sideOfArc();
    void sideOfCorner();
    void sideOfNearlyClosedLine();
    void sideOfNarrowSlot();
    void sideOfSeveralLines();
    void leadsTouchTangentially_data();
    void leadsTouchTangentially();
    void leadsNeedRoom();
};

void PathTest::splitKeepsArcs() {
    const Polyline path = line({{0, 0, 1.0}, {4, 0}, {10, 0}});
    const double length = path.perimeter();
    for(const double at: {1.0, pi * 2.0, 8.0}) {
        const auto [head, tail] = splitAt(path, at);
        QVERIFY(near(head.perimeter(), at) && near(tail.perimeter(), length - at));
        QVERIFY(distance(head.back(), tail.front()) < 1e-12);
    }
    QVERIFY(splitAt(path, length + 1.0).second.empty());
    QVERIFY(splitAt(path, 0.0).first.empty());
}

// Та же точка внутри и по точному региону: дуги обеих кривизн, большая дуга,
// отверстие, вырез.
void PathTest::enclosesLikeRegion() {
    Polyline outer = line({{0, 0}, {10, 0, 0.7}, {10, 8, -0.5}, {6, 8, 1.6}, {3, 8}, {0, 8, -0.3}});
    outer.closed = true;
    const Polygons region = Polygons{Polylines{outer}} - Polygons{Polylines{circle(3.0, {5, 4})}};
    const Polylines contours = region.contours();
    int inside{};
    for(double x = -5.03; x < 16.0; x += 0.211)
        for(double y = -5.07; y < 16.0; y += 0.197) {
            const bool expected = region.contains({x, y});
            inside += expected;
            QCOMPARE(encloses(contours, {x, y}), expected);
        }
    QVERIFY(inside > 500);
}

// Точка ровно на хорде: у окружности из двух половин это весь диаметр, и у
// концентрической окружности на нём лежат вершины.
void PathTest::enclosesOnChord() {
    for(int angle{}; angle < 360; angle += 7) {
        const double a = angle * pi / 180.0;
        const QPointF center{45.1, 25.3}, dir{std::cos(a), std::sin(a)};
        Polyline round = line({{center.x() - 5 * dir.x(), center.y() - 5 * dir.y(), 1.0}, {center.x() + 5 * dir.x(), center.y() + 5 * dir.y(), 1.0}});
        for(const bool reversed: {false, true}) {
            round.closed = true;
            if(reversed) round.reverse();
            for(double r = -4.9; r < 4.95; r += 0.1) QVERIFY(encloses({round}, center + dir * r));
            QVERIFY(!encloses({round}, center + dir * 5.1) && !encloses({round}, center - dir * 5.1));
        }
    }
}

void PathTest::openedStartsAtPoint() {
    const Polyline contour = rectangle(10.0, 4.0);
    const Polyline open = openedAt(contour, 5.0);
    QVERIFY(!open.closed);
    QVERIFY(near(open.perimeter(), contour.perimeter()));
    QVERIFY(distance(open.front(), open.back()) < 1e-12);
    QVERIFY(near(closestPoint(contour, open.front()).distance, 0.0));
    const Polyline round = openedAt(circle(6.0), 2.0);
    QVERIFY(near(round.perimeter(), 6.0 * pi));
}

void PathTest::sideOfStraightLine() {
    const Polylines lines{line({{0, 0}, {10, 0}})};
    const Polylines contours = around(lines, 1.0);
    const Polylines left = oneSide(contours, lines, true), right = oneSide(contours, lines, false);
    QCOMPARE(left.size(), std::size_t(1));
    QCOMPARE(right.size(), std::size_t(1));
    QVERIFY(near(left[0].perimeter(), 10.0) && near(right[0].perimeter(), 10.0));
    QVERIFY(near(left[0].front().y(), 1.0) && near(left[0].back().y(), 1.0));
    QVERIFY(near(right[0].front().y(), -1.0));
    // Обход -- как у контура: линия слева по ходу с обеих сторон.
    QVERIFY(near(left[0].front().x(), 10.0) && near(right[0].front().x(), 0.0));
    // Развёрнутая линия меняет стороны местами.
    const Polylines back{lines[0].reversed()};
    QVERIFY(near(oneSide(contours, back, true)[0].front().y(), -1.0));
}

void PathTest::sideOfArc() {
    // Полуокружность радиусом 5 против часовой: центр слева.
    const Polylines lines{line({{5, 0, 1.0}, {-5, 0}})};
    const Polylines contours = around(lines, 1.0);
    QVERIFY(near(total(oneSide(contours, lines, true)), pi * 4.0));
    QVERIFY(near(total(oneSide(contours, lines, false)), pi * 6.0));
}

void PathTest::sideOfCorner() {
    const Polylines lines{line({{0, 0}, {10, 0}, {10, 10}})}; // поворот налево
    const Polylines contours = around(lines, 1.0);
    const Polylines left = oneSide(contours, lines, true), right = oneSide(contours, lines, false);
    QCOMPARE(left.size(), std::size_t(1));
    QCOMPARE(right.size(), std::size_t(1));
    QVERIFY(near(left[0].perimeter(), 18.0));               // внутри угол острый
    QVERIFY(near(right[0].perimeter(), 20.0 + pi / 2.0)); // снаружи скруглён
}

void PathTest::sideOfNearlyClosedLine() {
    // Рамка с щелью 0.5 мм: обход шире щели, и внутренняя сторона -- отдельная
    // дырка, а не кусок того же контура.
    const Polylines lines{line({{0.5, 0}, {10, 0}, {10, 10}, {0, 10}, {0, 0}})};
    const Polylines contours = around(lines, 1.0);
    const Polylines left = oneSide(contours, lines, true), right = oneSide(contours, lines, false);
    QVERIFY(!left.empty() && !right.empty());
    for(const Polyline& path: left)
        for(const Vertex& v: path) QVERIFY(0.0 < v.x() && v.x() < 10.0 && 0.0 < v.y() && v.y() < 10.0);
    for(const Polyline& path: right)
        QVERIFY(path.boundingRect().width() > 9.0 || path.boundingRect().height() > 9.0);
}

void PathTest::sideOfNarrowSlot() {
    // «U» уже фрезы: внутрь ей не войти, остаётся только наружная сторона.
    const Polylines lines{line({{0, 0}, {10, 0}, {10, 1}, {0, 1}})};
    const Polylines contours = around(lines, 1.0);
    QVERIFY(near(total(oneSide(contours, lines, true)), 0.0, 0.5));
    QVERIFY(total(oneSide(contours, lines, false)) > 20.0);
}

void PathTest::sideOfSeveralLines() {
    const Polylines lines{line({{0, 0}, {10, 0}}), line({{0, 5}, {10, 5}}), line({{0, 20}, {0, 30}})};
    const Polylines contours = around(lines, 1.0);
    QCOMPARE(oneSide(contours, lines, true).size(), std::size_t(3));
    QVERIFY(near(total(oneSide(contours, lines, true)), 30.0));
}

void PathTest::leadsTouchTangentially_data() {
    QTest::addColumn<bool>("round");
    QTest::addColumn<bool>("left");
    for(const bool round: {false, true})
        for(const bool left: {false, true})
            QTest::addRow("%s %s", round ? "round" : "rect", left ? "left" : "right") << round << left;
}

void PathTest::leadsTouchTangentially() {
    QFETCH(const bool, round);
    QFETCH(const bool, left);
    constexpr double gap = 0.1, radius = 0.5;
    const Polyline contour = round ? circle(10.0) : rectangle(20.0, 10.0);
    const LeadPath result = withLeads(contour, 6.0, gap, radius, left);
    QVERIFY(!!result);
    const Polyline& path = result.path;
    QVERIFY(!path.closed);
    // Подвод, круг, перекрытие длиной в подвод и отвод.
    QVERIFY(near(path.perimeter(), contour.perimeter() + result.lead * 3.0));

    // Концы отстоят на gap и лежат со свободной стороны; контур против часовой,
    // значит слева -- внутри.
    for(const QPointF end: {QPointF{path.front()}, QPointF{path.back()}}) {
        QVERIFY(near(closestPoint(contour, end).distance, gap, 1e-9));
        QCOMPARE(Polygon{contour}.contains(end), left);
    }
    // Без излома в точке касания.
    const std::size_t n = path.size();
    const auto smooth = [](QPointF a, QPointF b) { return near(QPointF::dotProduct(a, b), 1.0, 1e-9); };
    QVERIFY(smooth(tangentAt(path[0], path[1], 1.0), tangentAt(path[1], path[2], 0.0)));
    QVERIFY(smooth(tangentAt(path[n - 3], path[n - 2], 1.0), tangentAt(path[n - 2], path[n - 1], 0.0)));
}

void PathTest::leadsNeedRoom() {
    QVERIFY(!withLeads(rectangle(10.0, 10.0), 5.0, 1.0, 0.5, true)); // радиус меньше отхода
    QVERIFY(!withLeads(circle(0.1), 0.0, 0.1, 0.5, true));           // контур короче подводов
    QVERIFY(!withLeads(line({{0, 0}, {10, 0}}), 5.0, 0.1, 0.5, true));
}

QTEST_MAIN(PathTest)

#include "test_path.moc"
