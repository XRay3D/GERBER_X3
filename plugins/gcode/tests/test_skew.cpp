// Поправка перекоса осей по диагоналям: измерение на кривом станке даёт его
// угол, а поправленные координаты приводят станок в нужную точку.

#include "gc_skew.h"

#include <QTest>

using GCode::Skew;

namespace {

constexpr double pi = std::numbers::pi;

// Станок с наклоном оси Y на angle градусов: куда он придёт по команде p.
QPointF machine(QPointF p, double angle) {
    const double phi = angle * pi / 180.0;
    return {p.x() + p.y() * std::sin(phi), p.y() * std::cos(phi)};
}

double distance(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

// Прямоугольник, вырезанный на таком станке, и его диагонали.
Skew measured(double width, double height, double angle) {
    return {
        .width = width,
        .height = height,
        .diagonal1 = distance(machine({0, 0}, angle), machine({width, height}, angle)),
        .diagonal2 = distance(machine({width, 0}, angle), machine({0, height}, angle)),
    };
}

} // namespace

class SkewTest : public QObject {
    Q_OBJECT

private slots:
    void anglesFromDiagonals_data() {
        QTest::addColumn<double>("width");
        QTest::addColumn<double>("height");
        QTest::addColumn<double>("angle");
        for(auto [w, h]: {std::pair{100.0, 100.0}, {200.0, 80.0}, {50.0, 300.0}})
            for(double angle: {-2.9, -1.0, -0.05, 0.05, 0.3, 1.0, 2.9})
                QTest::addRow("%gx%g %g", w, h, angle) << w << h << angle;
    }
    void anglesFromDiagonals() {
        QFETCH(double, width);
        QFETCH(double, height);
        QFETCH(double, angle);
        const Skew skew = measured(width, height, angle);
        QCOMPARE(skew.state(), Skew::Active);
        QVERIFY(std::abs(skew.angle() - angle) < 1e-9);
        // Поправка и станок вместе -- на месте.
        const QTransform tr = skew.toMachine();
        for(QPointF p: {QPointF{0, 0}, {10, 0}, {0, 10}, {-35.5, 71.25}, {200, -150}})
            QVERIFY(distance(machine(tr.map(p), angle), p) < 1e-9);
        QCOMPARE(tr.map(QPointF{}), QPointF{});
    }

    void zerosDisable() {
        QCOMPARE(Skew{}.state(), Skew::Off);
        QVERIFY(Skew{}.toMachine().isIdentity());
        Skew skew = measured(100, 100, 1.0);
        for(double Skew::* field: {&Skew::width, &Skew::height, &Skew::diagonal1, &Skew::diagonal2}) {
            Skew one = skew;
            one.*field = 0.0;
            QCOMPARE(one.state(), Skew::Off);
            QVERIFY(one.toMachine().isIdentity());
        }
    }

    void equalDiagonalsChangeNothing() {
        QVERIFY((Skew{100, 100, 141.42, 141.42}).toMachine().isIdentity());
    }

    void typosDisable() {
        QCOMPARE((Skew{100, 100, 14.15, 14.13}).state(), Skew::Mismatch); // сантиметры
        QCOMPARE((Skew{100, 100, 141.5, 114.3}).state(), Skew::Mismatch); // переставлены цифры
        QCOMPARE((Skew{100, 50, 141.5, 141.3}).state(), Skew::Mismatch);  // не те стороны
        QCOMPARE(measured(100, 100, 3.5).state(), Skew::TooLarge);
        QVERIFY(measured(100, 100, 3.5).toMachine().isIdentity());
        QCOMPARE(measured(100, 100, 3.5).angle(), 0.0);
    }
};

QTEST_APPLESS_MAIN(SkewTest)
#include "test_skew.moc"
