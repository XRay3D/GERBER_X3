// Разбор текста УП на перемещения: на нём стоят и просмотр траектории, и
// предпросмотр обработки -- концы ходов, подачи, паузы и время.

#include "gc_moves.h"

#include <QTest>

#include <numbers>

using namespace GCode;
using namespace Qt::Literals;

namespace {

double total(const std::vector<PathMove>& moves, double rapidFeed) {
    double seconds{};
    for(const PathMove& move: moves) seconds += moveSeconds(move, rapidFeed);
    return seconds;
}

} // namespace

class MovesTest : public QObject {
    Q_OBJECT

private slots:
    // Подача модальная, холостой ход своей подачи не имеет.
    void feedIsModal() {
        const auto moves = parseProgram(u"G0 X10\nG1 Z-1 F120\nX20\nG0 Z5\nG1 X0 F600\n"_s);
        QCOMPARE(moves.size(), 5u);
        QVERIFY(moves[0].rapid);
        QCOMPARE(moves[1].feed, 120.f);
        QCOMPARE(moves[2].feed, 120.f);
        QVERIFY(moves[3].rapid);
        QCOMPARE(moves[4].feed, 600.f);
        QCOMPARE(moves[2].lineNo, 2);
    }

    // Время: длина на подачу; холостые -- со своей скоростью.
    void seconds() {
        const auto moves = parseProgram(u"G0 X10\nG1 Z-1 F60\nG1 X20 F120\n"_s);
        QCOMPARE(moveSeconds(moves[0], 600.0), 1.0); // 10 мм на 600 мм/мин
        QCOMPARE(moveSeconds(moves[1], 600.0), 1.0); // 1 мм на 60 мм/мин
        QCOMPARE(moveSeconds(moves[2], 600.0), 5.0); // 10 мм на 120 мм/мин
        QCOMPARE(total(moves, 1200.0), 6.5);
    }

    // Пауза G4 P -- секунды, достаются перемещению перед ней и на геометрию не влияют.
    void dwell() {
        const auto moves = parseProgram(u"G1 X10 F600\nG4 P2.5\nG1 X20\n"_s);
        QCOMPARE(moves.size(), 2u);
        QCOMPARE(moves[0].dwell, 2.5f);
        QCOMPARE(moveSeconds(moves[0], 1000.0), 3.5);
        QCOMPARE(moves[1].to.x(), 20.f);
    }

    // Дюймы: и координаты, и подача.
    void inches() {
        const auto moves = parseProgram(u"G20\nG1 X1 F10\n"_s);
        QCOMPARE(moves[0].to.x(), 25.4f);
        QCOMPARE(moves[0].feed, 254.f);
    }

    // Полный круг: длина -- окружность, частей -- по четверти.
    void fullCircle() {
        const auto moves = parseProgram(u"G0 X10 Y0\nG2 X10 Y0 I-10 J0 F600\n"_s);
        QCOMPARE(moves.size(), 5u);
        double length{};
        for(size_t i{1}; i < moves.size(); ++i) {
            QVERIFY(moves[i].isArc());
            QVERIFY(moves[i].sweep < 0.f); // G2 -- по часовой
            length += moveLength(moves[i]);
        }
        QVERIFY(std::abs(length - 2.0 * std::numbers::pi * 10.0) < 1e-4);
        QVERIFY((moves.back().to - QVector3D{10.f, 0.f, 0.f}).length() < 1e-5f);
    }

    // Винт: несколько витков одним кадром (слово P), длина с подъёмом.
    void helixTurns() {
        const auto moves = parseProgram(u"G0 X5 Y0 Z0\nG3 X5 Y0 Z-3 I-5 J0 P3 F300\n"_s);
        double length{}, sweep{};
        for(size_t i{1}; i < moves.size(); ++i) length += moveLength(moves[i]), sweep += moves[i].sweep;
        QVERIFY(std::abs(sweep - 6.0 * std::numbers::pi) < 1e-4);
        QCOMPARE(moves.back().to.z(), -3.f);
        // Развёртка винта -- гипотенуза: окружности и подъём. По частям сумма та же
        // только у равномерного винта, каким он и разбит.
        QVERIFY(std::abs(length - std::hypot(6.0 * std::numbers::pi * 5.0, 3.0)) < 1e-3);
        // Середина второго витка -- на своей высоте.
        const QVector3D mid = arcPoint(moves[1], 1.0);
        QVERIFY(std::abs(mid.z() - moves[1].to.z()) < 1e-6f);
    }

    // Цикл сверления с ломкой стружки: рабочие ходы идут подачей цикла.
    void drillCycle() {
        const auto moves = parseProgram(u"G0 Z5\nG83 X10 Y10 Z-3 R1 Q1 F100\nG80\n"_s);
        QVERIFY(!moves.empty());
        float deepest{};
        double feedLength{};
        for(const PathMove& move: moves) {
            deepest = std::min(deepest, move.to.z());
            if(!move.rapid) {
                QCOMPARE(move.feed, 100.f);
                feedLength += moveLength(move);
            }
        }
        QCOMPARE(deepest, -3.f);
        QCOMPARE(moves.back().to.z(), 5.f); // G98 -- назад на исходную высоту
        QVERIFY(feedLength >= 4.0);         // от R1 до Z-3, с возвратами не меньше
    }

    // Хорды дуги: прогиб в допуске.
    void chords() {
        const auto moves = parseProgram(u"G0 X10 Y0\nG3 X0 Y10 I-10 J0 F600\n"_s);
        const PathMove& arc = moves[1];
        const int steps = arcSteps(arc, 0.01);
        QVERIFY(steps > 1);
        const double half = std::abs(arc.sweep) / steps / 2.0;
        QVERIFY(arc.radius * (1.0 - std::cos(half)) <= 0.01 + 1e-9);
    }
};

QTEST_APPLESS_MAIN(MovesTest)
#include "test_moves.moc"
