// Проверка готовых УП по проекту, из которого они записаны: не едет ли фреза
// сквозь материал, который трогать не должна.
//
//   gcode_check [--skew=<градусы>] [--quiet] проект.g2g каталог
//
// Текст УП проигрывается движение за движением и сверяется с путями проекта
// (gcp.toolPathss), разложенными так же, как их раскладывает программа: тайлы,
// зеркало нижней стороны, ноль. Скриптам программа проверки не верит: ни их
// кода, ни File здесь нет, только Geo.
//
// Диалект -- grbl и grblHAL: G0..G3 с I/J (и P у grblHAL), циклы G73/G81.
//
// Код возврата: 0 -- чисто, 1 -- есть замечания, 2 -- неверный вызов.

#include "geo/parallel.h"
#include "geo/polyline.h"
#include "geo/util.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <optional>
#include <ranges>
#include <set>
#include <unordered_map>

using namespace Qt::StringLiterals;
namespace r = std::ranges;

namespace {

constexpr double pi = std::numbers::pi;
constexpr double tolerance = 0.02; // мм: вывод, хорды проверки и допуск перекоса вместе
constexpr double chordTolerance = 0.002;

// Знаки поста: Tool::Type, GCode::SideOfMilling.
enum ToolType { Drill, EndMill, Engraver, Laser, ThreadMill };
enum Side { On, Outer, Inner };

using Points = std::vector<QPointF>;

double length(QPointF p) { return std::hypot(p.x(), p.y()); }

Points flatten(const Geo::Polyline& path) {
    Points points;
    if(path.empty()) return points;
    points.emplace_back(path.front());
    for(auto&& [from, to]: Geo::segments(path)) {
        if(const auto arc = Geo::arcOf(from, to, from.bulge)) {
            const double step = 2.0 * std::acos(std::max(0.0, 1.0 - chordTolerance / std::max(arc->radius, chordTolerance)));
            const int parts = std::max(1, int(std::ceil(std::abs(arc->theta) / std::max(step, 1e-3))));
            for(int i = 1; i < parts; ++i) points.push_back(arc->pointAt(double(i) / parts));
        }
        points.emplace_back(to);
    }
    return points;
}

// Отрезки, разложенные по клеткам: ближайший из них не дальше reach().
class Segments {
public:
    explicit Segments(double reach)
        : reach_{std::max(reach, 0.05)} { }

    void add(const Points& points) {
        for(size_t i{}; i + 1 < points.size(); ++i) add(points[i], points[i + 1]);
        if(points.size() == 1) add(points.front(), points.front());
    }
    void add(QPointF a, QPointF b) {
        const int index = int(segments_.size());
        segments_.emplace_back(a, b);
        // Длинный отрезок режется по клеткам шагом, а не габаритом: у косой линии
        // через всю плату габарит -- вся плата.
        const int parts = std::max(1, int(std::ceil(length(b - a) / cell())));
        for(int i{}; i < parts; ++i) {
            const QPointF p = a + (b - a) * (double(i) / parts), q = a + (b - a) * (double(i + 1) / parts);
            for(int x = at(std::min(p.x(), q.x())); x <= at(std::max(p.x(), q.x())); ++x)
                for(int y = at(std::min(p.y(), q.y())); y <= at(std::max(p.y(), q.y())); ++y)
                    if(auto& list = cells_[key(x, y)]; list.empty() || list.back() != index) list.push_back(index);
        }
    }

    bool empty() const { return segments_.empty(); }
    double reach() const { return reach_; }

    double distance(QPointF p) const {
        double best = reach_;
        for(int x = at(p.x() - reach_); x <= at(p.x() + reach_); ++x)
            for(int y = at(p.y() - reach_); y <= at(p.y() + reach_); ++y)
                if(const auto it = cells_.find(key(x, y)); it != cells_.end())
                    for(int index: it->second) {
                        const auto [a, b] = segments_[index];
                        const QPointF ab = b - a, ap = p - a;
                        const double len2 = QPointF::dotProduct(ab, ab);
                        const double t = len2 > 0.0 ? std::clamp(QPointF::dotProduct(ap, ab) / len2, 0.0, 1.0) : 0.0;
                        best = std::min(best, length(ap - ab * t));
                    }
        return best;
    }

