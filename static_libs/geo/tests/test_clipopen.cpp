// Клиппинг путей регионом (Geo::clipOpen): стороны разреза, сохранение
// длины, дуги и замкнутый вход.
//
// Проверяются оба лица примитива: Difference и Intersection дополняют друг
// друга до исходного пути (суммарная длина сохраняется), а куски дуг
// остаются на своей опорной окружности -- резка не имеет права стягивать
// дугу в хорду.

#include "geo/boolean.h"
#include "geo/util.h"

#include <QTest>

#include <cmath>

using namespace Geo;

namespace {

Polyline rect(double x0, double y0, double x1, double y1) {
    Polyline poly{Vertex(x0, y0), Vertex(x1, y0), Vertex(x1, y1), Vertex(x0, y1)};
    poly.closed = true;
    return poly;
}

Polygons rectRegion(double x0, double y0, double x1, double y1) {
    return Polygons{Polylines{rect(x0, y0, x1, y1)}};
}

Polyline openSeg(QPointF a, QPointF b) {
    return Polyline{Vertex{a}, Vertex{b}};
}

double totalLength(const Polylines& polylines) {
    double sum{};
    for(const Polyline& p: polylines) sum += p.perimeter();
    return sum;
}

constexpr double lengthTolerance = 1e-9;

// Тот же ли это путь -- вершина в вершину, с прогибами и замкнутостью.
// Своё сравнение, потому что у Vertex операторного равенства нет.
bool samePath(const Polylines& actual, const Polylines& expected) {
    if(actual.size() != expected.size()) return false;
    for(std::size_t i{}; i < actual.size(); ++i) {
        const Polyline& a = actual[i];
        const Polyline& b = expected[i];
        if(a.size() != b.size() || a.closed != b.closed) return false;
        for(std::size_t j{}; j < a.size(); ++j)
            if(distance(a[j], b[j]) > lengthTolerance
                || std::abs(a[j].bulge - b[j].bulge) > lengthTolerance) return false;
    }
    return true;
}

} // namespace

class ClipOpenTest : public QObject {
    Q_OBJECT

private slots:
    void segmentThroughSquare();
    void segmentFullyInsideOrOutside();
    void emptyRegion();
    void endpointOnBoundary();
    void segmentAlongEdge();
    void tangentLineToDisc();
    void arcCrossingSquare();
    void closedRingCutByStrip();
    void closedRingUntouched();
    void closedRingInsideRegion();
    void splitKeepsOrder();
    void splitClosedRing();
    void splitThroughSamePoint();
    void splitShortRunJoinsNeighbour();
    void splitUntouched();
};

void ClipOpenTest::segmentThroughSquare() {
    const Polygons square = rectRegion(-10, -10, 10, 10);
    const Polylines path{openSeg({-20, 0}, {20, 0})};

    const Polylines outside = clipOpen(BooleanOp_::Difference, path, square);
    const Polylines inside = clipOpen(BooleanOp_::Intersection, path, square);

    QCOMPARE(outside.size(), 2u);
    QCOMPARE(inside.size(), 1u);
    QVERIFY(std::abs(totalLength(outside) - 20.0) < lengthTolerance);
    QVERIFY(std::abs(totalLength(inside) - 20.0) < lengthTolerance);
    // Difference и Intersection дополняют друг друга до исходного пути.
    QVERIFY(std::abs(totalLength(outside) + totalLength(inside) - 40.0) < lengthTolerance);
}

void ClipOpenTest::segmentFullyInsideOrOutside() {
    const Polygons square = rectRegion(-10, -10, 10, 10);

    const Polylines in{openSeg({-5, 0}, {5, 0})};
    QVERIFY(clipOpen(BooleanOp_::Difference, in, square).empty());
    QVERIFY(samePath(clipOpen(BooleanOp_::Intersection, in, square), in));

    const Polylines out{openSeg({-20, 15}, {20, 15})};
    QVERIFY(samePath(clipOpen(BooleanOp_::Difference, out, square), out));
    QVERIFY(clipOpen(BooleanOp_::Intersection, out, square).empty());
}

void ClipOpenTest::emptyRegion() {
    const Polylines path{openSeg({-1, -1}, {1, 1})};
    QVERIFY(samePath(clipOpen(BooleanOp_::Difference, path, Polygons{}), path));
    QVERIFY(clipOpen(BooleanOp_::Intersection, path, Polygons{}).empty());
}

