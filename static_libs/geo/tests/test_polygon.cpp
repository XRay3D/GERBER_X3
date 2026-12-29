// Точный домен: полигон с отверстиями, регион и булевы над ним. Отдельное
// внимание -- инверсии: она единственная из булевых уводит регион в
// неограниченный, и почти всё остальное ведёт себя на нём иначе.

#include "geo/boolean.h"
#include "geo/geo_json.h"
#include "geo/parallel.h"
#include "geo/polygon.h"
#include "geo/util.h"

#include <QPainterPath>
#include <QTest>
#include <QTransform>

#include <cmath>
#include <numbers>

// Round-trip через JSON-адаптеры Geo (Serial::Adapter + simdjson): пишем и
// читаем обратно тем же кодом, которым проект сохраняет геометрию. Тесты ниже
// проверяют, что переживает эта дорога -- Dxf-вид с прогибами наружу и точный
// домен обратно.
template <typename T>
static T serialRoundTrip(const T& source) {
    simdjson::builder::string_builder sb;
    Serial::Adapter<T>::write(sb, source);
    std::string_view json;
    if(sb.view().get(json)) return {};
    simdjson::padded_string padded{json};
    simdjson::ondemand::parser parser;
    simdjson::ondemand::document doc;
    if(parser.iterate(padded).get(doc)) return {};
    simdjson::ondemand::value value;
    if(doc.get_value().get(value)) return {};
    T restored;
    Serial::Adapter<T>::read(value, restored);
    return restored;
}

using namespace Geo;

namespace {

bool near(double a, double b, double tolerance = 1e-6) { return std::abs(a - b) <= tolerance; }

// Квадрат со стороной `side` с центром в начале координат.
Polygons square(double side) { return Polygons{Polylines{rectangle(side, side)}}; }

// Квадрат 20x20 с круглым отверстием диаметра 8 посередине.
Polygon squareWithHole() {
    Polyline hole = circle(8.0);
    hole.reverse(); // дырка -- навстречу телу
    return Polygon{rectangle(20.0, 20.0), {hole}};
}
} // namespace

class PolygonTest : public QObject {
    Q_OBJECT

private slots:
    void finelySegmentedContourSurvives();
    void polygonWithHoleMeasuresBodyOnly();
    void boundingRectFollowsArcNotSupportingCircle();
    void invertNegatesMembership();
    void doubleInvertIsIdentity();
    void invertOfBodyWithHoleGivesBodyPerHole();
    void intersectionWithInvertedIsDifference();
    void unboundedRegionHasNoDrawableOuter();
    void polygonFlagReversesContoursAndMembership();
    void flaggedPolygonSubtractsWhenRegionIsBuilt();
    void polygonFlagSurvivesSerializationAndTransform();
    void regionWithIslandInHoleSurvivesSerialization();
    void denseRegionWithArcIslandsSurvivesSerialization();
    void smallHolesSurviveSerialization();
    void selfTouchingHoleSurvivesSerialization();
    void roundedCuspHoleSurvivesSerialization();
    void selfTouchingOuterSurvivesSerialization();
    void tangentHoleSurvivesRounding();
    void halvedCircleOnEdgeSurvives();
    void spanConstructorKeepsBodyNestedInsideHole();
    void translationPreservesAreaOfComplexArcBoundary();
    void translationKeepsEveryPart();
    void unitedKeepsNestingAndMatchesSpan();
    void unitedInsideWorkerMatchesOutside();
    void emptyRegionTakesTemporaryWhole();
    void groupsMatchWholePartition();
    void subtractOfHugeBodyMatches();
    void scatteredRegionSupportsEveryOperation();
};

namespace {

std::vector<const Polygons*> pointersTo(const std::vector<Polygons>& regions) {
    std::vector<const Polygons*> all;
    for(const Polygons& region: regions) all.push_back(&region);
    return all;
}

// То же тело точка в точку: симметрическая разность пуста, и частей поровну.
bool sameRegion(const Polygons& a, const Polygons& b) {
    std::size_t holesA{}, holesB{};
    for(const Polygon& p: a) holesA += p.holes().size();
    for(const Polygon& p: b) holesB += p.holes().size();
    return a.size() == b.size() && holesA == holesB && near((a ^ b).area(), 0.0, 1e-9);
}

} // namespace

