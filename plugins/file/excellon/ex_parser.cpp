/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "ex_parser.h"
#include "ex_file.h"

#include "geo/cancel.h"

#include <ctre.hpp>

#include <QFile>
#include <QRegularExpression>
#include <cmath>

#include "abstract_fileplugin.h"
#include "utils.h"

namespace Excellon {

Parser::Parser(AbstractFilePlugin* const afp)
    : afp{afp} {
}

AbstractFile* Parser::parseFile(const QString& fileName) {
    QFile file_{fileName};
    if(!file_.open(QFile::ReadOnly | QFile::Text)) {
        emit afp->fileError(fileName, file_.errorString());
        return nullptr;
    }

    file = new File;
    holesizeOrder_ = false;
    incremental_ = false;
    unitsExplicit_ = false;
    zerosExplicit_ = false;
    file->setFileName(fileName);
    state_.reset(&file->format_);

    QTextStream in{&file_};
    in.setAutoDetectUnicode(true);

    // Строки вычитываются целиком заранее: окну прогресса нужен их общий счёт,
    // а по одной, как раньше, он неизвестен до самого конца разбора.
    QString line;
    while(in.readLineInto(&line))
        file->lines().push_back(line);

    // Ключ прогресса -- ПОЛНЫЙ путь: по нему окно находит свою строку, а
    // короткое имя не уникально (два pth.drl из разных папок делили бы одну).
    emit afp->fileProgress(file->name(), static_cast<int>(file->lines().size()), 0);

    try {
        for(int lineNum{}; const QString& line: file->lines()) {
            if(!(++lineNum % 1000)) {
                emit afp->fileProgress(file->name(), 0, lineNum);
                // Отклик на кнопку отмены -- та же тысяча строк, что и у
                // прогресса: чаще незачем, а проверка не бесплатна.
                Geo::checkCancelled();
            }
            if(line == u"%"_s) continue;
            if(parseComment(line)) continue;
            if(parseFormat(line)) continue;
            if(parseTCode(line)) continue;
            if(parseGCode(line)) continue;
            if(parseMCode(line)) continue;
            if(parseRepeat(line)) continue;
            if(parseSlot(line)) continue;
            if(parsePos(line)) continue;
            qWarning() << u"Excellon unparsed:"_s << line;
        }
    } catch(const Geo::Cancelled&) {
        // Отмена пользователем -- не ошибка: ни в лог, ни в диалог ошибок.
        // Сигналы шлёт AbstractFilePlugin::parseFileTask, туда и пробрасываем.
        // Ловим ДО std::exception: Cancelled от него наследуется и иначе уехал
        // бы в общий обработчик ошибок.
        delete file;
        file = nullptr;
        throw;
    } catch(const QString& errStr) {
        qWarning() << u"exeption Q:"_s << errStr;
        emit afp->fileError({}, file->shortName() + u'\n' + errStr);
        delete file;
        return file = nullptr;
    } catch(const std::exception& e) {
        qWarning() << u"exeption E:"_s << e.what();
        emit afp->fileError({}, file->shortName() + u'\n' + QString::fromUtf8(e.what()));
        delete file;
        return file = nullptr;
    } catch(...) {
        QString errStr{u"%1: %2"_s.arg(errno).arg(QString::fromLocal8Bit(strerror(errno)))};
        qWarning() << u"exeption S:"_s << errStr;
        emit afp->fileError({}, file->shortName() + u'\n' + errStr);
        delete file;
        return file = nullptr;
    }

    if(file->isEmpty()) {
        delete file;
        file = nullptr;
    } else {
        emit afp->fileReady(file);
    }
    return file;
}

bool Parser::parseComment(QString line) {
    if(line.startsWith(u';')) {
        line = line.toUpper();
        if(auto [match, comment]
            = ctre::match<R"(^;(.*)$)">(std::u16string_view{line});
            match) { // regexComment

            if(auto [matchTool, tool, diam, tail]
                = ctre::match<R"(\s*(?:HOLESIZE)\s*(\d+\.?\d*)\s*=\s*(\d+\.?\d*)(.*))">(comment);
                matchTool) { // tool
                const int tCode = static_cast<int>(CtreCapTo(tool).toDouble());
                if(!std::exchange(holesizeOrder_, true))
                    state_.toolId = tCode;
                // «;Holesize 1 = 32.000000 PLATED MILS»: единица -- слово в
                // строке, без него -- mil в дюймовом файле и мм в метрическом.
                // Хранится в мм: смена единиц в диалоге формата диаметр не трогает.
                static const QRegularExpression nonLetters{u"[^A-Z]+"_s};
                double scale = file->format_.unitMode == Inches ? 0.0254 : 1.0;
                for(const QString& word: CtreCapTo(tail).toString().split(nonLetters, Qt::SkipEmptyParts))
                    if(word == u"MIL"_s || word == u"MILS"_s) scale = 0.0254;
                    else if(word == u"MM"_s || word == u"METRIC"_s) scale = 1.0;
                    else if(word == u"IN"_s || word == u"INCH"_s || word == u"INCHES"_s) scale = 25.4;
                file->holesizeMm_[tCode] = CtreCapTo(diam).toDouble() * scale;
                file->tools_[tCode] = file->holesizeMm_[tCode]; // порядок для M00
            }

            // static constexpr ctll::fixed_string regexFormat(uR"(.*(?:FORMAT|format).*(\d).(\d))"};
            // fixed_string(u".*(?:FORMAT|format).*(\d).(\d)"};
            // if (auto [matchFormat, integer, decimal] = ctre::match<regexFormat>(comment); matchFormat) {
            // file->format_.integer = CtreCapTo(integer).toInt();
            // file->format_.decimal = CtreCapTo(decimal).toInt();
            // }
            if(auto [match, integer, decimal]
                = ctre::match<R"(FILE_FORMAT=(\d).+(\d))">(comment);
                match) {
                file->format_.integer = CtreCapTo(integer).toInt();
                file->format_.decimal = CtreCapTo(decimal).toInt();
            }
            return true;
        }
    }
    return false;
}

bool Parser::parseGCode(const QString& line) {
    if(line.startsWith(u'G')) {
        static constexpr ctll::fixed_string regex{R"(^G([0]?[0-9]{2}).*$)"};
        if(auto [whole, c1] = ctre::match<regex>(std::u16string_view{line}); whole) {
            switch(CtreCapTo(c1).toInt()) {
            case G00:
                state_.gCode = G00;
                state_.wm = RouteMode;
                parsePos(line);
                break;
            case G01:
                state_.gCode = G01;
                parsePos(line);
                break;
            case G02:
                state_.gCode = G02;
                parsePos(line);
                break;
            case G03:
                state_.gCode = G03;
                parsePos(line);
                break;
            case G05:
                state_.gCode = G05;
                state_.wm = DrillMode;
                // Подвод G00 перед возвратом к сверлению -- не паз.
                state_.path.clear();
                state_.rawPosList.clear();
                break;
            case G90:
                state_.gCode = G90;
                incremental_ = false;
                break;
            case G91:
                state_.gCode = G91;
                incremental_ = true;
                break;
            default: break;
            }
            return true;
        }
        return false;
    }
    return false;
}

bool Parser::parseMCode(const QString& line) {
    if(line.startsWith(u'M')) {
        static constexpr ctll::fixed_string regex{R"(^M([0]?[0-9]{2})$)"};

        if(auto [whole, c1] = ctre::match<regex>(std::u16string_view{line}); whole) {
            switch(CtreCapTo(c1).toInt()) {
            case M00: {
                // При командах T это лишь остановка станка, а после последнего
                // инструмента из списка переходить не к чему.
                if(!holesizeOrder_) break;
                if(auto next = file->tools_.upper_bound(state_.toolId); next != file->tools_.end())
                    state_.toolId = next->first;
            } break;
            case M15:
                state_.mCode = M15;
                state_.wm = RouteMode;
                state_.rawPosList = {state_.rawPos};
                state_.path = QPolygonF({state_.pos});
                break;
            case M16:
            case M17: // то же без прижима: паз так же закончен
                state_.mCode = static_cast<MCode>(CtreCapTo(c1).toInt());
                state_.wm = RouteMode;
                state_.rawPosList.append(state_.rawPos);
                state_.path.append(state_.pos);
                file->append(Hole(state_, file));
                state_.path.clear();
                state_.rawPosList.clear();
                break;
            case M30: state_.mCode = M30; break;
            case M48: state_.mCode = M48; break;
            case M71:
                state_.mCode = M71;
                file->format_.unitMode = Millimeters;
                unitsExplicit_ = true;
                break;
            case M72:
                state_.mCode = M72;
                file->format_.unitMode = Inches;
                unitsExplicit_ = true;
                break;
            case M95: state_.mCode = M95; break;
            default : break;
            }
            return true;
        }
        if(line == u"%"_s && state_.mCode == M48) {
            state_.mCode = M95;
            return true;
        }
        return false;
    }
    return false;
}

bool Parser::parseTCode(const QString& line) {
    if(line.startsWith(u'T')) {
        static constexpr ctll::fixed_string regex{
            R"(^T(\d+))"
            R"((?:([CFS])(\d*\.?\d+))?)"
            R"((?:([CFS])(\d*\.?\d+))?)"
            R"((?:([CFS])(\d*\.?\d+))?)"
            R"(.*$)"};
        static constexpr ctll::fixed_string regex2{R"(^.+C(\d*\.?\d+).*$)"};
        if(auto [whole, tool, cfs1, diam1, cfs2, diam2, cfs3, diam3] = ctre::match<regex>(std::u16string_view{line}); whole) {
            state_.toolId = CtreCapTo(tool).toInt();
            holesizeOrder_ = false; // инструмент выбирают команды T, а не M00
            if(auto [whole, diam] = *ctre::search_all<regex2>(std::u16string_view{line}).begin(); whole) {
                file->tools_[state_.toolId] = CtreCapTo(diam).toDouble();
                return true;
            }
            return true;
        }
    }
    return false;
}

bool Parser::parsePos(const QString& line) {

    // enum {
    // G = 1,
    // X,
    // Y,
    // A
    // };

    static constexpr ctll::fixed_string regex{
        R"(^(?:G(\d+))?)"
        R"((?:X([\+\-]?\d*\.?\d*))?)"
        R"((?:Y([\+\-]?\d*\.?\d*))?)"
        R"((?:A([\+\-]?\d*\.?\d*))?)"
        R"(.*$)"};

    if(auto [whole, G, X, Y, A] = ctre::match<regex>(std::u16string_view{line}); whole) {
        if(!X && !Y)
            return false;

        moveTo(CtreCapTo(X).toString(), CtreCapTo(Y).toString());
        if(A)
            state_.rawPos.a = CtreCapTo(A).toString();

        switch(state_.wm) {
        case DrillMode: file->append(Hole(state_, file)); break;
        case RouteMode:
            switch(state_.gCode) {
            case G00:
            case G01:
                state_.path.append(state_.pos);
                state_.rawPosList.append(state_.rawPos);
                break;
            case G02:
            case G03: {
                double radius{};
                parseNumber(state_.rawPos.a, radius);
                arcTo(state_.path, state_.pos, radius, state_.gCode);
                state_.rawPosList.append(state_.rawPos);
                state_.rawPosList.last().arc = state_.gCode;
            } break;
            default: break;
            }
            break;
        }
        return true;
    }
    return false;
}

bool Parser::parseSlot(const QString& line) {
    // enum {
    // X1 = 1,
    // Y1,
    // X2,
    // Y2
    // };

    static constexpr ctll::fixed_string regex{
        R"(^(?:X([\+\-]?\d*\.?\d+))?(?:Y([\+\-]?\d*\.?\d+))?)"
        R"(G85)"
        R"((?:X([\+\-]?\d*\.?\d+))?(?:Y([\+\-]?\d*\.?\d+))?)"
        R"(.*$)"};
    if(auto [whole, X1, Y1, X2, Y2] = ctre::match<regex>(std::u16string_view{line}); whole) {
        state_.gCode = G85;
        state_.path.clear();
        state_.rawPosList.clear();

        moveTo(CtreCapTo(X1).toString(), CtreCapTo(Y1).toString());

        state_.rawPosList.append(state_.rawPos);
        state_.path.append(state_.pos);

        moveTo(CtreCapTo(X2).toString(), CtreCapTo(Y2).toString());

        state_.rawPosList.append(state_.rawPos);
        state_.path.append(state_.pos);

        file->append(Hole(state_, file));
        state_.path.clear();
        state_.rawPosList.clear();
        state_.gCode = G05;
        return true;
    }
    return false;
}

bool Parser::parseRepeat(const QString& line) {

    static constexpr ctll::fixed_string regex{R"(^R(\d+))"
                                              R"((?:X([\+\-]?\d*\.?\d+))?)"
                                              R"((?:Y([\+\-]?\d*\.?\d+))?)"
                                              R"($)"};
    if(auto [whole, C1, CL2, C3] = ctre::match<regex>(std::u16string_view{line}); whole) {
        int count = CtreCapTo(C1).toInt();
        QPointF p;
        parseNumber(CtreCapTo(CL2), p.rx());
        parseNumber(CtreCapTo(C3), p.ry());
        state_.rawPos.steps.emplaceBack(CtreCapTo(CL2).toString(), CtreCapTo(C3).toString());
        for(int i{}; i < count; ++i) {
            state_.pos += p;
            // Не через сохранённую ссылку: список общий с уже добавленными
            // отверстиями, отделяет его только обращение через last().
            ++state_.rawPos.steps.last().count;
            file->append(Hole(state_, file));
        }
        return true;
    }
    return false;
}

bool Parser::parseFormat(const QString& line) {
    static const QVector<QString> unitMode({u"INCH"_s, u"METRIC"_s});
    static const QVector<QString> zeroMode({u"LZ"_s, u"TZ"_s});
    // METRIC,LZ,000.000 -- третье поле задаёт число цифр до и после точки.
    static constexpr ctll::fixed_string regex{R"(^(METRIC|INCH)(?:.?(LZ|TZ))?(?:,(0+)\.(0+))?.?$)"};
    if(auto [whole, C1, CL2, integer, decimal] = ctre::match<regex>(std::u16string_view{line}); whole) {
        if(integer && decimal) {
            file->format_.integer = static_cast<int>(integer.size());
            file->format_.decimal = static_cast<int>(decimal.size());
        }
        unitsExplicit_ = true;
        zerosExplicit_ = zerosExplicit_ || CL2;
        if(C1)
            switch(unitMode.indexOf(CtreCapTo(C1))) {
            case Inches     : file->format_.unitMode = Inches; break;
            case Millimeters: file->format_.unitMode = Millimeters; break;
            default         : break;
            }
        if(CL2)
            switch(zeroMode.indexOf(CtreCapTo(CL2))) {
            case LeadingZeros : file->format_.zeroMode = LeadingZeros; break;
            case TrailingZeros: file->format_.zeroMode = TrailingZeros; break;
            default           : break;
            }
        return true;
    }
    // FMAT,2 -- формат Excellon 2, по обычаю дюймы с ведущими нулями. Это
    // только умолчание: «METRIC,LZ» до FMAT (Altium) остаётся метрикой.
    static constexpr ctll::fixed_string regex2{R"(^(FMAT).*(2)?$)"};
    if(auto [whole, C1, CL2] = ctre::match<regex2>(std::u16string_view{line}); whole) {
        if(!unitsExplicit_) file->format_.unitMode = Inches;
        if(!zerosExplicit_) file->format_.zeroMode = LeadingZeros;
        return true;
    }
    return false;
}

void Parser::moveTo(const QString& x, const QString& y) {
    if(!incremental_) {
        if(!x.isEmpty()) {
            state_.rawPos.setX(x);
            parseNumber(x, state_.pos.rx());
        }
        if(!y.isEmpty()) {
            state_.rawPos.setY(y);
            parseNumber(y, state_.pos.ry());
        }
        return;
    }

    QPointF shift;
    parseNumber(x, shift.rx());
    parseNumber(y, shift.ry());
    state_.pos += shift;
    state_.rawPos.shiftBy(x, y);
}

bool Parser::parseNumber(QString Str, double& val) {
    bool flag{};
    int sign = +1;
    if(!Str.isEmpty()) {
        if(Str.contains(u'.')) {
            val = Str.toDouble();
        } else {

            if(Str.startsWith(u'+')) {
                Str.remove(0, 1);
                sign = +1;
            } else if(Str.startsWith(u'-')) {
                Str.remove(0, 1);
                sign = -1;
            }
            if(Str.length() < file->format_.integer + file->format_.decimal) {
                switch(file->format_.zeroMode) {
                case LeadingZeros : Str = Str + QString(file->format_.integer + file->format_.decimal - Str.length(), u'0'); break;
                case TrailingZeros: Str = QString(file->format_.integer + file->format_.decimal - Str.length(), u'0') + Str; break;
                }
            }
            val = Str.toDouble() * pow(10.0, -file->format_.decimal) * sign;
        }
        if(file->format_.unitMode == Inches)
            val *= 25.4;

        val = std::clamp(val, -1000.0, +1000.0); // one meter

        return true;
    }
    return flag;
}

void Parser::arcTo(QPolygonF& path, QPointF end, double radius, GCode gCode) {
    if(path.isEmpty()) { // дуге не от чего начаться
        path.append(end);
        return;
    }

    const QPointF start = path.last();
    const QLineF chord{start, end};
    // Радиус в файле округлён, и у полуокружности он бывает чуть короче
    // половины хорды: корень из отрицательного дал бы NaN вместо дуги.
    const double l = chord.length() * 0.5;
    const double d = std::sqrt(std::max(radius * radius - l * l, 0.0));
    if(qFuzzyIsNull(l)) return;

    // Перпендикуляр к хорде: центр лежит на нём по одну или другую сторону.
    const QPointF n = QLineF(QPointF(), start - end).normalVector().unitVector().p2();
    const QPointF center = chord.center() + n * (gCode == G03 ? d : -d);

    path.append(arc(start, end, center, gCode));
    path.last() = end;
}

QPolygonF Parser::arc(QPointF p1, QPointF p2, QPointF center, GCode gCode) {
    double radius = sqrt(pow((center.x() - p1.x()), 2) + pow((center.y() - p1.y()), 2));
    double start = atan2(p1.y() - center.y(), p1.x() - center.x());
    double stop = atan2(p2.y() - center.y(), p2.x() - center.x());
    auto arc = [gCode](const QPointF& center, double radius, double start, double stop) {
        const double da_sign[4]{0, 0, -1.0, +1.0};
        QPolygonF points;

        // Радиус здесь уже в миллиметрах: dScale в этом месте остался от
        // времён, когда дуга считалась в целых единицах Clipper.
        const int intSteps = App::settings().clpCircleSegments(radius); // MinStepsPerCircle;

        if(gCode == G02 && stop >= start)
            stop -= 2.0 * pi;
        else if(gCode == G03 && stop <= start)
            stop += 2.0 * pi;

        double angle = qAbs(stop - start);
        double steps = std::max(static_cast<int>(ceil(angle / (2.0 * pi) * intSteps)), 2);
        double delta_angle = da_sign[gCode] * angle * 1.0 / steps;
        for(int i{}; i < steps; i++) {
            double theta = start + delta_angle * (i + 1);
            points.push_back(QPointF(
                center.x() + radius * cos(theta),
                center.y() + radius * sin(theta)));
        }
        return points;
    };
    return arc(center, radius, start, stop);
}

double Parser::parseNumber(QString Str, const State& state) {
    double val{};
    int sign = +1;
    if(!Str.isEmpty()) {
        if(Str.contains(u'.')) {
            val = Str.toDouble();
        } else {

            if(Str.startsWith(u'+')) {
                Str.remove(0, 1);
                sign = +1;
            } else if(Str.startsWith(u'-')) {
                Str.remove(0, 1);
                sign = -1;
            }

            if(Str.length() < state.format->integer + state.format->decimal) {
                switch(state.format->zeroMode) {
                case LeadingZeros : Str = Str + QString(state.format->integer + state.format->decimal - Str.length(), u'0'); break;
                case TrailingZeros: Str = QString(state.format->integer + state.format->decimal - Str.length(), u'0') + Str; break;
                }
            }
            val = Str.toDouble() * pow(10.0, -state.format->decimal) * sign;
        }
        if(state.format->unitMode == Inches)
            val *= 25.4;
        return val;
    }
    return val;
}

} // namespace Excellon