void ClipOpenTest::endpointOnBoundary() {
    // Конец пути лежит ТОЧНО на границе: щепки у конца сливаются, путь
    // остаётся одним куском по свою сторону.
    const Polygons square = rectRegion(-10, -10, 10, 10);
    const Polylines path{openSeg({-20, 0}, {-10, 0})};

    const Polylines outside = clipOpen(BooleanOp_::Difference, path, square);
    QCOMPARE(outside.size(), 1u);
    QVERIFY(std::abs(totalLength(outside) - 10.0) < lengthTolerance);
    QVERIFY(clipOpen(BooleanOp_::Intersection, path, square).empty());
}

void ClipOpenTest::segmentAlongEdge() {
    // Путь ВДОЛЬ ребра региона: настоящих пересечений нет, середина лежит на
    // границе, а contains строг -- граница считается снаружи. Difference
    // такой путь оставляет, Intersection выбрасывает.
    const Polygons square = rectRegion(-10, -10, 10, 10);
    const Polylines path{openSeg({-5, 10}, {5, 10})};

    QVERIFY(samePath(clipOpen(BooleanOp_::Difference, path, square), path));
    QVERIFY(clipOpen(BooleanOp_::Intersection, path, square).empty());
}

void ClipOpenTest::tangentLineToDisc() {
    // Касательная к кругу: точка касания может дать разрез, но оба куска по
    // одну сторону -- и Difference обязан вернуть путь КАК ЕСТЬ, без лишней
    // вершины в точке касания.
    const Polygons disc{Polylines{circle(10.0)}}; // радиус 5
    const Polylines path{openSeg({-10, 5}, {10, 5})};

    QVERIFY(samePath(clipOpen(BooleanOp_::Difference, path, disc), path));
    QVERIFY(clipOpen(BooleanOp_::Intersection, path, disc).empty());
}

void ClipOpenTest::arcCrossingSquare() {
    // Полуокружность радиуса 10 через верх (0, 10), квадрат режет её на
    // подходе к макушке. Куски обязаны остаться на опорной окружности --
    // и вершинами, и прогибами.
    Polyline half{Vertex(10, 0, 1.0), Vertex(-10, 0)}; // ccw через (0, 10)
    const Polylines path{half};
    const Polygons square = rectRegion(-2, 8, 2, 12);

    const Polylines outside = clipOpen(BooleanOp_::Difference, path, square);
    const Polylines inside = clipOpen(BooleanOp_::Intersection, path, square);

    QCOMPARE(outside.size(), 2u);
    QCOMPARE(inside.size(), 1u);
    QVERIFY(std::abs(totalLength(outside) + totalLength(inside) - pi * 10.0) < 1e-6);

    auto onCircle = [](const Polylines& pieces) {
        for(const Polyline& piece: pieces) {
            for(const Vertex& v: piece)
                if(std::abs(std::hypot(v.x(), v.y()) - 10.0) > 1e-9) return false;
            for(std::size_t i{}; i + 1 < piece.size(); ++i) {
                if(!piece[i].isArc()) return false; // хорда вместо дуги -- потеря
                const auto arc = arcOf(piece[i], piece[i + 1], piece[i].bulge);
                if(!arc) return false;
                if(std::hypot(arc->center.x(), arc->center.y()) > 1e-9) return false;
                if(std::abs(arc->radius - 10.0) > 1e-9) return false;
            }
        }
        return true;
    };
    QVERIFY(onCircle(outside));
    QVERIFY(onCircle(inside));
}

void ClipOpenTest::closedRingCutByStrip() {
    // Кольцо, разрезанное вертикальной полосой: по куску слева и справа,
    // ОТКРЫТЫХ. Шов кольца лежит внутри одного из кусков -- если бы склейка
    // через стартовую вершину не работала, кусков было бы три.
    const Polylines ring{circle(20.0)}; // радиус 10
    const Polygons strip = rectRegion(-2, -20, 2, 20);

    const Polylines outside = clipOpen(BooleanOp_::Difference, ring, strip);
    const Polylines inside = clipOpen(BooleanOp_::Intersection, ring, strip);

    QCOMPARE(outside.size(), 2u);
    QCOMPARE(inside.size(), 2u);
    for(const Polyline& piece: outside) QVERIFY(!piece.closed);
    for(const Polyline& piece: inside) QVERIFY(!piece.closed);
    QVERIFY(std::abs(totalLength(outside) + totalLength(inside) - 2.0 * pi * 10.0) < 1e-6);
}

