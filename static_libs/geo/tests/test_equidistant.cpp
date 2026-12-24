// Офсет эквидистантой против офсета капсулами.
//
// Проверка ДИФФЕРЕНЦИАЛЬНАЯ: у обеих схем один и тот же ответ, и мерить его
// в отрыве от старой реализации незачем -- та уже покрыта test_inflate. Здесь
// важно ровно одно: там, где эквидистанта берётся считать, она обязана дать
// то же, что и капсулы.
//
// Площадь меряется РАСТРОМ, как и в test_inflate: сумма площадей контуров не
// заметила бы ни перепутанной дырки, ни потерянного куска, а растр видит то
// же, что и экран.

#include "geo/boolean.h"
#include "geo/equidistant.h"
#include "geo/util.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QScopeGuard>
#include <QTest>

#include <cmath>
#include <numbers>
#include <random>
#include <span>
#include <vector>

using namespace Qt::StringLiterals;

using namespace Geo;

namespace {

constexpr int pixelsPerUnit = 10;
constexpr int rasterSize = 400; // окно [-20, 20] по обеим осям

// Допуск: обе схемы округляют по-своему, и на краю пикселя расходятся. Как и
// в test_inflate, погрешность идёт по периметру.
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

// Ключ проверки: если эквидистанта взялась, её ответ обязан совпасть с
// капсульным. Отказ (nullopt) -- законный исход, он не провал.
bool sameAsCapsules(const Polygons& base, double delta, bool* taken = nullptr) {
    const std::optional<Polygons> fast = Equidistant::offset(base, delta);
    if(taken) *taken = fast.has_value();
    if(!fast) return true;
    return std::abs(rasterArea(*fast) - rasterArea(Inflate(base, delta))) < areaTolerance;
}

} // namespace

class EquidistantTest : public QObject {
    Q_OBJECT

private slots:
    void squareGrowsLikeCapsules();
    void squareShrinksLikeCapsules();
    void discMatchesBothWays();
    void holeMatchesBothWays();
    void smoothJointTakesArcPoint();
    void concaveCornerIsTrimmed();
    void vanishingHoleDisappears();
    void islandInsideHoleSurvives();
    void methodIsSwitchable();
    void pinchedNeckIsRefused();
    void randomRoundedShapesMatch();
};

// Скруглённый угол -- дуга, и прилегающий отрезок обязан начинаться РОВНО в
// её конце, а не в своей собственной, независимо посчитанной точке. Проверяем
// это прямо по контуру: соседние вершины -- одна и та же точка по построению,
// поэтому смотрим, что стык не оставил после себя микросегмента.
void EquidistantTest::smoothJointTakesArcPoint() {
    const Polygons base{Polylines{rectangle(-8, -5, 8, 5, true)}};
    // Раздутый прямоугольник -- четыре дуги и четыре отрезка, все стыки
    // гладкие. Второй офсет идёт уже по нему, и вот там гладкие стыки и
    // проверяются: дуга переходит в отрезок по касательной.
    const std::optional<Polygons> once = Equidistant::offset(base, +4.0);
    QVERIFY(once.has_value());
    const std::optional<Polygons> twice = Equidistant::offset(*once, +2.0);
    QVERIFY(twice.has_value());

    const Polylines contours = twice->contours();
    QCOMPARE(contours.size(), 1u);

    // Ни одного вырожденного сегмента: микросегмент на стыке -- это и есть
    // след разошедшихся точек.
    for(const auto& [from, to]: segments(contours.front()))
        QVERIFY2(segmentLength(from, to) > exitWeldTolerance,
            qPrintable(QString::number(segmentLength(from, to), 'g', 17)));

    // И форма та же, что у капсул.
    QVERIFY(std::abs(rasterArea(*twice) - rasterArea(Inflate(*once, +2.0))) < areaTolerance);
}

void EquidistantTest::squareGrowsLikeCapsules() {
    const Polygons base{Polylines{rectangle(-10, -10, 10, 10, true)}};
    bool taken{};
    QVERIFY(sameAsCapsules(base, +4.0, &taken));
    QVERIFY(taken); // выпуклый квадрат схема обязана взять
}

void EquidistantTest::squareShrinksLikeCapsules() {
    const Polygons base{Polylines{rectangle(-10, -10, 10, 10, true)}};
    bool taken{};
    QVERIFY(sameAsCapsules(base, -4.0, &taken));
    QVERIFY(taken);
}