// Слой платы в миниатюре: дорожки внахлёст, кольца с островами, касание
// сторонами и одиночки -- прибавить, вычесть, снова прибавить. Счёт по группам
// обязан дать ровно то же, что общее разбиение.
void PolygonTest::groupsMatchWholePartition() {
    std::vector<Polygons> copper, clear, again;
    for(int i{}; i < 12; ++i)
        for(int j{}; j < 12; ++j) {
            const QPointF at(i * 10.0, j * 10.0);
            copper.push_back(Polygons{Polylines{rectangle(4.0 + (i + j) % 3 * 4.0, 2.0, at)}}); // часть -- впритык и внахлёст
            if((i + j) % 4 == 0) {
                Polyline hole = circle(6.0, at + QPointF(0, 5));
                hole.reverse();
                copper.push_back(Polygons{Polygon{circle(8.0, at + QPointF(0, 5)), {hole}}});
                copper.push_back(Polygons{Polylines{circle(2.0, at + QPointF(0, 5))}});
            }
            if(j % 2) clear.push_back(Polygons{Polylines{circle(3.0, at + QPointF(i % 3, 0))}});
            if(i % 3 == 0) again.push_back(Polygons{Polylines{circle(1.0, at)}});
        }
    clear.push_back(Polygons{Polylines{rectangle(130.0, 1.0, {55.0, 50.0})}}); // поперёк многих тел
    clear.push_back(Polygons{Polylines{circle(5.0, {500.0, 500.0})}});          // мимо всего

    Polygons groups;
    groups.unite(pointersTo(copper));
    Polygons whole = copper.front(); // от готовой области -- общим разбиением
    for(const Polygons& region: copper) whole |= region;
    QVERIFY(sameRegion(groups, whole));

    groups.subtract(pointersTo(clear));
    for(const Polygons& region: clear) whole -= region;
    QVERIFY(sameRegion(groups, whole));

    groups.unite(pointersTo(again));
    for(const Polygons& region: again) whole |= region;
    QVERIFY(sameRegion(groups, whole));

    // Порядок тел не зависит от того, какой поток успел раньше.
    Polygons repeat;
    repeat.unite(pointersTo(copper));
    repeat.subtract(pointersTo(clear)).unite(pointersTo(again));
    QCOMPARE(repeat.size(), groups.size());
    for(std::size_t i{}; i < repeat.size(); ++i)
        QCOMPARE(repeat[i].boundingRect(), groups[i].boundingRect());
}

// Одно громоздкое чужое тело над многими мелкими -- группа считается целиком,
// а не заново для каждого своего тела.
void PolygonTest::subtractOfHugeBodyMatches() {
    std::vector<Polygons> pads;
    Polylines windows;
    for(int i{}; i < 20; ++i)
        for(int j{}; j < 20; ++j) {
            pads.push_back(Polygons{Polylines{circle(2.0, {i * 4.0, j * 4.0})}});
            Polyline window = rectangle(1.0, 1.0, {i * 4.0, j * 4.0});
            window.reverse();
            windows.push_back(std::move(window));
        }
    const std::vector<Polygons> sheet{Polygons{Polygon{rectangle(100.0, 100.0, {38.0, 38.0}), windows}}};

    Polygons region;
    region.unite(pointersTo(pads)).subtract(pointersTo(sheet));
    QCOMPARE(region.size(), std::size_t{400}); // от каждой площадки остаётся квадрат окна
    QVERIFY(near(region.area(), 400.0, 1e-9));
}

// Регион без общего разбиения ведёт себя как всякий другой.
void PolygonTest::scatteredRegionSupportsEveryOperation() {
    const std::vector<Polygons> parts{square(10.0), Polygons{Polylines{rectangle(10.0, 10.0, {20.0, 0.0})}}};
    Polygons region;
    region.unite(pointersTo(parts));
    const Polygons cut{Polylines{rectangle(20.0, 2.0, {10.0, 0.0})}}; // задевает оба

    QVERIFY(near((region & cut).area(), 20.0));
    QVERIFY(near((region - cut).area(), 180.0));
    QVERIFY(near((region | cut).area(), 220.0));
    QVERIFY(near((region ^ cut).area(), 200.0));
    QVERIFY(region.contains({0.0, 0.0}) && !region.contains({10.0, 0.0}));
    QVERIFY((~region).isUnbounded());
    QVERIFY(near(region.boundaryBand(0.5).area(), 2.0 * (4.0 * 10.0 - 4.0 + pi * 0.25 + 3.0), 1e-6));

    Polygons scattered = region; // операнд той же природы
    region |= scattered;
    QVERIFY(near(region.area(), 200.0));
    region |= region;
    QVERIFY(near(region.area(), 200.0));
    scattered -= scattered;
    QVERIFY(scattered.empty());
    QCOMPARE(region.size(), std::size_t{2});
    // Чистая копия: правка одной другую не трогает.
    const Polygons copy = region;
    region -= copy;
    QVERIFY(region.empty() && near(copy.area(), 200.0));
}

