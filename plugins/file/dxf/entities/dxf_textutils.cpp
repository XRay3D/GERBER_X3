/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_textutils.h"
#include "geo/boolean.h"
#include "geo/util.h"

#include <QPainterPath>
#include <QString>

#include <numeric>

namespace Dxf {

Geo::Polygons textFill(const QPainterPath& path) {
    Geo::Polylines contours = Geo::fromPath(path);
    // Тела в сумме всегда перевешивают собственные дырки, так что её знак --
    // обход тел.
    const double area = std::transform_reduce(contours.begin(), contours.end(),
        0.0, std::plus{}, [](const Geo::Polyline& contour) { return contour.signedArea(); });
    if(area < 0.0) r::for_each(contours, &Geo::Polyline::reverse);
    // NonZero: у шрифтов штрихи одной буквы бывают внахлёст.
    return Geo::BooleanOp(Geo::ClipType_::Union, Geo::FillRule_::NonZero, contours);
}

namespace {

// Код вида %%c, начинающийся в raw[i]: знак уходит в text, i встаёт на
// последний символ кода. false -- кода здесь нет.
bool percentCode(const QString& raw, qsizetype& i, QString& text) {
    if(i + 2 >= raw.size() || raw[i] != u'%' || raw[i + 1] != u'%') return false;
    switch(raw[i + 2].toLower().unicode()) {
    case u'd': text += QChar{0x00B0}; break; // градус
    case u'p': text += QChar{0x00B1}; break; // плюс-минус
    case u'c': text += QChar{0x2300}; break; // диаметр
    case u'%': text += u'%'; break;
    case u'u': // подчёркивание, надчёркивание, зачёркивание
    case u'o':
    case u'k': break;
    default: { // %%nnn -- код символа
        bool ok{};
        const auto code = i + 5 <= raw.size() ? raw.sliced(i + 2, 3).toUShort(&ok) : ushort{};
        if(!ok || !code) return false;
        text += QChar{code};
        i += 4;
        return true;
    }
    }
    i += 2;
    return true;
}

} // namespace

QString plainText(const QString& raw) {
    QString text;
    text.reserve(raw.size());
    for(qsizetype i{}; i < raw.size(); ++i)
        if(!percentCode(raw, i, text)) text += raw[i];
    return text;
}

QString plainMText(const QString& raw) {
    QString text;
    text.reserve(raw.size());
    const qsizetype size = raw.size();
    auto hexCode = [&raw](qsizetype from) { // четыре шестнадцатеричных цифры
        bool ok{};
        const ushort code = raw.sliced(from).first(std::min<qsizetype>(4, raw.size() - from)).toUShort(&ok, 16);
        return ok ? code : ushort{};
    };

    for(qsizetype i{}; i < size; ++i) {
        const QChar c = raw[i];
        // Скобки -- границы действия кодов, перевод строки -- перенос внутри
        // самого файла; текстом не является ни то ни другое.
        if(c == u'{' || c == u'}' || c == u'\n' || c == u'\r') continue;
        if(c == u'^' && i + 1 < size) { // управляющий символ: ^I -- табуляция, ^J -- строка
            switch(raw[++i].unicode()) {
            case u'I': text += u'\t'; break;
            case u'J': text += u'\n'; break;
            case u'M': break;
            case u' ': text += u'^'; break;
            default  : text += u'^', --i;
            }
            continue;
        }
        if(percentCode(raw, i, text)) continue;
        if(c != u'\\' || i + 1 == size) {
            text += c;
            continue;
        }

        const QChar command = raw[++i];
        switch(command.unicode()) {
        case u'\\':
        case u'{' :
        case u'}' : text += command; break;
        case u'P' : // абзац
        case u'N' : // следующая колонка
        case u'X' : text += u'\n'; break; // под размерную линию
        case u'~' : text += QChar{QChar::Nbsp}; break;
        case u'L' : // подчёркивание, надчёркивание, зачёркивание
        case u'l' :
        case u'O' :
        case u'o' :
        case u'K' :
        case u'k' : break;
        case u'U' : // \U+XXXX -- символ Юникода
            if(raw.sliced(i).startsWith(u"U+"_s))
                if(const ushort code = hexCode(i + 2)) text += QChar{code}, i += 5;
            break;
        case u'S': { // дробь: числитель и знаменатель через '/', '^' или '#'
            const qsizetype end = raw.indexOf(u';', i);
            QString fraction = raw.sliced(i + 1, (end < 0 ? size : end) - i - 1);
            text += fraction.replace(u'^', u'/').replace(u'#', u'/').remove(u' ');
            i = end < 0 ? size : end;
        } break;
        case u'A': // выравнивание, цвет, шрифт, высота, абзац, наклон, шаг, ширина
        case u'C':
        case u'c':
        case u'F':
        case u'f':
        case u'H':
        case u'p':
        case u'Q':
        case u'T':
        case u'W':
            // Без закрывающей ';' это не код, а текст с косой чертой.
            if(const qsizetype end = raw.indexOf(u';', i); end >= 0) {
                i = end;
                break;
            }
            [[fallthrough]];
        default: text += c, text += command;
        }
    }
    return text;
}

} // namespace Dxf