void EquidistantTest::discMatchesBothWays() {
    const Polygons base{Polylines{circle(12.0)}};
    bool grow{}, shrink{};
    QVERIFY(sameAsCapsules(base, +5.0, &grow));
    QVERIFY(sameAsCapsules(base, -5.0, &shrink));
    QVERIFY(grow);
    QVERIFY(shrink);
}

void EquidistantTest::holeMatchesBothWays() {
    const Polygons base{
        Polylines{
                  rectangle(-12, -12, 12, 12, true),
                  rectangle(-4, -4, 4, 4, false)}
    };
    QVERIFY(sameAsCapsules(base, +2.0));
    QVERIFY(sameAsCapsules(base, -2.0));
}

// Вогнутый угол снимается ПОДРЕЗКОЙ соседей, а не дугой: разводить там нечего,
// соседи и так лезут друг на друга. L-образная фигура -- простейший такой
// случай, и раздутая она обязана совпасть с капсульной.
void EquidistantTest::concaveCornerIsTrimmed() {
    Polyline lShape{
        Vertex(-10, -10), Vertex(2, -10), Vertex(2, 0), Vertex(10, 0),
        Vertex(10, 10), Vertex(-10, 10)};
    lShape.closed = true;
    if(lShape.signedArea() < 0) lShape.reverse();

    const Polygons base{Polylines{lShape}};
    bool taken{};
    QVERIFY(sameAsCapsules(base, +3.0, &taken));
    QVERIFY(taken); // локальный вогнутый угол -- работа именно для подрезки
}

// Дырка тоньше офсета исчезает целиком, и это не отказ, а ответ.
void EquidistantTest::vanishingHoleDisappears() {
    const Polygons base{
        Polylines{
                  rectangle(-12, -12, 12, 12, true),
                  circle(2.0)}
    };
    const std::optional<Polygons> grown = Equidistant::offset(base, +6.0);
    QVERIFY(grown.has_value());
    // Раздутие тела дырку сжимает: радиус 1 против офсета 3 -- дырки нет.
    QCOMPARE(grown->all().size(), 1u);
    QCOMPARE(grown->all().front().holes().size(), 0u);
    QVERIFY(std::abs(rasterArea(*grown) - rasterArea(Inflate(base, +6.0))) < areaTolerance);
}

// Остров внутри дырки -- отдельное тело, и дырка кольца его вычитать не вправе.
// Собранный одним плоским списком контуров, он молча пропадал.
void EquidistantTest::islandInsideHoleSurvives() {
    auto withIsland = [](const Polyline& island) {
        const std::vector<Polygon> bodies{
            Polygon{rectangle(-12, -12, 12, 12, true), {rectangle(-6, -6, 6, 6, false)}},
            Polygon{island}
        };
        return Polygons{std::span<const Polygon>{bodies}};
    };
    const Polygons base = withIsland(rectangle(-2, -2, 2, 2, true));
    QCOMPARE(base.all().size(), 2u);

    for(const double delta: {+0.1, -0.1, +2.0, -2.0}) {
        const std::optional<Polygons> moved = Equidistant::offset(base, delta);
        QVERIFY(moved.has_value());
        QCOMPARE(moved->all().size(), 2u);
        QVERIFY(sameAsCapsules(base, delta));
    }

    // Остров дорос до кольца: дырка закрыта, тело одно.
    const std::optional<Polygons> merged = Equidistant::offset(base, +6.0);
    QVERIFY(merged.has_value());
    QCOMPARE(merged->all().size(), 1u);
    QVERIFY(sameAsCapsules(base, +6.0));

    // Остров мельче офсета исчезает, кольцо остаётся.
    const Polygons speck = withIsland(circle(2.0));
    const std::optional<Polygons> shrunk = Equidistant::offset(speck, -4.0);
    QVERIFY(shrunk.has_value());
    QCOMPARE(shrunk->all().size(), 1u);
    QVERIFY(sameAsCapsules(speck, -4.0));
}