// Объединение регионов -- то же, что конструктор от всех их полигонов: дырка
// одного не вычитает чужое тело внутри неё, пустые не мешают.
void PolygonTest::unitedKeepsNestingAndMatchesSpan() {
    const Polygons ring{squareWithHole()};
    const Polygons island{Polylines{circle(4.0)}}; // целиком в дырке кольца
    const Polygons nothing;
    const std::vector<const Polygons*> all{&ring, &nothing, &island};

    const Polygons merged = Polygons{}.unite(all);
    QCOMPARE(merged.size(), std::size_t{2});
    QVERIFY(near(merged.area(), 400.0 - pi * 16.0 + pi * 4.0));

    const std::vector<Polygon> parts{ring[0], island[0]};
    QVERIFY(near(merged.area(), Polygons{std::span<const Polygon>{parts}}.area()));
    QVERIFY(Polygons{}.unite({}).empty());
}

// Слияние внутри рабочего потока идёт без своих потоков -- результат обязан
// быть тем же, и до порога числа кусков, и после него.
void PolygonTest::unitedInsideWorkerMatchesOutside() {
    for(const int count: {40, 200, 700}) {
        Polylines chain; // перекрывающиеся диски в ряд, по 25 на строку
        for(int i{}; i < count; ++i) chain.push_back(circle(1.5, {i % 25 * 1.0, i / 25 * 1.0}));
        const Polygons outside{chain};
        std::vector<Polygons> inside(16);
        parallelFor(inside.size(), [&](std::size_t i) { inside[i] = Polygons{chain}; });
        for(const Polygons& region: inside) {
            QCOMPARE(region.size(), outside.size());
            QVERIFY(near(region.area(), outside.area()));
        }
    }
}

void PolygonTest::emptyRegionTakesTemporaryWhole() {
    Polygons region;
    region |= square(10.0);
    QVERIFY(near(region.area(), 100.0));
    region |= Polygons{Polylines{rectangle(10.0, 10.0, {5.0, 0.0})}}; // непустой -- обычное объединение
    QCOMPARE(region.size(), std::size_t{1});
    QVERIFY(near(region.area(), 150.0));
    region |= Polygons{};
    QVERIFY(near(region.area(), 150.0));
    QVERIFY(near((Polygons{} | square(3.0)).area(), 9.0));
}

void PolygonTest::polygonWithHoleMeasuresBodyOnly() {
    const Polygon polygon = squareWithHole();
    QVERIFY(!polygon.empty());
    QVERIFY(!polygon.isUnbounded());
    QVERIFY(near(polygon.area(), 400.0 - pi * 16.0, 1e-6));
    QVERIFY(near(polygon.perimeter(), 80.0 + 2.0 * pi * 4.0, 1e-6)); // внешняя плюс дырка
    QCOMPARE(polygon.holes().size(), std::size_t(1));
    QVERIFY(polygon.contains({9.0, 0.0}));  // в теле
    QVERIFY(!polygon.contains({0.0, 0.0})); // в дырке
    QVERIFY(!polygon.contains({50.0, 0.0}));
}

// Габарит точного полигона считается по САМИМ дугам, а не по их опорным
// окружностям: CGAL-овский bbox() у всякой дуги растянут до края круга, и
// четверть дуги отдавала бы габарит целого круга.
void PolygonTest::boundingRectFollowsArcNotSupportingCircle() {
    // Сектор: два радиуса и четверть дуги радиуса 10 в первом квадранте.
    // Опорная окружность занимает [-10, 10] по обеим осям, сам сектор -- [0, 10].
    constexpr double r = 10.0;
    Polyline sector{
        Vertex{{0.0, 0.0}},
        Vertex{{r, 0.0}, std::tan((pi / 2.0) / 4.0)},
        Vertex{{0.0, r}},
    };
    sector.closed = true;

    const Polygon polygon{sector};
    QVERIFY(near(polygon.area(), pi * r * r / 4.0, 1e-6));

    const QRectF box = polygon.boundingRect();
    QVERIFY(near(box.left(), 0.0, 1e-6) && near(box.bottom(), r, 1e-6));
    QVERIFY(near(box.width(), r, 1e-6) && near(box.height(), r, 1e-6));

    // А у полного круга макушка и донышко в габарит попадают, как и должны.
    const QRectF disc = Polygon{circle(2.0 * r)}.boundingRect();
    QVERIFY(near(disc.width(), 2.0 * r, 1e-6) && near(disc.height(), 2.0 * r, 1e-6));
}

