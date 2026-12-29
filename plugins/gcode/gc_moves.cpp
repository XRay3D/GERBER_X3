/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_moves.h"

#include <ctre.hpp>

#include <cmath>
#include <numbers>
#include <optional>

namespace GCode {

namespace {

constexpr double pi = std::numbers::pi;

// Индексы слов с координатами; смещения дуги I/J/K лежат сразу за X/Y/Z,
// поэтому смещение по оси ax — это gcvWords[GcvI + ax].
enum GcvWord {
    GcvX,
    GcvY,
    GcvZ,
    GcvI,
    GcvJ,
    GcvK,
    GcvR,
    GcvP, // витки дуги
    GcvQ, // шаг цикла сверления
    GcvWordCount
};

} // namespace

int arcSteps(const PathMove& move, double tolerance) {
    const double maxAngle = move.radius > 1e-9
        ? 2. * std::acos(std::clamp(1. - tolerance / move.radius, -1., 1.))
        : 2. * pi;
    return std::clamp(int(std::ceil(std::abs(move.sweep) / std::max(maxAngle, 1e-4))), 1, 4096);
}

QVector3D arcPoint(const PathMove& move, double t) {
    const auto& pl = arcPlanes[move.plane];
    const double angle = move.startAngle + move.sweep * t;
    QVector3D pt;
    pt[pl.a0] = float(move.center[pl.a0] + move.radius * std::cos(angle));
    pt[pl.a1] = float(move.center[pl.a1] + move.radius * std::sin(angle));
    pt[pl.an] = float(move.from[pl.an] + (move.to[pl.an] - move.from[pl.an]) * t);
    return pt;
}

namespace {

// Дуга -> одно или несколько перемещений не длиннее 90°. Ограничение по длине
// нужно аппаратной тесселяции: уровень разбиения патча ограничен сверху, и на
// четверти окружности его с запасом хватает на любое увеличение.
void appendArc(std::vector<PathMove>& out, const QVector3D& from, const QVector3D& to,
    const QVector3D& center, int planeIdx, bool ccw, int turns, int lineNo, float feed) {
    const auto& pl = arcPlanes[planeIdx];
    const double c0 = center[pl.a0];
    const double c1 = center[pl.a1];
    const double radius = std::hypot(from[pl.a0] - c0, from[pl.a1] - c1);
    const double startAngle = std::atan2(from[pl.a1] - c1, from[pl.a0] - c0);
    const double endAngle = std::atan2(to[pl.a1] - c1, to[pl.a0] - c0);

    double sweep = endAngle - startAngle;
    // Полный круг (конец совпадает с началом) даёт sweep == 0 и разворачивается
    // здесь в целые 2*pi нужного знака.
    if(ccw)
        while(sweep <= 0.0) sweep += 2.0 * pi;
    else
        while(sweep >= 0.0) sweep -= 2.0 * pi;
    sweep += (ccw ? 2.0 : -2.0) * pi * (turns - 1);

    const int parts = std::max(1, int(std::ceil(std::abs(sweep) / (pi / 2))));
    PathMove move{
        .center{center},
        .radius{float(radius)},
        .feed{feed},
        .lineNo{lineNo},
        .plane{planeIdx},
    };
    for(int i{}; i < parts; ++i) {
        const double a0 = startAngle + sweep * i / parts;
        const double a1 = startAngle + sweep * (i + 1) / parts;
        const double n0 = from[pl.an] + (to[pl.an] - from[pl.an]) * double(i) / parts;
        const double n1 = from[pl.an] + (to[pl.an] - from[pl.an]) * double(i + 1) / parts;

        QVector3D p0, p1;
        p0[pl.a0] = float(c0 + radius * std::cos(a0));
        p0[pl.a1] = float(c1 + radius * std::sin(a0));
        p0[pl.an] = float(n0);
        p1[pl.a0] = float(c0 + radius * std::cos(a1));
        p1[pl.a1] = float(c1 + radius * std::sin(a1));
        p1[pl.an] = float(n1);

        move.startAngle = float(a0);
        move.sweep = float(sweep / parts);
        // Начало первой части и конец последней берём из УП как есть — без
        // погрешности пересчёта через угол.
        move.from = i ? p0 : from;
        move.to = i + 1 == parts ? to : p1;
        out.push_back(move);
    }
}

} // namespace

std::vector<PathMove> parseProgram(const QString& text) {
    static constexpr ctll::fixed_string wordPattern{R"(([A-Za-z])[ \t]*([\+\-]?(?:\d+\.?\d*|\.\d+)))"};

    std::vector<PathMove> result;
    QVector3D pos{};
    int motion{-1}; // модальный код перемещения: 0..3, 73, 81..83, -1 — не задан
    // Цикл сверления: слова держатся до G80, высота начала -- с первой строки.
    double cycleR{}, cycleZ{}, cycleQ{}, cycleTop{};
    bool cycleToTop{true};
    int plane{};
    bool absolute{true};
    bool absoluteArcCenter{};
    double unit{1.}; // G20 — дюймы
    double feed{};   // модальная подача, мм/мин
    double power{-1.0}; // модальное S; -1 -- ещё не встречалось
    bool spindle{true}; // M5 гасит, M3/M4 возвращают
    size_t powered{};   // скольким ходам мощность уже проставлена
    // Слово S действует на ход своей строки, где бы в ней ни стояло: мощность
    // ходам ставится, когда строка разобрана целиком.
    auto markPower = [&] {
        for(; powered < result.size(); ++powered) result[powered].power = float(spindle ? power : std::min(power, 0.0));
    };

    const auto lines = text.split(u'\n');
    for(int lineNo{}; lineNo < lines.size(); ++lineNo) {
        markPower();
        QString line = lines[lineNo];
        if(auto idx = line.indexOf(u';'); idx >= 0) line.truncate(idx);
        while(true) { // скобочные комментарии
            auto beg = line.indexOf(u'(');
            if(beg < 0) break;
            auto end = line.indexOf(u')', beg);
            line.remove(beg, (end < 0 ? line.size() : end + 1) - beg);
        }
        if(line.isEmpty()) continue;

        std::optional<double> word[GcvWordCount];
        bool hasMotionWord{};
        bool machineCoords{}; // G53 -- только на этот кадр
        bool dwell{};         // G4 -- пауза, длительность в P

        std::u16string_view data{line};
        for(auto [whole, letter, number]: ctre::search_all<wordPattern>(data)) {
            char16_t code = *letter.data();
            if(code >= u'a') code -= u'a' - u'A';
            const double value = QStringView{number.data(), qsizetype(number.size())}.toDouble();
            auto set = [&](GcvWord w) { word[w] = value, hasMotionWord = true; };
            switch(code) {
            case u'G':
                switch(qRound(value * 10)) { // десятые нужны для G90.1/G91.1
                case 0:
                case 10:
                case 20:
                case 30 : motion = qRound(value); break;
                case 40 : dwell = true; break;
                case 730:
                case 810:
                case 820:
                case 830:
                    if(motion < 73) cycleTop = pos.z(), cycleQ = 0.0;
                    motion = qRound(value);
                    break;
                case 800: motion = -1; break;
                case 980: cycleToTop = true; break;
                case 990: cycleToTop = false; break;
                case 170: plane = 0; break;
                case 180: plane = 1; break;
                case 190: plane = 2; break;
                case 200: unit = 25.4; break;
                case 210: unit = 1.; break;
                case 530: machineCoords = true; break;
                case 900: absolute = true; break;
                case 901: absoluteArcCenter = true; break;
                case 910: absolute = false; break;
                case 911: absoluteArcCenter = false; break;
                }
                break;
            case u'X': set(GcvX); break;
            case u'Y': set(GcvY); break;
            case u'Z': set(GcvZ); break;
            case u'I': set(GcvI); break;
            case u'J': set(GcvJ); break;
            case u'K': set(GcvK); break;
            case u'R': set(GcvR); break;
            case u'P': word[GcvP] = value; break;
            case u'Q': word[GcvQ] = value; break;
            case u'F': feed = value * unit; break;
            case u'S': power = value; break;
            case u'M':
                if(const int code = qRound(value); code == 3 || code == 4) spindle = true;
                else if(code == 5) spindle = false;
                break;
            default  : break; // N, T — на геометрию не влияют
            }
        }

        // Пауза стоит на месте: её время достаётся перемещению перед ней.
        if(dwell) {
            if(!result.empty() && word[GcvP]) result.back().dwell += float(std::max(0.0, *word[GcvP]));
            continue;
        }

        // Где нуль станка относительно детали, просмотр не знает: такое
        // перемещение не рисуем, а позицию считаем прежней.
        if(motion < 0 || !hasMotionWord || machineCoords) continue;

        QVector3D target = pos;
        for(int axis{}; axis < 3; ++axis)
            if(word[axis])
                target[axis] = float(absolute ? *word[axis] * unit : pos[axis] + *word[axis] * unit);

        if(motion < 2) { // G0/G1
            if(target != pos)
                result.push_back(PathMove{
                    .from{pos},
                    .to{target},
                    .feed{float(feed)},
                    .lineNo{lineNo},
                    .rapid{motion == 0},
                });
            pos = target;
            continue;
        }

        if(motion >= 73) { // цикл сверления
            const double base = absolute ? 0.0 : pos.z();
            if(word[GcvR]) cycleR = base + *word[GcvR] * unit;
            if(word[GcvZ]) cycleZ = (absolute ? 0.0 : cycleR) + *word[GcvZ] * unit;
            if(word[GcvQ]) cycleQ = std::abs(*word[GcvQ] * unit);
            auto go = [&](QVector3D to, bool rapid) {
                if(to != pos) result.push_back(PathMove{.from{pos}, .to{to}, .feed{float(feed)}, .lineNo{lineNo}, .rapid{rapid}});
                pos = to;
            };
            auto atHeight = [&](double z) { return QVector3D{target.x(), target.y(), float(z)}; };
            go(atHeight(std::max<double>(pos.z(), cycleR)), true);
            go(atHeight(cycleR), true);
            // Подъёмы между проходами: ломка стружки почти на месте, G83 -- до R.
            // Сотни проходов в отверстии бывают только у опечатки.
            const bool pecks = motion != 81 && motion != 82 && cycleQ > 0.0 && (cycleR - cycleZ) / cycleQ < 1000.0;
            for(double z = cycleR - cycleQ; pecks && z > cycleZ; z -= cycleQ) {
                go(atHeight(z), false);
                go(atHeight(motion == 83 ? cycleR : z + 0.1), true);
            }
            go(atHeight(cycleZ), false);
            go(atHeight(cycleToTop ? std::max(cycleTop, cycleR) : cycleR), true);
            continue;
        }

        const auto& pl = arcPlanes[plane];
        QVector3D center;
        bool hasCenter{};
        if(word[GcvI + pl.a0] || word[GcvI + pl.a1]) {
            const double off0 = word[GcvI + pl.a0].value_or(0.) * unit;
            const double off1 = word[GcvI + pl.a1].value_or(0.) * unit;
            center = pos;
            center[pl.a0] = float(absoluteArcCenter ? off0 : pos[pl.a0] + off0);
            center[pl.a1] = float(absoluteArcCenter ? off1 : pos[pl.a1] + off1);
            hasCenter = true;
        } else if(word[GcvR]) {
            const double radius = *word[GcvR] * unit;
            const double d0 = target[pl.a0] - pos[pl.a0];
            const double d1 = target[pl.a1] - pos[pl.a1];
            const double chord = std::hypot(d0, d1);
            const double h2 = radius * radius - chord * chord / 4.;
            if(chord > 1e-9 && h2 >= 0.) {
                // Знак: R > 0 — меньшая дуга, R < 0 — большая.
                const double sign = ((motion == 2) == (radius > 0.)) ? -1. : 1.;
                const double h = std::sqrt(h2);
                center = pos;
                center[pl.a0] = float((pos[pl.a0] + target[pl.a0]) / 2. + sign * h * -d1 / chord);
                center[pl.a1] = float((pos[pl.a1] + target[pl.a1]) / 2. + sign * h * d0 / chord);
                hasCenter = true;
            }
        }

        if(hasCenter)
            appendArc(result, pos, target, center, plane, motion == 3, std::clamp(int(word[GcvP].value_or(1.0)), 1, 1000), lineNo, float(feed));
        else if(target != pos) // дуга без центра — рисуем хордой
            result.push_back(PathMove{.from{pos}, .to{target}, .feed{float(feed)}, .lineNo{lineNo}});
        pos = target;
    }

    markPower();
    return result;
}

double moveLength(const PathMove& move) {
    if(!move.isArc()) return (move.to - move.from).length();
    const int an = arcPlanes[move.plane].an;
    return std::hypot(double(std::abs(move.sweep)) * move.radius, double(move.to[an] - move.from[an]));
}

double moveSeconds(const PathMove& move, double rapidFeed) {
    const double feed = move.rapid || move.feed <= 0.f ? rapidFeed : move.feed;
    return (feed > 0.0 ? moveLength(move) / feed * 60.0 : 0.0) + move.dwell;
}

} // namespace GCode