void ClipOpenTest::closedRingUntouched() {
    const Polylines ring{circle(20.0)};
    const Polygons far = rectRegion(30, 30, 40, 40);

    const Polylines outside = clipOpen(BooleanOp_::Difference, ring, far);
    QVERIFY(samePath(outside, ring));
    QVERIFY(outside.front().closed);
    QVERIFY(clipOpen(BooleanOp_::Intersection, ring, far).empty());
}

void ClipOpenTest::closedRingInsideRegion() {
    const Polylines ring{circle(20.0)};
    const Polygons big = rectRegion(-20, -20, 20, 20);

    QVERIFY(clipOpen(BooleanOp_::Difference, ring, big).empty());
    const Polylines inside = clipOpen(BooleanOp_::Intersection, ring, big);
    QVERIFY(samePath(inside, ring));
    QVERIFY(inside.front().closed);
}

namespace {

// Куски -- это сам путь: встык, стороны чередуются, длина сохранена.
void verifyPieces(const std::vector<PathPiece>& pieces, const Polyline& path) {
    double length{};
    for(std::size_t i{}; i < pieces.size(); ++i) {
        length += pieces[i].path.perimeter();
        if(i + 1 == pieces.size()) break;
        QVERIFY(distance(pieces[i].path.back(), pieces[i + 1].path.front()) < lengthTolerance);
        QVERIFY(pieces[i].inside != pieces[i + 1].inside);
    }
    QVERIFY(std::abs(length - path.perimeter()) < 1e-6);
    if(path.closed && pieces.size() > 1)
        QVERIFY(distance(pieces.back().path.back(), pieces.front().path.front()) < lengthTolerance);
}

} // namespace

void ClipOpenTest::splitKeepsOrder() {
    const Polyline path = openSeg({-20, 0}, {20, 0});
    const auto pieces = splitByRegion(path, rectRegion(-10, -10, 10, 10));
    QCOMPARE(pieces.size(), 3u);
    QVERIFY(!pieces[0].inside && pieces[1].inside && !pieces[2].inside);
    QVERIFY(distance(pieces[0].path.front(), {-20, 0}) < lengthTolerance);
    verifyPieces(pieces, path);
}

void ClipOpenTest::splitClosedRing() {
    // Шов кольца внутри региона: кусок через шов не должен распасться.
    const Polyline ring = circle(20.0);
    const QPointF seam = ring.front();
    const auto pieces = splitByRegion(ring, Polygons{Polylines{circle(4.0, seam)}});
    QCOMPARE(pieces.size(), 2u);
    QVERIFY(pieces[0].inside != pieces[1].inside);
    verifyPieces(pieces, ring);
}

void ClipOpenTest::splitThroughSamePoint() {
    // «Восьмёрка»: путь дважды проходит через центр, и граница региона -- тоже
    // через него. По совпадению концов такие куски не упорядочить.
    const Polyline path{Vertex(-10, -10), Vertex(10, 10), Vertex(10, -10), Vertex(-10, 10)};
    const auto pieces = splitByRegion(path, rectRegion(0, -20, 20, 20));
    QCOMPARE(pieces.size(), 3u);
    QVERIFY(!pieces[0].inside && pieces[1].inside && !pieces[2].inside);
    verifyPieces(pieces, path);
}

void ClipOpenTest::splitShortRunJoinsNeighbour() {
    // Заход в регион короче допуска: отдельным куском не становится, но и
    // дыры в пути не оставляет.
    const double w = exitWeldTolerance / 4;
    const Polyline path{Vertex(-10, 0), Vertex(0, 0), Vertex(0, w), Vertex(-10, w)};
    const auto pieces = splitByRegion(path, rectRegion(-w, -10, 10, 10));
    QCOMPARE(pieces.size(), 1u);
    verifyPieces(pieces, path);
}

void ClipOpenTest::splitUntouched() {
    const Polyline ring = circle(20.0);
    const auto outside = splitByRegion(ring, rectRegion(30, 30, 40, 40));
    QCOMPARE(outside.size(), 1u);
    QVERIFY(!outside.front().inside);
    QVERIFY(samePath({outside.front().path}, {ring}));

    const auto inside = splitByRegion(ring, rectRegion(-20, -20, 20, 20));
    QCOMPARE(inside.size(), 1u);
    QVERIFY(inside.front().inside);
    QVERIFY(samePath({inside.front().path}, {ring}));

    QCOMPARE(splitByRegion(ring, {}).size(), 1u);
    QVERIFY(splitByRegion({}, rectRegion(-1, -1, 1, 1)).empty());
}

QTEST_APPLESS_MAIN(ClipOpenTest)
#include "test_clipopen.moc"