void PolygonTest::invertNegatesMembership() {
    Polygons region = square(10.0);
    QVERIFY(!region.isUnbounded());
    QVERIFY(region.contains({0.0, 0.0}));
    QVERIFY(!region.contains({100.0, 100.0}));

    region.invert();

    QVERIFY(region.isUnbounded());
    QVERIFY(!region.contains({0.0, 0.0}));
    QVERIFY(region.contains({100.0, 100.0}));

    // Свободный оператор -- та же операция, но копией.
    const Polygons byOperator = ~square(10.0);
    QVERIFY(byOperator.isUnbounded());
    QVERIFY(byOperator.contains({100.0, 100.0}));
}

void PolygonTest::doubleInvertIsIdentity() {
    // Инверсия точная, поэтому дважды применённая обязана дать РОВНО исходный
    // регион, а не близкий к нему.
    Polygons region = square(10.0);
    const double area = region.area();
    const QRectF box = region.boundingRect();

    region.invert().invert();

    QVERIFY(!region.isUnbounded());
    QVERIFY(near(region.area(), area));
    QVERIFY(near(region.boundingRect().width(), box.width()));
    QVERIFY(near(region.boundingRect().height(), box.height()));
    QVERIFY(region.contains({0.0, 0.0}));
    QVERIFY(!region.contains({100.0, 100.0}));

    // Пустой регион и вся плоскость -- взаимные дополнения.
    Polygons empty;
    QVERIFY(empty.empty());
    empty.invert();
    QVERIFY(!empty.empty());
    QVERIFY(empty.isUnbounded());
    QVERIFY(empty.contains({12345.0, -6789.0}));
}

void PolygonTest::invertOfBodyWithHoleGivesBodyPerHole() {
    // Дополнение тела с дыркой -- это неограниченный кусок ПЛЮС сама дырка,
    // ставшая отдельным телом. Ровно поэтому Polygon::inverted() отдаёт
    // регион, а не полигон.
    const Polygons inverted = squareWithHole().complement();

    QVERIFY(inverted.isUnbounded());
    QCOMPARE(inverted.size(), std::size_t(2));
    QVERIFY(inverted.contains({0.0, 0.0}));  // бывшая дырка стала телом
    QVERIFY(!inverted.contains({9.0, 0.0})); // бывшее тело стало пустотой
    QVERIFY(inverted.contains({50.0, 0.0})); // снаружи

    // Площадь считается по ограниченным кускам: неограниченный даёт ноль.
    QVERIFY(near(inverted.area(), pi * 16.0, 1e-6));
}

void PolygonTest::intersectionWithInvertedIsDifference() {
    const Polygons a = square(20.0);
    const Polygons b = square(10.0);

    const Polygons viaComplement = a & ~b;
    const Polygons viaDifference = a - b;

    QVERIFY(!viaComplement.isUnbounded()); // пересечение с конечным вернуло в конечное
    QVERIFY(near(viaComplement.area(), viaDifference.area(), 1e-9));
    QVERIFY(near(viaComplement.area(), 400.0 - 100.0, 1e-9));
    QVERIFY(viaComplement.contains({9.0, 9.0}));
    QVERIFY(!viaComplement.contains({0.0, 0.0}));
}

void PolygonTest::unboundedRegionHasNoDrawableOuter() {
    // У неограниченного куска внешней границы нет вовсе, поэтому ни габарита,
    // ни пути он не даёт -- об этом и предупреждает isUnbounded().
    const Polygons inverted = ~square(10.0);
    QCOMPARE(inverted.size(), std::size_t(1));
    QVERIFY(inverted.all().front().isUnbounded());
    QVERIFY(inverted.all().front().outer().empty());
    QVERIFY(inverted.boundingRect().isNull());
    QVERIFY(inverted.toPath().isEmpty());
    QVERIFY(near(inverted.area(), 0.0));

    // А вот дырки у него есть -- бывшее тело, и оно доступно контурами.
    QCOMPARE(inverted.all().front().holes().size(), std::size_t(1));
    QVERIFY(near(inverted.all().front().holes().front().area(), 100.0, 1e-6));
}

