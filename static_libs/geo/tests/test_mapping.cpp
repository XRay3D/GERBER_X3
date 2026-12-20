// Образ контура под отображением (Geo::mapped): точность, вид результата и то,
// ради чего это заведено, -- неравномерный масштаб и поправка кривизны станка.

#include "geo/mapping.h"
#include "geo/polygon.h"
#include "geo/util.h"

#include <QTest>
#include <QTransform>

#include <cmath>
#include <numbers>

using namespace Geo;

namespace {

bool near(double a, double b, double tolerance) { return std::abs(a - b) <= tolerance; }

// Наибольшее отклонение точек полилинии от эллипса с полуосями a и b: ближайшая
// точка ищется перебором с уточнением.
double ellipseError(const Polyline& poly, double a, double b) {
    double worst{};
    for(auto&& [from, to]: segments(poly))
        for(int k{}; k < 40; ++k) {
            const double t = k / 40.0;
            const auto arc = arcOf(from, to, from.bulge);
            const QPointF p = arc ? arc->pointAt(t) : QPointF(from) + (QPointF(to) - QPointF(from)) * t;
            double u = std::atan2(p.y() / b, p.x() / a), step = 0.05;
            double best = distance(p, {a * std::cos(u), b * std::sin(u)});
            while(step > 1e-9) {
                bool moved{};
                for(double du: {-step, step})
                    if(double d = distance(p, {a * std::cos(u + du), b * std::sin(u + du)}); d < best)
                        best = d, u += du, moved = true;
                if(!moved) step *= 0.5;
            }
            worst = std::max(worst, best);
        }
    return worst;
}

} // namespace

class MappingTest : public QObject {
    Q_OBJECT

private slots:
    void identityKeepsShape();
    void ellipseWithinTolerance();
    void transformUsesArcsForNonUniformScale();
    void mirroredNonUniformKeepsCanon();
    void machineCurvature();
    void fittedCurve();
};

void MappingTest::identityKeepsShape() {
    const Polyline src = obround(10.0, 4.0);
    const Polyline same = mapped(src, [](QPointF p) { return p; });
    QVERIFY(same.closed);
    QCOMPARE(same.size(), src.size());
    for(std::size_t i{}; i < src.size(); ++i) {
        QVERIFY(distance(same[i], src[i]) < 1e-9);
        QVERIFY(near(same[i].bulge, src[i].bulge, 1e-9));
    }
}

void MappingTest::ellipseWithinTolerance() {
    std::size_t previous{};
    for(double tolerance: {5e-2, 5e-3, 5e-4}) {
        const Polyline oval = mapped(circle(20.0), [](QPointF p) { return QPointF{p.x() * 2.0, p.y()}; }, tolerance);
        QVERIFY(oval.closed);
        const double error = ellipseError(oval, 20.0, 10.0);
        QVERIFY2(error <= tolerance * 1.05, qPrintable(QString(u"%1 > %2").arg(error).arg(tolerance)));
        QVERIFY(std::ranges::all_of(oval, &Vertex::isArc)); // овал, а не ломаная
        QVERIFY(oval.size() > previous);                    // точнее -- значит подробнее
        QVERIFY2(oval.size() <= 128, qPrintable(QString::number(oval.size())));
        previous = oval.size();
    }
}

void MappingTest::transformUsesArcsForNonUniformScale() {
    Polyline pad = obround(4.0, 2.0);
    const double area = pad.area();
    transform(pad, QTransform::fromScale(2.0, 1.0)); // раньше -- нарушение контракта
    QVERIFY(hasArcs(pad));
    QVERIFY(near(pad.area(), area * 2.0, 0.02));

    // Прямоугольнику дуги взяться неоткуда.
    Polyline box = rectangle(4.0, 2.0);
    transform(box, QTransform::fromScale(2.0, 1.0));
    QCOMPARE(box.size(), std::size_t(4));
    QVERIFY(!hasArcs(box));
}

void MappingTest::mirroredNonUniformKeepsCanon() {
    Polyline hole = circle(8.0);
    hole.reverse();
    const Polygon polygon{rectangle(20.0, 20.0), {hole}};
    const Polygon scaled = transformed(polygon, QTransform::fromScale(-2.0, 1.0));
    QVERIFY(scaled.outer().isPositive());
    QCOMPARE(scaled.holes().size(), std::size_t(1));
    QVERIFY(hasArcs(scaled.holes().front()));
    QVERIFY(near(scaled.area(), polygon.area() * 2.0, 0.05));
}

void MappingTest::machineCurvature() {
    // Прогиб направляющей: Y уплывает параболой, 0.1 мм на краях хода.
    auto bend = [](QPointF p) { return QPointF{p.x(), p.y() + 0.1 * (p.x() / 100.0) * (p.x() / 100.0)}; };
    Polyline line{Vertex{-100.0, 0.0}, Vertex{100.0, 0.0}};
    const Polyline bent = mapped(line, bend);
    QVERIFY(!bent.closed);
    QVERIFY(hasArcs(bent)); // прямая изогнулась -- и пошла дугой
    QVERIFY(distance(bent.front(), bend(line.front())) < 1e-12);
    QVERIFY(distance(bent.back(), bend(line.back())) < 1e-12);

    for(auto&& [from, to]: segments(bent)) {
        const auto arc = arcOf(from, to, from.bulge);
        for(double t: {0.1, 0.3, 0.5, 0.7, 0.9}) {
            const QPointF p = arc ? arc->pointAt(t) : QPointF(from) + (QPointF(to) - QPointF(from)) * t;
            QVERIFY(near(p.y(), bend({p.x(), 0.0}).y(), mappingTolerance * 1.05));
        }
    }

    // Короткой прямой поправка незаметна -- отрезок остаётся отрезком.
    const Polyline shortLine = mapped(Polyline{Vertex{0.0, 0.0}, Vertex{5.0, 0.0}}, bend);
    QCOMPARE(shortLine.size(), std::size_t(2));
    QVERIFY(!hasArcs(shortLine));
}

// Параметрическая кривая: концы точны, отклонение в допуске, дуг немного.
void MappingTest::fittedCurve() {
    const double a = 20.0, b = 5.0;
    auto ellipse = [=](double t) { return QPointF{a * std::cos(t), b * std::sin(t)}; };
    for(double tolerance: {5e-3, 1e-4}) {
        const Polyline quarter = fitted(ellipse, 0.0, std::numbers::pi / 2.0, tolerance);
        QVERIFY(!quarter.closed);
        QCOMPARE(QPointF(quarter.front()), ellipse(0.0));
        QCOMPARE(QPointF(quarter.back()), ellipse(std::numbers::pi / 2.0));
        QVERIFY(ellipseError(quarter, a, b) <= tolerance * 1.05);
        QVERIFY(quarter.size() <= 40);
    }

    // Прямая, заданная как кривая, остаётся одним отрезком.
    const Polyline line = fitted([](double t) { return QPointF{t * 10.0, t * 3.0}; }, 0.0, 1.0);
    QCOMPARE(line.size(), std::size_t(2));
    QVERIFY(!hasArcs(line));
}

QTEST_APPLESS_MAIN(MappingTest)
#include "test_mapping.moc"
