// Профиль режущей части инструмента: высота над кончиком по радиусу.

#include "tool.h"

#include <QTest>

#include <cmath>
#include <numbers>

namespace {

Tool make(Tool::Type type, double diameter, double angle = 0.0, double length = 1.0) {
    Tool tool{diameter};
    tool.setType(type);
    tool.setAngle(angle);
    tool.setLenght(length);
    return tool;
}

bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

} // namespace

class ToolProfileTest : public QObject {
    Q_OBJECT

private slots:
    void endMillIsFlat() {
        const Tool tool = make(Tool::EndMill, 2.0);
        QVERIFY(near(tool.profileRadius(), 1.0));
        for(const float h: tool.profile(16)) QCOMPARE(h, 0.f);
    }

    // Гравёр: плоский кончик, потом бок конуса до большого диаметра.
    void engraverCone() {
        const Tool tool = make(Tool::Engraver, 0.2, 60.0, 2.0);
        QVERIFY(near(tool.profileRadius(), tool.majorDiameter() * 0.5));
        QVERIFY(near(tool.profileHeight(0.05), 0.0));
        QVERIFY(near(tool.profileHeight(0.1), 0.0));
        // На высоте длины кромки радиус -- половина большого диаметра.
        QVERIFY(near(tool.profileHeight(tool.profileRadius()), 2.0));
        // Профиль обратен диаметру на глубине, по которому считают обработки.
        for(const double h: {0.1, 0.5, 1.7})
            QVERIFY(near(tool.profileHeight(tool.getDiameter(h) * 0.5), h));
    }

    // Гравёр без угла режет как цилиндр кончика.
    void engraverWithoutAngle() {
        const Tool tool = make(Tool::Engraver, 0.5, 0.0, 3.0);
        QVERIFY(near(tool.profileRadius(), 0.25));
        QVERIFY(near(tool.profileHeight(0.25), 0.0));
    }

    // Сверло: вершина на оси, у края -- высота заточки, та же, что в getDepth().
    void drillPoint() {
        const Tool tool = make(Tool::Drill, 3.0, 118.0);
        QVERIFY(near(tool.profileHeight(0.0), 0.0));
        QVERIFY(near(tool.profileHeight(1.5), tool.getDepth()));
        QVERIFY(near(tool.profileHeight(1.5), 1.5 * std::tan((180.0 - 118.0) * 0.5 * std::numbers::pi / 180.0)));
        QVERIFY(near(make(Tool::Drill, 3.0, 180.0).profileHeight(1.5), 0.0));
    }

    // Таблица: от оси до наибольшего радиуса, без убывания.
    void table() {
        const Tool tool = make(Tool::Engraver, 0.1, 30.0, 5.0);
        const auto table = tool.profile(256);
        QCOMPARE(table.size(), 256u);
        QCOMPARE(table.front(), 0.f);
        QVERIFY(std::abs(table.back() - 5.f) < 1e-5f);
        QVERIFY(std::is_sorted(table.begin(), table.end()));
    }
};

QTEST_APPLESS_MAIN(ToolProfileTest)
#include "test_toolprofile.moc"