void PolygonTest::polygonFlagReversesContoursAndMembership() {
    Polygon polygon{rectangle(10.0, 10.0)};
    QVERIFY(!polygon.isInverted());
    QVERIFY(polygon.outer().isPositive()); // тело обходится против часовой
    QVERIFY(polygon.contains({0.0, 0.0}));

    polygon.invert();

    QVERIFY(polygon.isInverted());
    QVERIFY(!polygon.outer().isPositive()); // пустота -- обход обратный
    QVERIFY(!polygon.contains({0.0, 0.0})); // точка тела больше не принадлежит
    QVERIFY(polygon.contains({100.0, 100.0}));

    // Граница та же самая, поэтому мерки не меняются.
    QVERIFY(near(polygon.area(), 100.0));
    QVERIFY(near(polygon.perimeter(), 40.0));
    QVERIFY(near(polygon.boundingRect().width(), 10.0));

    polygon.invert(); // обратимо без потерь
    QVERIFY(!polygon.isInverted());
    QVERIFY(polygon.outer().isPositive());
    QVERIFY(polygon.contains({0.0, 0.0}));
}

void PolygonTest::flaggedPolygonSubtractsWhenRegionIsBuilt() {
    const Polygon body{rectangle(20.0, 20.0)};
    Polygon hole{rectangle(10.0, 10.0)};
    hole.invert();

    // Пометка читается сборкой региона: тело объединяется, пустота вычитается.
    const Polygons region{body, hole};
    QVERIFY(near(region.area(), 400.0 - 100.0, 1e-6));
    QVERIFY(region.contains({9.0, 9.0}));
    QVERIFY(!region.contains({0.0, 0.0}));

    // Тот же ответ через плоский список контуров -- ради этого флаг и виден
    // в contours(): особого случая там не нужно вовсе.
    Polylines contours = body.contours();
    contours.append_range(hole.contours());
    QVERIFY(near(Polygons{contours}.area(), region.area(), 1e-6));

    // Регион из одной лишь пустоты пуст: вычитать её не из чего.
    QVERIFY(Polygons{hole}.empty());

    // А вот честное дополнение -- это другое: оно неограничено.
    QVERIFY(hole.complement().isUnbounded());
}

// Тело с дыркой, а в дырке -- отдельный островок. Ровно та расстановка, на
// которой плоский список контуров теряет островок вместе с дыркой.
void PolygonTest::regionWithIslandInHoleSurvivesSerialization() {
    Polygons source = Polygons{squareWithHole()} | square(4.0);
    QCOMPARE(source.all().size(), 2u);

    const Polygons restored = serialRoundTrip(source);

    QCOMPARE(restored.all().size(), source.all().size());
    QVERIFY(near(restored.area(), source.area(), 1e-6));
}

// Плотный случай, ближе к реальной плате: решётка круглых дырок, в каждой --
// круглый островок. Границы дугами, вложенность на два уровня.
void PolygonTest::denseRegionWithArcIslandsSurvivesSerialization() {
    Polygons region = Polygons{Polylines{rectangle(100.0, 100.0)}};
    for(int x{}; x < 4; ++x)
        for(int y{}; y < 4; ++y) {
            const QPointF at{x * 22.0 - 33.0, y * 22.0 - 33.0};
            region -= Polygons{Polylines{circle(10.0, at)}}; // дырка
            region |= Polygons{Polylines{circle(4.0, at)}};  // островок в ней
        }

    // 1 тело + 16 островов.
    QCOMPARE(region.all().size(), 17u);

    const Polygons restored = serialRoundTrip(region);

    QCOMPARE(restored.all().size(), region.all().size());
    QVERIFY(near(restored.area(), region.area(), 1e-6));
}

// Граница разрешения кругового обхода. Запись идёт через Dxf-вид (double +
// прогиб), чтение -- обратно в точный домен, и достаточно мелкая деталь по
// дороге сваривается в точку.
//
// Замерено: дырка диаметром 0.01 мм цела, 0.001 мм пропадает. Порог -- около
// микрона, то есть на порядки мельче всего, что бывает на плате: типовой зазор
// 0.1-0.2 мм, самая мелкая вскрышка -- десятки микрон. Тест держит именно
// плато-реалистичный диапазон; если порог уползёт вверх, он это заметит.
void PolygonTest::smallHolesSurviveSerialization() {
    for(double d: {1.0, 0.1, 0.05, 0.01}) {
        Polygons region = Polygons{Polylines{rectangle(20.0, 20.0)}};
        region -= Polygons{Polylines{circle(d)}};

        const Polygons restored = serialRoundTrip(region);

        QVERIFY2(restored.all().size() == 1 && restored.all().front().holes().size() == 1,
            qPrintable(QStringLiteral("дырка d=%1 не пережила сериализацию").arg(d)));
        QVERIFY(near(restored.area(), region.area(), 1e-6));
    }
}