    // Чётность пересечений луча: внутри ли точка области с такими границами.
    bool encloses(QPointF p) const {
        bool inside{};
        for(auto [a, b]: segments_)
            if((a.y() > p.y()) != (b.y() > p.y())
                && p.x() < a.x() + (b.x() - a.x()) * (p.y() - a.y()) / (b.y() - a.y()))
                inside = !inside;
        return inside;
    }

private:
    double cell() const { return reach_; }
    int at(double v) const { return int(std::floor(v / cell())); }
    static quint64 key(int x, int y) { return quint64(quint32(x)) << 32 | quint32(y); }

    double reach_;
    std::vector<std::pair<QPointF, QPointF>> segments_;
    std::unordered_map<quint64, std::vector<int>> cells_;
};

// Движение: путь по XY и Z на нём, линейно по длине.
struct Move {
    int line{};
    bool rapid{};
    bool beam{}; // луч лазера включён, и мощность не ноль
    Points path; // не меньше двух точек, у врезания они совпадают
    double from{}, to{};
    bool level() const { return from == to; }
    bool vertical() const { return path.size() == 2 && path.front() == path.back(); }
};

struct Program {
    std::vector<Move> moves;
    QStringList errors;
};

// Группа кодов: два из одной группы в кадре прошивка не принимает. 0 -- не код
// или группа для наших программ не важна.
int modalGroup(char letter, int code10) {
    if(letter == 'M') {
        if(r::contains(std::array{30, 40, 50}, code10)) return 101;
        if(r::contains(std::array{70, 80, 90}, code10)) return 102;
        if(r::contains(std::array{0, 10, 20, 300}, code10)) return 103;
        return code10 == 60 ? 104 : 0;
    }
    if(letter != 'G') return 0;
    if(r::contains(std::array{0, 10, 20, 30, 730, 800, 810, 820, 830}, code10)) return 1;
    if(r::contains(std::array{40, 280, 300, 530}, code10)) return 2;
    if(r::contains(std::array{170, 180, 190}, code10)) return 3;
    if(r::contains(std::array{900, 910}, code10)) return 4;
    if(r::contains(std::array{930, 940, 950}, code10)) return 5;
    if(r::contains(std::array{200, 210}, code10)) return 6;
    if(r::contains(std::array{400, 410, 420}, code10)) return 7;
    if(r::contains(std::array{430, 431, 490}, code10)) return 8;
    if(r::contains(std::array{980, 990}, code10)) return 9;
    if(code10 >= 540 && code10 <= 593) return 10;
    return 0;
}

// skew -- наклон оси Y станка: УП с поправкой переводится туда, куда придёт
// станок, для которого она записана.
Program parse(const QString& text, double skew) {
    Program program;
    const double sin = std::sin(skew * pi / 180.0), cos = std::cos(skew * pi / 180.0);
    auto machine = [&](QPointF p) { return QPointF{p.x() + p.y() * sin, p.y() * cos}; };

    QPointF pos;
    double z{1000.0}, retract{}, bottom{}, peck{}, power{};
    int motion{-1};
    bool spindle{}, toInitial{true}, relative{};

    auto go = [&](int line, bool rapid, QPointF to, double zTo) {
        if(to == pos && zTo == z) return;
        program.moves.emplace_back(line, rapid, spindle && power > 0.0, Points{machine(pos), machine(to)}, z, zTo);
        pos = to, z = zTo;
    };

    const QStringList lines = text.split(u'\n');
    for(int n{}; n < lines.size(); ++n) {
        const int number = n + 1;
        static const QRegularExpression comments{u"\\([^)]*\\)|;.*"_s};
        const QString line = QString{lines[n]}.remove(comments);
        auto error = [&](const QString& what) { program.errors << u"строка %1: %2: %3"_s.arg(number).arg(what, lines[n]); };

        std::map<char, double> words;
        std::set<int> groups;
        bool machineCoords{}, dwell{}, motionless{};
        for(qsizetype i{}; i < line.size();) {
            const char letter = line[i].toUpper().toLatin1();
            if(letter < 'A' || letter > 'Z') {
                if(!line[i].isSpace()) error(u"непонятный знак"_s);
                ++i;
                continue;
            }
            qsizetype end = i + 1;
            while(end < line.size() && (line[end].isDigit() || line[end] == u'.' || line[end] == u'-' || line[end] == u'+' || line[end] == u' ')) ++end;
            bool ok{};
            const double value = QStringView{line}.sliced(i + 1, end - i - 1).trimmed().toDouble(&ok);
            i = end;
            if(!ok) {
                error(u"слово без числа"_s);
                continue;
            }
            if(const int group = modalGroup(letter, qRound(value * 10)); group && !groups.insert(group).second)
                error(u"два кода одной группы в кадре"_s);
            if(letter == 'G') {
                switch(qRound(value * 10)) {
                case 0  :
                case 10 :
                case 20 :
                case 30 :
                case 730:
                case 810: motion = qRound(value); break;
                case 800: motion = -1; break;
                case 40 : dwell = true; break;
                case 530: machineCoords = true; break;
                case 280:
                case 300: motionless = true; break;
                case 980: toInitial = true; break;
                case 990: toInitial = false; break;
                case 900: relative = false; break;
                case 910: relative = true; break;
                case 200: error(u"дюймы здесь не ожидаются"_s); break;
                default : break;
                }
            } else if(letter == 'M') {
                const int code = qRound(value);
                if(code == 3 || code == 4) spindle = true;
                if(code == 5) spindle = false;
            } else if(!words.emplace(letter, value).second)
                error(u"слово повторяется в кадре"_s);
        }
        if(words.contains('S')) power = words['S'];
        if(dwell || machineCoords || motionless) continue;
        if(relative && (words.contains('X') || words.contains('Y') || words.contains('Z')))
            error(u"относительные координаты здесь не ожидаются"_s);

        auto get = [&](char letter) -> std::optional<double> {
            const auto it = words.find(letter);
            return it == words.end() ? std::nullopt : std::optional{it->second};
        };
        const bool hasXY = get('X') || get('Y'), hasZ = get('Z').has_value();
        const QPointF to{get('X').value_or(pos.x()), get('Y').value_or(pos.y())};
        const double zTo = get('Z').value_or(z);
        const bool offsets = get('I') || get('J');

        if(motion == 0 || motion == 1) {
            if(offsets || get('R')) error(u"слова дуги у прямой"_s);
            if(hasXY || hasZ) go(number, motion == 0, to, zTo);
        } else if(motion == 2 || motion == 3) {
            if(!offsets) {
                if(hasXY || hasZ) error(u"дуга без I и J"_s);
                continue;
            }
            if(!hasXY) error(u"дуга без X и Y"_s);
            const QPointF center = pos + QPointF{get('I').value_or(0.0), get('J').value_or(0.0)};
            // Проверка прошивки: 0,5 мм либо 0,005 мм и 0,1 % радиуса.
            const double r0 = length(pos - center), r1 = length(to - center), diff = std::abs(r1 - r0);
            if(diff > 0.5 || (diff > 0.005 && diff > 0.001 * r0))
                error(u"радиусы концов дуги расходятся на %1 мм"_s.arg(diff));
            const double turns = get('P').value_or(1.0);
            if(turns < 1.0 || turns != std::floor(turns)) error(u"P у дуги -- целое число витков"_s);
            const auto dir = motion == 3 ? Geo::Vertex::Ccw : Geo::Vertex::Cw;
            const double sweep = Geo::arcSweep(pos, to, center, dir) + double(dir) * 2.0 * pi * (turns - 1.0);
            const double step = 2.0 * std::acos(std::max(0.0, 1.0 - chordTolerance / std::max(r0, chordTolerance)));
            const int parts = std::max(2, int(std::ceil(std::abs(sweep) / std::max(step, 1e-3))));
            Move move{number, false, spindle && power > 0.0, {}, z, zTo};
            const QPointF arm = pos - center;
            for(int i{}; i < parts; ++i) {
                const double a = sweep * i / parts, c = std::cos(a), s = std::sin(a);
                move.path.push_back(machine(center + QPointF{arm.x() * c - arm.y() * s, arm.x() * s + arm.y() * c}));
            }
            move.path.push_back(machine(to));
            program.moves.push_back(std::move(move));
            pos = to, z = zTo;
        } else if(motion == 73 || motion == 81) {
            if(!hasXY && !hasZ) continue;
            if(get('R')) retract = *get('R');
            if(get('Z')) bottom = *get('Z');
            if(get('Q')) peck = *get('Q');
            if(retract < bottom) error(u"R ниже Z"_s);
            if(motion == 73 && peck <= 0.0) error(u"G73 без Q"_s);
            const double back = toInitial ? std::max(z, retract) : retract;
            if(z < retract) go(number, true, pos, retract);
            go(number, true, to, z);
            go(number, true, to, retract);
            for(double depth = retract; depth > bottom;) {
                depth = motion == 81 || peck <= 0.0 ? bottom : std::max(bottom, depth - peck);
                go(number, false, to, depth);
                if(depth > bottom) go(number, true, to, depth + 0.1); // $28
            }
            go(number, true, to, back);
        } else if(hasXY || hasZ || offsets)
            error(u"перемещение без кода движения"_s);
    }
    return program;
}

QPointF point(const QJsonValue& value) { return {value[0].toDouble(), value[1].toDouble()}; }

Geo::Polyline polyline(const QJsonValue& json) {
    Geo::Polyline path;
    path.closed = json["c"_L1].toBool();
    for(const auto& v: json["v"_L1].toArray())
        path.emplace_back(point(v), v[2].toDouble());
    return path;
}

struct Tile {
    QPointF offset;
    std::optional<double> mirror; // сумма X штифтов
    QPointF zero;