// Переключатель: по умолчанию капсулы; с эквидистантой Inflate даёт тот же
// ответ и там, где она отказывается считать.
void EquidistantTest::methodIsSwitchable() {
    QCOMPARE(offsetMethod(), OffsetMethod::Capsules);

    const Polygons ring{
        Polylines{
                  rectangle(-12, -12, 12, 12, true),
                  rectangle(-4, -4, 4, 4, false)}
    };
    const Polygons plane = ring.all().front().complement(); // без внешней границы -- отказ
    QVERIFY(!Equidistant::offset(plane, +1.0).has_value());

    const double grown = rasterArea(Inflate(ring, +2.0));
    const std::vector<double> deltas{-1.0, -20.0};
    const std::vector<Polygons> series = InflateSeries(ring, deltas);
    const Polygons planeGrown = Inflate(plane, +1.0);

    setOffsetMethod(OffsetMethod::Equidistant);
    const auto restore = qScopeGuard([] { setOffsetMethod(OffsetMethod::Capsules); });
    QVERIFY(std::abs(rasterArea(Inflate(ring, +2.0)) - grown) < areaTolerance);
    const std::vector<Polygons> fast = InflateSeries(ring, deltas);
    for(std::size_t i{}; i < deltas.size(); ++i)
        QVERIFY(std::abs(rasterArea(fast[i]) - rasterArea(series[i])) < areaTolerance);
    QCOMPARE((ring & Inflate(plane, +1.0)).all().size(), (ring & planeGrown).all().size());
}

// Перешеек, схлопывающийся целиком, схема разбирать не умеет и обязана честно
// отказаться -- а не отдать вывернутую наизнанку ерунду.
void EquidistantTest::pinchedNeckIsRefused() {
    // Гантель: два квадрата, соединённых узкой перемычкой. Сжатие толще
    // перемычки рвёт фигуру надвое -- это уже не локальный угол.
    Polyline dumbbell{
        Vertex(-10, -6), Vertex(-4, -6), Vertex(-4, -1), Vertex(4, -1),
        Vertex(4, -6), Vertex(10, -6), Vertex(10, 6), Vertex(4, 6),
        Vertex(4, 1), Vertex(-4, 1), Vertex(-4, 6), Vertex(-10, 6)};
    dumbbell.closed = true;
    if(dumbbell.signedArea() < 0) dumbbell.reverse();

    const Polygons base{Polylines{dumbbell}};
    // Перемычка шириной 2 -- сжатие на 3 (то есть на 1.5 с каждой стороны)
    // её съедает.
    QVERIFY(!Equidistant::offset(base, -3.0).has_value());
    // Но отказ обязан быть ЧЕСТНЫМ: обёртка с падением на капсулы всё равно
    // считает, и считает верно.
    const Equidistant::Result res = Equidistant::offsetOrFallback(base, -3.0);
    QVERIFY(!res.viaEquidistant);
    QVERIFY(std::abs(rasterArea(res.region) - rasterArea(Inflate(base, -3.0))) < areaTolerance);
}

// Главная проверка: случайные скруглённые фигуры, по которым офсет гоняется
// цепочкой -- как в кармане. Всё, что схема взяла, обязано совпасть.
void EquidistantTest::randomRoundedShapesMatch() {
    std::mt19937 rng(20260819);
    std::uniform_real_distribution<double> pos(-7.0, 7.0);
    std::uniform_real_distribution<double> rad(1.0, 3.0);

    int taken{}, refused{};
    for(int trial = 0; trial < 12; ++trial) {
        Polylines blobs;
        for(int i = 0; i < 3; ++i)
            blobs.push_back(circle(2 * rad(rng), QPointF(pos(rng), pos(rng))));
        Polygons region{blobs};
        if(region.empty()) continue;

        // Цепочка офсетов по результату -- ровно сценарий витков кармана.
        for(int step = 0; step < 4; ++step) {
            const std::optional<Polygons> fast = Equidistant::offset(region, +1.0);
            const Polygons slow = Inflate(region, +1.0);
            if(!fast) {
                ++refused;
                region = slow;
                continue;
            }
            ++taken;
            const double diff = std::abs(rasterArea(*fast) - rasterArea(slow));
            QVERIFY2(diff < areaTolerance,
                qPrintable(u"попытка %1 шаг %2: расхождение %3"_s.arg(trial).arg(step).arg(diff)));
            region = *fast;
        }
    }
    // Схема обязана хоть что-то брать, иначе тест ничего не проверяет.
    QVERIFY2(taken > 0, qPrintable(u"взято %1, отказов %2"_s.arg(taken).arg(refused)));
    qInfo("взято %d, отказов %d", taken, refused);
}

QTEST_MAIN(EquidistantTest)

#include "test_equidistant.moc"