// Регрессия: дорожка в рамке упирается скруглённым концом в её край ровно в
// одной точке. Вырез рамки CGAL отдаёт контуром, дважды проходящим эту точку;
// чтение его отбрасывало, рамка заливалась и поглощала всё, что внутри (слой
// StickHub-B_Silkscreen: 251 тело превращалось в одно).
void PolygonTest::selfTouchingHoleSurvivesSerialization() {
    Polygons region = Polygons{squareWithHole()}; // 20x20 с дырой 10x10
    Polyline track{Vertex(-4.5, -0.5), Vertex(0.0, -0.5, 1.0), Vertex(0.0, 0.5), Vertex(-4.5, 0.5, 1.0)};
    track.closed = true; // концы дорожки -- полуокружности, левый касается x = -5
    region |= Polygons{Polylines{track}};
    region |= Polygons{Polylines{circle(1.0, {3.0, 3.0})}}; // и отдельный островок

    const Polygons restored = serialRoundTrip(region);

    QCOMPARE(restored.size(), region.size());
    QVERIFY(near(restored.area(), region.area(), 1e-6));
    QVERIFY(near((restored ^ region).area(), 0.0, 1e-6));
    QVERIFY(restored.contains({-2.0, 0.0}) && !restored.contains({-2.0, 2.0}));
}

// То же касание, но по касательной и с округлением: вершины там не совпадают,
// а контур пересекает сам себя на 1e-16 мм. Вырез взят с настоящей платы
// (li-ion_charger-F_Silkscreen).
void PolygonTest::roundedCuspHoleSurvivesSerialization() {
    const char json[] = R"([{"o":{"c":true,"v":[[87,-67],[88,-67],[88,-66],[87,-66]]},"h":[{"c":true,"v":[)"
                        R"([87.37484610936778,-66.47528412654579],[87.390057,-66.50570537543967],)"
                        R"([87.390057,-66.641571],[87.286771,-66.641571,0.9999999999999999],)"
                        R"([87.286771,-66.491571],[87.23283778692127,-66.491571],)"
                        R"([87.24098097043,-66.47528434796692],[87.25234052412587,-66.46392519184747],)"
                        R"([87.28276237543967,-66.448714],[87.3330656245603,-66.448714],)"
                        R"([87.3634868734542,-66.46392489063223]]}]}])";
    Polygons region;
    simdjson::ondemand::parser parser;
    const simdjson::padded_string padded{std::string_view{json}};
    auto doc = parser.iterate(padded);
    simdjson::ondemand::value value;
    QVERIFY(!doc.get_value().get(value));
    QVERIFY(!Serial::Adapter<Polygons>::read(value, region));

    QCOMPARE(region.size(), std::size_t{1});
    // Лепесток от пересечения толщиной 1e-14 мм -- не вырез.
    QCOMPARE(std::ranges::count_if(region[0].holes(), [](const Polyline& hole) { return hole.area() > 1e-9; }), 1);
    QVERIFY(near(region.area(), 1.0 - 0.0115395587, 1e-7));
}

// Дыра касается внешнего края изнутри: точку касания дважды проходит уже
// внешний контур.
void PolygonTest::selfTouchingOuterSurvivesSerialization() {
    Polyline hole{Vertex(-5.0, 0.0), Vertex(0.0, -3.0), Vertex(0.0, 3.0)};
    hole.closed = true;
    const Polygons region = square(10.0) - Polygons{Polylines{hole}};

    const Polygons restored = serialRoundTrip(region);

    QCOMPARE(restored.size(), region.size());
    QVERIFY(near((restored ^ region).area(), 0.0, 1e-9));
    QVERIFY(!restored.contains({-1.0, 0.0}));
}