    Points map(Points points) const {
        for(QPointF& p: points) {
            p += offset;
            if(mirror) p.rx() = *mirror - p.x();
            p -= zero;
        }
        return points;
    }
};

struct Job {
    QString name, type;
    Program program;
    double diameter{}, depth{}, threadLead{}; // threadLead -- ход винта, у левой резьбы отрицательный
    int toolType{}, side{};
    bool trimming{}, slots_{};
    std::vector<Points> paths;       // пути одного экземпляра, как в проекте
    std::vector<Geo::Polyline> marks; // они же с дугами: у резьбы это тройки точек
    std::vector<Points> walls;       // границы исходной области
    std::vector<Points> cores;       // тела меди, по которым фреза не ходит
    std::vector<Tile> tiles;
    QByteArray source; // из каких элементов посчитано
    // Мосты: центры, верх перемычки, отход траектории от центра. Середина
    // перемычки не ниже половины: в углу контура горка острая, и вершина её не
    // напротив центра.
    Points bridges;
    double tabTop{}, bridgeOffset{};

    QStringList report;
    int found{};

    void note(const QString& what) {
        ++found;
        if(report.size() < 5) report << what;
    }
    void check();
    void checkThread();
    void checkLaser();
    void checkMilling();
};

QString text(QPointF p) { return u"(%1, %2)"_s.arg(p.x(), 0, 'f', 3).arg(p.y(), 0, 'f', 3); }

// Точки движения с шагом не больше step и Z в них.
template <class Func>
void sample(const Move& move, double step, Func&& func) {
    double total{};
    for(size_t i{}; i + 1 < move.path.size(); ++i) total += length(move.path[i + 1] - move.path[i]);
    double passed{};
    func(move.path.front(), move.from);
    for(size_t i{}; i + 1 < move.path.size(); ++i) {
        const QPointF a = move.path[i], b = move.path[i + 1];
        const double len = length(b - a);
        const int parts = std::max(1, int(std::ceil(len / step)));
        for(int k = 1; k <= parts; ++k) {
            const double t = total > 0.0 ? (passed + len * k / parts) / total : 1.0;
            func(a + (b - a) * (double(k) / parts), std::lerp(move.from, move.to, t));
        }
        passed += len;
    }
}

void Job::check() {
    for(const QString& error: program.errors) note(error);
    if(program.moves.empty()) return note(u"в УП нет движений"_s);
    if(type == u"Threading"_s) return checkThread();
    if(toolType == Laser) return checkLaser();
    checkMilling();
}

void Job::checkLaser() {
    Segments plan{0.2};
    for(const Tile& tile: tiles)
        for(const Points& path: paths) plan.add(tile.map(path));
    for(const Move& move: program.moves) {
        if(move.rapid || !move.beam) continue;
        double worst{};
        QPointF where;
        sample(move, 0.1, [&](QPointF p, double) {
            if(const double d = plan.distance(p); d > worst) worst = d, where = p;
        });
        if(worst > tolerance) note(u"строка %1: луч включён вне пути, %2 мм в %3"_s.arg(move.line).arg(worst, 0, 'f', 3).arg(text(where)));
    }
}

void Job::checkMilling() {
    const double radius = diameter * 0.5;
    Segments plan{radius + 0.1}, wall{radius + 0.1}, core{0.2};
    Points holes, tabs;
    for(const Tile& tile: tiles) {
        for(const Points& path: paths) {
            const Points mapped = tile.map(path);
            if(type == u"Drilling"_s && !slots_)
                for(QPointF p: mapped) plan.add(p, p), holes.push_back(p);
            else
                plan.add(mapped);
        }
        for(const Points& path: walls) wall.add(tile.map(path));
        for(const Points& path: cores) core.add(tile.map(path));
        tabs.append_range(tile.map(bridges));
    }

    // Фреза в точке p лежит в том, что выбирают пути: круг её следа покрыт.
    auto covered = [&](QPointF p) {
        if(plan.distance(p) <= tolerance) return true;
        for(const double r: {0.0, 0.5, 1.0})
            for(int i{}; i < (r > 0.0 ? 32 : 1); ++i) {
                const double a = 2.0 * pi * i / 32;
                if(plan.distance(p + QPointF{std::cos(a), std::sin(a)} * (radius * r)) > radius + tolerance) return false;
            }
        return true;
    };

    const double step = std::clamp(radius * 0.25, 0.02, 0.2);
    std::map<std::pair<qint64, qint64>, double> plunged; // где вертикально уже были -- и до какой глубины
    auto key = [](QPointF p) { return std::pair{qRound64(p.x() * 1000.0), qRound64(p.y() * 1000.0)}; };
    double deepest{};
    Segments bottom{0.1};

    for(const Move& move: program.moves) {
        const double low = std::min(move.from, move.to);
        if(move.vertical()) {
            const QPointF p = move.path.front();
            if(move.to < -1e-6 && move.to < move.from) {
                const auto it = plunged.find(key(p));
                if(move.rapid && (it == plunged.end() || it->second > move.to + 1e-6))
                    note(u"строка %1: быстрое опускание в невыбранное, Z%2 в %3"_s.arg(move.line).arg(move.to).arg(text(p)));
                if(!covered(p)) note(u"строка %1: врезание вне пути в %2"_s.arg(move.line).arg(text(p)));
                double& z = plunged.try_emplace(key(p), move.to).first->second;
                z = std::min(z, move.to);
            }
        } else if(move.rapid) {
            if(low <= 1e-6) note(u"строка %1: быстрый ход по XY на Z%2"_s.arg(move.line).arg(low));
        } else if(low < -1e-6) {
            bool reported{};
            sample(move, step, [&](QPointF p, double z) {
                if(z >= -1e-6 || reported) return;
                if(!covered(p)) {
                    note(u"строка %1: рабочий ход вне пути, Z%2, в %3"_s.arg(move.line).arg(z).arg(text(p)));
                    reported = true;
                } else if(!trimming && !wall.empty() && wall.distance(p) < radius - tolerance) {
                    note(u"строка %1: задета стенка на %2 мм, в %3"_s.arg(move.line).arg(radius - wall.distance(p), 0, 'f', 3).arg(text(p)));
                    reported = true;
                } else
                    for(QPointF center: tabs) {
                        const double half = std::sqrt(std::max(0.0, std::pow(length(p - center), 2) - bridgeOffset * bridgeOffset));
                        if(length(p - center) < bridgeOffset + 0.05 && z < (tabTop - depth) * 0.5 && half < 0.05) {
                            note(u"строка %1: срезан мост, Z%2, в %3"_s.arg(move.line).arg(z).arg(text(p)));
                            reported = true;
                            break;
                        }
                    }
            });
            // Вороной и терморазгрузки ведут фрезу между телами меди. Щель бывает
            // у́же фрезы, но ось её на меди не бывает никогда.
            if(!core.empty()) sample(move, step, [&](QPointF p, double) {
                if(reported || !core.encloses(p) || core.distance(p) <= tolerance) return;
                note(u"строка %1: ось фрезы в меди, в %2"_s.arg(move.line).arg(text(p)));
                reported = true;
            });
            // Сторону границы достаточно проверить в одной точке: сама граница
            // под фрезу не попадает.
            if(!reported && !wall.empty() && wall.encloses(move.path.front()) != (side == Inner))
                note(u"строка %1: фреза не с той стороны границы, в %2"_s.arg(move.line).arg(text(move.path.front())));
        }
        if(low < deepest) deepest = low;
        if(!move.rapid && low <= -depth + 1e-3) bottom.add(move.path);
    }
    if(deepest < -depth - 1e-3) note(u"глубина %1 больше заданной %2"_s.arg(-deepest).arg(depth));

    // Пройдено ли всё заданное -- на полную глубину. С мостами дно неполное.
    if(tabs.empty()) {
        int missed{};
        QPointF where;
        for(const Tile& tile: tiles)
            for(const Points& path: paths)
                for(QPointF p: tile.map(path))
                    if(bottom.distance(p) > tolerance) ++missed, where = p;
        if(missed) note(u"не пройдено точек пути на полную глубину: %1, например %2"_s.arg(missed).arg(text(where)));
    }
}

// Резьба: внутри свободно просверленное отверстие, снаружи -- всё вокруг стержня.
void Job::checkThread() {
    struct Mark {
        QPointF center;
        double outer, inner; // номинальный радиус и радиус отверстия (впадин)
    };
    std::vector<Mark> all;
    for(const Tile& tile: tiles)
        for(const Geo::Polyline& mark: marks) {
            if(mark.size() < 3) continue;
            const double outer = length(QPointF{mark[1]} - QPointF{mark[0]}), inner = length(QPointF{mark[2]} - QPointF{mark[0]});
            all.emplace_back(tile.map({mark[0]}).front(), outer, inner);
        }
    const double radius = diameter * 0.5;

    // Винт: подъём на оборот против часовой -- ход. Не точный -- винт не ввернётся,
    // с другим знаком -- резьба не та. Меряется заход целиком: с перекосом осей
    // виток пишется половинами, и углы у них разные.
    auto helical = [](const Move& move) { return !move.rapid && !move.level() && !move.vertical(); };
    for(auto from = program.moves.begin(); (from = std::ranges::find_if(from, program.moves.end(), helical)) != program.moves.end();) {
        const auto to = std::ranges::find_if_not(from, program.moves.end(), helical);
        const auto it = std::ranges::min_element(all, {}, [&](const Mark& m) { return length(from->path.front() - m.center); });
        if(it == all.end()) break;
        double angle{};
        for(const Move& move: std::ranges::subrange{from, to})
            for(size_t i{1}; i < move.path.size(); ++i) {
                const QPointF a = move.path[i - 1] - it->center, b = move.path[i] - it->center;
                angle += std::atan2(a.x() * b.y() - a.y() * b.x(), a.x() * b.x() + a.y() * b.y());
            }
        const double turns = angle / (2.0 * pi), lead = std::abs(turns) > 0.5 ? (std::prev(to)->to - from->from) / turns : 0.0;
        if(std::abs(lead - threadLead) > 5e-4)
            note(u"строка %1: ход винта %2 вместо %3"_s.arg(from->line).arg(lead, 0, 'f', 4).arg(threadLead, 0, 'f', 4));
        from = to;
    }

    for(const Move& move: program.moves) {
        if(std::min(move.from, move.to) >= -1e-6) continue;
        // Чья это строка: у витка середина -- ось, а подвод к одному стержню
        // может быть так же близок и к соседнему.
        QPointF middle;
        for(QPointF p: move.path) middle += p / double(move.path.size());
        const auto it = std::ranges::min_element(all, {}, [&](const Mark& m) { return length(middle - m.center); });
        if(it == all.end()) return note(u"резьба без отметок"_s);
        const double start = length(move.path.front() - it->center), end = length(move.path.back() - it->center);
        const bool inside = side == Inner;
        if(move.vertical()) {
            // Спуск и подъём -- только в свободном месте.
            if(inside ? start + radius > it->inner + tolerance : start - radius < it->outer - tolerance)
                note(u"строка %1: ход по Z в материале, в %2"_s.arg(move.line).arg(text(move.path.front())));
        } else if(move.rapid) {
            // Быстро -- только от резьбы: на ось или наружу.
            if(inside ? end > start + 1e-6 : end < start - 1e-6)
                note(u"строка %1: быстрый ход к резьбе, в %2"_s.arg(move.line).arg(text(move.path.back())));
        } else {
            double least = 1e9, most{};
            sample(move, 0.1, [&](QPointF p, double) {
                const double r = length(p - it->center);
                least = std::min(least, r), most = std::max(most, r);
            });
            if(inside ? most + radius > it->outer + tolerance : least - radius < it->inner - tolerance)
                note(u"строка %1: резьба глубже профиля"_s.arg(move.line));
        }
    }
}

std::vector<Job> load(const QString& project, const QString& dir, double skew, QString& error) {
    QFile file{project};
    if(!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return {};
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const QJsonObject header = root["ggeasy"_L1].toObject();
    const QPointF zero = point(header["zero"_L1]);
    double minX = 1e18, maxX = -1e18;
    for(const auto& pin: header["pins"_L1].toArray()) minX = std::min(minX, point(pin).x()), maxX = std::max(maxX, point(pin).x());
    if(minX > maxX) minX = maxX = 0.0;

    std::map<QString, QString> programs;
    for(const QFileInfo& info: QDir{dir}.entryInfoList(QDir::Files)) programs[info.completeBaseName()] = info.filePath();

    std::vector<Job> jobs;
    for(const auto& item: root["files"_L1].toArray()) {
        const QJsonValue gcp = item["gcp"_L1];
        if(!gcp.isObject()) continue;
        const QJsonValue params = gcp["params"_L1];
        auto number = [&](QLatin1StringView name) {
            const QJsonValue v = params[name];
            return v["f"_L1].isDouble() ? v["f"_L1].toDouble() : v["i"_L1].toDouble();
        };
        auto has = [&](QLatin1StringView name) { return params[name].isObject(); };

        Job job;
        job.name = QFileInfo{item["name"_L1].toString()}.fileName();
        job.type = item["type"_L1].toString();
        const auto it = programs.find(job.name);
        if(it == programs.end()) {
            job.note(u"нет файла УП"_s);
            jobs.push_back(std::move(job));
            continue;
        }
        QFile text{it->second};
        if(!text.open(QIODevice::ReadOnly)) continue;
        job.program = parse(QString::fromUtf8(text.readAll()), skew);
        programs.erase(it);

        const QJsonArray tools = gcp["tools"_L1].toArray();
        const QJsonValue tool = tools[std::clamp<qsizetype>(qsizetype(number("MultiToolIndex"_L1)), 0, std::max<qsizetype>(tools.size() - 1, 0))]["data"_L1];
        const double angle = tool["angle"_L1].toDouble();
        job.toolType = tool["type"_L1].toInt();
        job.diameter = tool["diameter"_L1].toDouble();
        job.depth = number("Depth"_L1);
        if(job.toolType == Engraver && angle > 0.0 && angle < 180.0)
            job.diameter += 2.0 * job.depth * std::tan(angle * 0.5 * pi / 180.0);
        if(job.toolType == Drill && angle > 0.0 && angle < 180.0)
            job.depth += job.diameter * 0.5 * std::tan((180.0 - angle) * 0.5 * pi / 180.0);
        job.side = int(number("Side"_L1));
        job.threadLead = tool["passDepth"_L1].toDouble() * std::max(1.0, number("Starts"_L1)) * (number("LeftHand"_L1) != 0.0 ? -1.0 : 1.0);
        job.slots_ = number("SlotMilling"_L1) != 0.0;
        // Отверстия, которые сверловка фрезерует, -- по ходу фрезы тот же профиль
        // или карман, и проверяются как они.
        if(const int milling = int(number("HoleMilling"_L1)); job.type == u"Drilling"_s && milling)
            job.type = milling == 2 ? u"PocketOffset"_s : u"Profile"_s;
        // Программная обработка хранит областью то, что сценарий назвал снятым;
        // стенки ей, как и карману, даёт соседняя УП из того же выделенного.
        if(job.type == u"Toolpath"_s) job.type = u"PocketOffset"_s;
        job.trimming = number("TrimmingCorners"_L1) != 0.0;

        for(const auto& group: gcp["toolPathss"_L1].toArray())
            for(const auto& path: group.toArray()) {
                job.marks.push_back(polyline(path));
                job.paths.push_back(flatten(job.marks.back()));
            }
        // Стенки есть у видов, где сторона задана областью; подрезка углов заходит
        // за них по самому своему смыслу. Карман (PocketOffset) хранит вместо исходной
        // области выбранную -- ему границы даёт соседняя УП из того же (см. ниже).
        job.source = QJsonDocument{QJsonArray{params["GrItems"_L1]}}.toJson(QJsonDocument::Compact);
        // «Авто»: выделенное у всех глубин одно, а стенки свои.
        if(!params["DepthAuto"_L1].isUndefined()) job.source += QByteArray::number(number("Depth"_L1));
        const bool walled = job.type == u"Profile"_s || job.type == u"PocketRaster"_s || job.type == u"CrossHatch"_s;
        auto contours = [&gcp](std::vector<Points>& to) {
            for(const auto& body: gcp["closedCurves"_L1].toArray()) {
                to.push_back(flatten(polyline(body["o"_L1])));
                for(const auto& hole: body["h"_L1].toArray()) to.push_back(flatten(polyline(hole)));
            }
        };
        if(walled && job.side != On) contours(job.walls);
        // Вороной с шириной тоже хранит выбранную область.
        if(job.type == u"Thermal"_s || (job.type == u"Voronoi"_s && number("Width"_L1) < job.diameter)) contours(job.cores);
        if(has("BridgeLen"_L1) && has("BridgeHeight"_L1)) {
            for(const auto& group: gcp["supportCurvess"_L1].toArray())
                for(const auto& path: group.toArray())
                    for(const Geo::Vertex& v: polyline(path)) job.bridges.push_back(v);
            job.tabTop = std::min(0.0, number("BridgeHeight"_L1) - job.depth);
            job.bridgeOffset = job.side == On ? 0.0 : job.diameter * 0.5;
        }

        const QJsonValue tailing = header["tailing"_L1], rect = header["workRect"_L1];
        const bool single = number("NotTile"_L1) != 0.0;
        for(int x{}; x < (single ? 1 : std::max(1, tailing["stepsX"_L1].toInt())); ++x)
            for(int y{}; y < (single ? 1 : std::max(1, tailing["stepsY"_L1].toInt())); ++y)
                job.tiles.emplace_back(
                    QPointF{(rect[2].toDouble() + tailing["spacingX"_L1].toDouble()) * x, (rect[3].toDouble() + tailing["spacingY"_L1].toDouble()) * y},
                    item["side"_L1].toInt() ? std::optional{minX + maxX} : std::nullopt, zero);
        jobs.push_back(std::move(job));
    }
    for(Job& job: jobs) {
        if(job.type == u"Voronoi"_s && job.cores.empty()) {
            const auto it = std::ranges::find_if(jobs, [&job](const Job& other) { return other.type == job.type && !other.cores.empty() && other.source == job.source; });
            if(it != jobs.end()) job.cores = it->cores;
        }
        if(job.type != u"PocketOffset"_s || job.side == On || job.source == "[null]") continue;
        const auto it = std::ranges::find_if(jobs, [&job](const Job& other) { return other.type != job.type && !other.walls.empty() && other.source == job.source; });
        if(it != jobs.end()) job.walls = it->walls;
    }
    if(jobs.empty()) error = u"в проекте нет УП"_s;
    return jobs;
}

} // namespace

int main(int argc, char** argv) {
    QTextStream out{stdout};
    double skew{};
    bool quiet{};
    QStringList names;
    for(int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if(arg.startsWith("--skew="_L1)) skew = arg.sliced(7).toDouble();
        else if(arg == "--quiet"_L1) quiet = true;
        else names << arg;
    }
    if(names.size() != 2) {
        out << "gcode_check [--skew=<градусы>] [--quiet] проект.g2g каталог\n";
        return 2;
    }
    QString error;
    std::vector<Job> jobs = load(names[0], names[1], skew, error);
    if(jobs.empty()) {
        out << error << '\n';
        return 2;
    }
    Geo::parallelFor(jobs.size(), [&](size_t i) {
        if(!jobs[i].found) jobs[i].check();
    });

    int bad{}, moves{};
    for(const Job& job: jobs) {
        moves += int(job.program.moves.size());
        if(job.found) {
            ++bad;
            out << "ЗАМЕЧАНИЯ " << job.name << " [" << job.type << "]: " << job.found << '\n';
            for(const QString& line: job.report) out << "    " << line << '\n';
        } else if(!quiet)
            out << "чисто     " << job.name << " [" << job.type << "] движений " << job.program.moves.size() << '\n';
    }
    out << "УП " << jobs.size() << ", движений " << moves << ", с замечаниями " << bad << '\n';
    return bad ? 1 : 0;
}