// Круглый вырез касается дуги или прямой края, другого выреза -- или сразу двух
// краёв, и тело держится на точках. Точная операция такое тело даёт, но после
// округления вырез чуть вылезает за край; тело терялось при первой же операции.
void PolygonTest::tangentHoleSurvivesRounding() {
    const auto disk = [](double radius, QPointF center) { return Polygons{Polylines{circle(2 * radius, center)}}; };
    const std::vector<Polygons> regions{
        disk(1.0, {}) - disk(0.3, {0.7, 0.0}),
        disk(1.0, {}) - disk(0.3, {0.7 * 0.6, 0.7 * 0.8}),
        square(2.0) - disk(0.4, {0.0, 0.6}),
        square(4.0) - disk(0.5, {-0.5, 0.0}) - disk(0.7, {0.7, 0.0}),
        square(2.0) - disk(1.0, {}),
        disk(1.0, {}) - disk(0.5, {0.5, 0.0}) - disk(0.5, {-0.5, 0.0}),
    };
    const Polygons apart = disk(0.1, {50.0, 50.0});

    for(const Polygons& region: regions) {
        const auto same = [&](const Polygons& result, double area, double tolerance = 1e-6) {
            Polygons joined = result;
            joined |= apart; // негодное тело пропадало здесь
            return near(joined.area() - apart.area(), area, tolerance);
        };
        QVERIFY(same(serialRoundTrip(region), region.area()));
        for(int degrees{7}; degrees < 360; degrees += 11)
            for(const auto& [x, y]: {std::pair{1.0, 1.0}, {-1.0, 1.0}, {1.3, 0.8}}) {
                QTransform tr;
                tr.translate(12.345, -6.789).rotate(degrees).scale(x, y);
                const Polygons result = transformed(region, tr);
                // Неравный масштаб собирает дуги заново, с отступом до mappingTolerance.
                const bool exact = std::abs(x) == std::abs(y);
                QVERIFY(same(result, region.area() * std::abs(x * y), exact ? 1e-6 : 0.01));
                // В файл уходит ВЫЛЕЧЕННЫЙ контур: куски овала, сошедшиеся в одну
                // дугу в пределах допуска, собраны в неё, и площадь вправе уйти
                // на допуск по всему периметру.
                QVERIFY(same(serialRoundTrip(result), result.area(), exact ? 1e-6 : 1e-3));
            }
    }
}

// Вырез, повёрнутый туда и обратно, вылезает за край на ошибку округления, и
// граница тела становится квадратом с почти полной окружностью внутри. Свип
// режет её ровно пополам, и в double обе половины складывались в «дугу» с
// бесконечным прогибом: вырез исчезал.
void PolygonTest::halvedCircleOnEdgeSurvives() {
    const Polyline cut = circle(6.0, {2.0, 0.0});
    const double area = 100.0 - cut.area();
    for(int degrees{}; degrees < 360; degrees += 3) {
        QTransform tr;
        tr.rotate(degrees);
        const Polygons region = square(10.0) - Polygons{Polylines{cut * tr * tr.inverted()}};
        QVERIFY(near(region.area(), area, 1e-4));
        QVERIFY(near(evenOdd(region.contours()).area(), area, 1e-4));
        QVERIFY(near(serialRoundTrip(region).area(), area, 1e-4));
        QVERIFY(near(transformed(region, tr).area(), area, 1e-4));
    }
}

void PolygonTest::polygonFlagSurvivesSerializationAndTransform() {
    Polygon source = squareWithHole();
    source.invert();

    const Polygon restored = serialRoundTrip(source);

    QVERIFY(restored.isInverted());
    QVERIFY(near(restored.area(), source.area(), 1e-6));
    QCOMPARE(restored.holes().size(), source.holes().size());
    // Контуры пишутся каноническими, поэтому обход после чтения не
    // разворачивается вторично.
    QCOMPARE(restored.outer().isPositive(), source.outer().isPositive());

    const Polygon moved = transformed(source, QTransform::fromTranslate(50.0, 0.0));
    QVERIFY(moved.isInverted());
    QVERIFY(near(moved.area(), source.area(), 1e-6));
    QVERIFY(near(moved.boundingRect().center().x(), 50.0, 1e-6));
}

// Регрессия: репер платы (кольцо, а в его дырке -- отдельная окружность)
// собирается двумя ГОТОВЫМИ ПОЛИГОНАМИ (Polygons(span<Polygon>)), а не
// плоским списком контуров. У плоского списка вложенность выражена одной
// ориентацией, и дырка кольца вычитала бы чужое тело (окружность) внутри
// себя -- обе фигуры пропадали разом. У готовых полигонов вложенность
// известна точно и вычитать нечего.
void PolygonTest::spanConstructorKeepsBodyNestedInsideHole() {
    // circle() принимает ДИАМЕТР: наружный диаметр 20 (радиус 10), дырка
    // диаметром 12 (радиус 6), точка внутри дырки диаметром 4 (радиус 2).
    Polyline hole = circle(12.0);
    hole.reverse(); // дырка -- навстречу телу
    const Polygon ring{circle(20.0), {hole}};
    const Polygon dot{circle(4.0)}; // лежит внутри дырки кольца

    const std::vector<Polygon> parts{ring, dot};
    const Polygons region{std::span<const Polygon>{parts}};

    QVERIFY(near(region.area(), ring.area() + dot.area(), 1e-6));
    QCOMPARE(region.size(), std::size_t(2));
    QVERIFY(region.contains({8.0, 0.0}));  // тело кольца (радиус 6..10)
    QVERIFY(!region.contains({5.0, 0.0})); // дырка кольца, вне точки (радиус 2..6)
    QVERIFY(region.contains({0.0, 0.0}));  // окружность внутри дырки (радиус 0..2)
}

// Регрессия: точный перенос сложного (составленного из нескольких дуг)
// контура через МАТЕРИАЛИЗАЦИЮ (bulge-вид в double) и обратную сборку
// (arcMidpoint + дуга по трём точкам) на редких контурах брал не ту ветвь
// окружности -- большую вместо малой, -- удваивая площадь почти вдвое.
// Geo::transformed() для одного лишь переноса срезает материализацию
// вовсе (Geo::translated, точный домен целиком), так что площадь обязана
// совпасть с точностью до бита, а не до знака после запятой.
void PolygonTest::translationPreservesAreaOfComplexArcBoundary() {
    // "Бублик с прорезями": кольцо (наружный минус внутренний круг) минус
    // крестообразная прорезь -- ровно тот класс контуров (несколько дуг
    // разного радиуса подряд), на котором ломалась сборка по трём точкам.
    Polygons thermal{Polylines{circle(0.2)}};
    thermal -= Polygons{Polylines{circle(0.1)}};
    thermal -= Polygons{
        Polylines{rectangle(0.02, 0.2), rectangle(0.2, 0.02)}
    };

    const double before = thermal.area();
    QVERIFY(before > 0.0);

    for(const QPointF offset: {
            QPointF{0.4,    1.4    },
            QPointF{-3.0,   7.5    },
            QPointF{1000.0, -1000.0}
    }) {
        const Polygons moved = transformed(thermal, QTransform::fromTranslate(offset.x(), offset.y()));
        QVERIFY(near(moved.area(), before, 1e-9));
        QVERIFY(near(moved.boundingRect().center().x() - thermal.boundingRect().center().x(), offset.x(), 1e-6));
    }
}

// Перенос не теряет ни кусков, ни дырок -- в том числе куска без внешней
// границы, у которого нет и площади.
void PolygonTest::translationKeepsEveryPart() {
    Polygons region{
        Polylines{rectangle(4.0, 4.0), rectangle(4.0, 4.0, {10.0, 0.0})}
    };
    region -= Polygons{Polylines{circle(1.0)}};
    const Polygons moved = translated(region, {3.0, -2.0});
    QCOMPARE(moved.size(), region.size());
    QCOMPARE(moved.contours().size(), region.contours().size());
    QVERIFY(near(moved.area(), region.area(), 1e-9));

    Polygons outside = region;
    outside.invert();
    const Polygons movedOutside = translated(outside, {3.0, -2.0});
    QVERIFY(movedOutside.isUnbounded());
    QCOMPARE(movedOutside.size(), outside.size());
    QVERIFY(movedOutside.contains({3.0, -2.0}));   // дырка в первом квадрате
    QVERIFY(!movedOutside.contains({13.0, -2.0})); // второй квадрат
    QVERIFY(movedOutside.contains({100.0, 100.0}));
}

void PolygonTest::finelySegmentedContourSurvives() {
    // Стороны короче порога чистки швов (10 мкм): контур из одних только таких
    // сторон раньше съедался целиком.
    for(auto [radius, count]: {std::pair{1.0, 628}, {1.0, 1000}, {1.0, 4000}, {0.5, 360}, {5.0, 4000}}) {
        Polyline fine;
        for(int i{}; i < count; ++i) {
            const double a = 2.0 * std::numbers::pi * i / count;
            fine.emplace_back(radius * std::cos(a), radius * std::sin(a));
        }
        fine.closed = true;
        const Polygons region{Polylines{fine}};
        QCOMPARE(region.size(), 1u);
        const Polyline outer = region[0].outer();
        QVERIFY(near(outer.area(), fine.area(), fine.perimeter() * 1e-2)); // не дальше порога
        for(const Vertex& v: outer)
            QVERIFY(near(std::hypot(v.x(), v.y()), radius, 1e-6));
    }
}

QTEST_APPLESS_MAIN(PolygonTest)
#include "test_polygon.moc"
