/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "scriptformat.h"
#include "scripttokens.h"

#include <algorithm>
#include <map>
#include <ranges>
#include <span>

namespace r = std::ranges;

namespace ScriptApi {

namespace {

constexpr int Indent = 4;

class Formatter {
public:
    explicit Formatter(const QString& text)
        : text{text}
        , source{text.split(u'\n')}
        , all{tokenize(text)} { }

    std::optional<Formatted> run() {
        for(int i{}, line{}, position{}; i < int(all.size()); ++i) {
            const Token& token = all[i];
            for(; position < token.begin; ++position)
                if(text[position] == u'\n') ++line, lineBegin = position + 1;
            const bool bracket = token.type == Token::Mark && isBracket(view(i));
            if(bracket && (token.pair < 0 || token.pair >= int(all.size()))) return {};
            place.push_back({.line = line, .column = column(lineBegin, token.begin)});
            if(token.type != Token::Comment) code.push_back(i);
        }
        number.assign(all.size(), -1);
        for(int i{}; i < int(code.size()); ++i) number[code[i]] = i;
        indentOf.assign(source.size(), 0);
        role.assign(code.size(), None);

        for(int i{}; i < int(code.size());) i = statement(i, int(code.size()), 0);
        placeComments();
        return render();
    }

private:
    enum Role : char {
        None,
        Unary,   // -a, !a, ++a
        Postfix, // a++
        Ternary, // ? и : выбора
        Label,   // : после ключа объекта, case и метки
    };
    struct Place {
        int line;
        int column; // табуляция -- до столбца, кратного Indent
    };

    static bool isBracket(QStringView word) { return word.size() == 1 && QStringView{u"()[]{}"}.contains(word.front()); }

    QStringView view(int token) const { return QStringView{text}.sliced(all[token].begin, all[token].end - all[token].begin); }

    // Дальше всё -- в номерах code, то есть без комментариев.
    int size() const { return int(code.size()); }
    const Token& token(int i) const { return all[code[i]]; }
    QStringView at(int i) const { return i < 0 || i >= size() ? QStringView{} : view(code[i]); }
    bool isMark(int i, QStringView mark) const { return i >= 0 && i < size() && token(i).type == Token::Mark && at(i) == mark; }
    bool isMember(int i) const { return isMark(i - 1, u".") || isMark(i - 1, u"?."); }
    bool isWord(int i, QStringView word) const { return i >= 0 && i < size() && token(i).type == Token::Name && at(i) == word && !isMember(i); }
    int pairOf(int i) const { return number[token(i).pair]; }
    int lineOf(int i) const { return place[code[i]].line; }
    // Первая в строке, если не считать комментариев перед ней.
    bool leads(int i) const { return i == 0 || lastLine(i - 1) < lineOf(i); }
    int lastLine(int i) const { return lineOf(i) + int(at(i).count(u'\n')); }

    int column(int from, int to) const {
        int column{};
        for(; from < to; ++from) column += text[from] == u'\t' ? Indent - column % Indent : 1;
        return column;
    }
    int oldIndent(int line) const {
        const QString& row = source[line];
        int column{};
        for(const QChar c: row) {
            if(!c.isSpace()) break;
            column += c == u'\t' ? Indent - column % Indent : 1;
        }
        return column;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Отступы

    void setIndent(int i, int indent) {
        if(leads(i)) indentOf[lineOf(i)] = indent;
    }
    // Продолжение: сдвиг от строки, с которой началось, -- какой был.
    void carry(int i, int line) {
        if(!leads(i)) return;
        const int shift = oldIndent(lineOf(i)) - oldIndent(line);
        indentOf[lineOf(i)] = indentOf[line] + (shift > 0 ? shift : Indent);
    }

    bool isValueEnd(int i) const {
        if(i < 0) return false;
        if(token(i).type == Token::Mark) return at(i) == u")" || at(i) == u"]" || at(i) == u"}" || role[i] == Postfix;
        if(token(i).type != Token::Name || isMember(i) || !isKeyword(at(i))) return true;
        static const QSet<QStringView> values{u"this", u"super", u"null", u"true", u"false", u"undefined", u"get", u"set", u"async", u"static"};
        return values.contains(at(i));
    }

    // Новая строка с этой лексемы -- новое предложение, хотя точки с запятой нет.
    bool breaksHere(int i) const {
        if(!leads(i)) return false;
        const QStringView before = at(i - 1);
        if(isWord(i - 1, u"return") || isWord(i - 1, u"break") || isWord(i - 1, u"continue")) return true;
        if(!isValueEnd(i - 1) || before.isEmpty()) return false;
        if(token(i).type == Token::Mark) return at(i) == u"{" || at(i) == u"!" || at(i) == u"~" || at(i) == u"++" || at(i) == u"--" || at(i) == u"}";
        return !(isWord(i, u"in") || isWord(i, u"instanceof") || isWord(i, u"of"));
    }

    // Одно предложение с этим отступом; возвращает номер следующего за ним.
    int statement(int i, int end, int indent) {
        setIndent(i, indent);
        if(!leads(i)) indent = indentOf[lineOf(i)]; // } else if(…) {
        if(isMark(i, u"{")) return block(i, indent);
        if(isMark(i, u";")) return i + 1;
        if(token(i).type == Token::Name) {
            if(isMark(i + 1, u":") && !isWord(i, u"default")) return role[i + 1] = Label, i + 2;
            if(isWord(i, u"if") || isWord(i, u"for") || isWord(i, u"while") || isWord(i, u"with")) {
                int next = i + 1;
                if(isWord(next, u"await")) ++next;
                if(!isMark(next, u"(")) return expression(i, end);
                next = body(inside(next), end, indent);
                if(isWord(i, u"if") && next < end && isWord(next, u"else")) {
                    setIndent(next, indent);
                    next = body(next + 1, end, indent);
                }
                return next;
            }
            if(isWord(i, u"do")) {
                const int next = body(i + 1, end, indent);
                if(next >= end) return next;
                setIndent(next, indent);
                return expression(next, end);
            }
            if(isWord(i, u"try")) {
                int next = i + 1;
                if(isMark(next, u"{")) setIndent(next, indent), next = block(next, indent);
                while(next < end && (isWord(next, u"catch") || isWord(next, u"finally"))) {
                    setIndent(next++, indent);
                    if(isMark(next, u"(")) next = inside(next);
                    if(!isMark(next, u"{")) break;
                    setIndent(next, indent);
                    next = block(next, indent);
                }
                return next;
            }
            if(isWord(i, u"switch") && isMark(i + 1, u"(")) {
                const int next = inside(i + 1);
                if(!isMark(next, u"{")) return next;
                setIndent(next, indent);
                return block(next, indent, true);
            }
            if(isWord(i, u"function") || isWord(i, u"class") || (isWord(i, u"async") && isWord(i + 1, u"function"))) {
                int next = i + 1;
                while(next < end && !isMark(next, u"{")) next = isMark(next, u"(") ? inside(next) : next + 1;
                if(next >= end) return end;
                setIndent(next, indent);
                return block(next, indent);
            }
        }
        return expression(i, end);
    }

    // Тело if, for и else: скобки либо одно предложение.
    int body(int i, int end, int indent) {
        if(i >= end) return end;
        if(isMark(i, u"{")) return setIndent(i, indent), block(i, indent);
        return statement(i, end, leads(i) ? indent + Indent : indent);
    }

    // { предложения }; возвращает номер за закрывающей.
    int block(int open, int indent, bool isSwitch = false) {
        const int close = pairOf(open);
        for(int i = open + 1; i < close;) {
            if(isSwitch && (isWord(i, u"case") || (isWord(i, u"default") && isMark(i + 1, u":")))) {
                setIndent(i, indent);
                for(++i; i < close && !isMark(i, u":"); i = isBracket(at(i)) && pairOf(i) > i ? inside(i) : i + 1) mark(i);
                if(i < close) role[i++] = Label;
            } else i = statement(i, close, indent + Indent);
        }
        setIndent(close, indent);
        return close + 1;
    }

    // Выражение или объявление до точки с запятой.
    int expression(int i, int end) {
        const int line = lineOf(i);
        int choices{};
        for(const int first = i; i < end;) {
            if(i > first && breaksHere(i)) return i;
            if(i > first) carry(i, line);
            if(isMark(i, u";")) return i + 1;
            mark(i, &choices);
            i = token(i).type == Token::Mark && isBracket(at(i)) && pairOf(i) > i ? inside(i) : i + 1;
        }
        return i;
    }

    // Содержимое скобок внутри выражения; возвращает номер за закрывающей.
    int inside(int open) {
        const int close = pairOf(open), line = lineOf(open), indent = indentOf[line];
        if(const int before = open - 1 - isMark(open - 1, u"=>"); isMark(open, u"{") && (isMark(before, u")") || before != open - 1))
            // Тело функции: отступ -- от строки, где начались её параметры.
            return block(open, indentOf[lineOf(isMark(before, u")") ? pairOf(before) : before)]);
        const bool hanging = open + 1 < close && leads(open + 1);
        int choices{};
        bool first = true;
        int itemLine = line;
        for(int i = open + 1; i < close;) {
            if(first) {
                if(hanging) setIndent(i, indent + Indent);
                else carry(i, line);
                if(leads(i)) itemLine = lineOf(i);
                choices = 0;
            } else carry(i, itemLine);
            first = isMark(i, u",") || isMark(i, u";");
            mark(i, &choices);
            i = token(i).type == Token::Mark && isBracket(at(i)) && pairOf(i) > i ? inside(i) : i + 1;
        }
        setIndent(close, indent);
        return close + 1;
    }

    // Чем служит знак: от этого -- пробелы вокруг.
    void mark(int i, int* choices = nullptr) {
        if(token(i).type != Token::Mark) return;
        const QStringView word = at(i);
        const bool value = isValueEnd(i - 1);
        if(word == u"++" || word == u"--") role[i] = value && !leads(i) ? Postfix : Unary;
        else if(word == u"!" || word == u"~" || (!value && (word == u"+" || word == u"-"))) role[i] = Unary;
        else if(word == u"?") role[i] = Ternary, choices && ++*choices;
        else if(word == u":") role[i] = choices && *choices > 0 ? (--*choices, Ternary) : Label;
    }

    // Комментарий на своей строке стоит вровень с тем, что под ним.
    void placeComments() {
        int next = size();
        for(int i = int(all.size()) - 1; i >= 0; --i) {
            if(number[i] >= 0) {
                next = number[i];
                continue;
            }
            const int line = place[i].line;
            if(!all[i].newLine) continue;
            if(next < size() && lineOf(next) == line) continue; // /* … */ код
            const bool closes = next < size() && token(next).type == Token::Mark && (at(next) == u"}" || at(next) == u")" || at(next) == u"]");
            indentOf[line] = next == size() ? 0 : leads(next) ? indentOf[lineOf(next)] + (closes ? Indent : 0) : oldIndent(line);
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Пробелы

    // Сколько пробелов между соседями по строке; gap -- сколько было.
    int space(int i, int gap) const {
        const int next = i + 1;
        const Token &a = token(i), &b = token(next);
        const QStringView left = at(i), right = at(next);
        const bool leftMark = a.type == Token::Mark, rightMark = b.type == Token::Mark;
        const int kept = std::min(gap, 1);

        if(rightMark && (right == u"," || right == u";")) return 0;
        if(leftMark && (left == u"(" || left == u"[" || left == u"...")) return 0;
        if(rightMark && (right == u")" || right == u"]")) return 0;
        if(leftMark && left == u"{") return rightMark && right == u"}" ? 0 : 1;
        if(rightMark && right == u"}") return 1;
        if(rightMark && (right == u"." || right == u"?.")) return a.type == Token::Number ? kept : 0; // 1 .toFixed()
        if(leftMark && (left == u"." || left == u"?.")) return 0;
        if(role[i] == Unary) return rightMark && right.front() == left.front() && (left.front() == u'+' || left.front() == u'-') ? 1 : 0;
        if(role[next] == Postfix) return 0;
        if(role[next] == Label) return 0;
        if(rightMark && right == u"(") {
            if(leftMark) return isValueEnd(i) ? 0 : 1;
            if(a.type != Token::Name || isMember(i) || !isKeyword(left)) return 0;
            static const QSet<QStringView> calls{u"super", u"this", u"get", u"set", u"async", u"static", u"of"};
            if(calls.contains(left) || left == u"function" || left == u"typeof") return kept; // пишут и так, и так
            return 1;
        }
        if(rightMark && right == u"[") return isValueEnd(i) ? 0 : 1;
        if(b.type == Token::String && right.startsWith(u'`') && a.type == Token::Name && isValueEnd(i)) return 0; // метка`…`
        return 1;
    }

    static bool isTrailing(const Token& token, QStringView word) { return token.type == Token::Comment && word.startsWith(u"//"); }

    ////////////////////////////////////////////////////////////////////////////

    struct Piece {
        int token; // номер в all
        int old;   // прежний столбец
        int gap;   // прежний промежуток
        int space; // промежуток теперь
        int width;
    };

    static int columnOf(const std::vector<Piece>& row, int indent, size_t piece) {
        int column = indent;
        for(size_t i{}; i <= piece; ++i) column += row[i].space + (i < piece ? row[i].width : 0);
        return column;
    }

    std::optional<Formatted> render() {
        const int count = int(source.size());
        std::vector<std::vector<Piece>> rows(count);
        std::vector<char> whole(count, true); // без лексем на несколько строк

        for(int i{}; i < int(all.size()); ++i) {
            const auto [line, column] = place[i];
            const int width = int(view(i).size());
            const bool begins = !i || place[i - 1].line + int(view(i - 1).count(u'\n')) < line;
            const int gap = i ? all[i].begin - all[i - 1].end : 0;
            int space{};
            if(!begins) {
                if(number[i] >= 0 && number[i - 1] >= 0) space = this->space(number[i - 1], gap);
                else if(isTrailing(all[i], view(i))) space = 1;
                else if(number[i] >= 0 && isMark(number[i], u",")) space = 0;
                else space = std::min(gap, 1); // вокруг /* … */ -- как было
            }
            // Многострочная лексема: продолжение строки, на которой она кончилась, не ровняем.
            if(view(i).contains(u'\n')) std::fill(whole.begin() + line, whole.begin() + line + int(view(i).count(u'\n')) + 1, false);
            rows[line].push_back({.token = i, .old = column, .gap = begins ? 0 : gap, .space = space, .width = width});
        }
        align(rows, whole);

        // Комментарий под комментарием в конце строки -- его продолжение.
        for(int line = 1; line < count; ++line) {
            auto &above = rows[line - 1], &row = rows[line];
            if(row.size() != 1 || above.empty() || !whole[line] || !whole[line - 1]) continue;
            const Piece &last = above.back(), &own = row.front();
            if(!isTrailing(all[last.token], view(last.token)) || !isTrailing(all[own.token], view(own.token)) || last.old != own.old || own.old <= oldIndent(line - 1)) continue;
            if(above.size() > 1 || carried.contains(line - 1)) {
                indentOf[line] = columnOf(above, indentOf[line - 1], above.size() - 1);
                carried.insert(line);
            }
        }

        // Строки целиком; у лексем на несколько строк -- со своими переносами.
        QString result;
        int line{};
        for(int i{}; i < int(all.size()); ++i) {
            const int target = place[i].line;
            const Piece& piece = *r::find(rows[target], i, &Piece::token);
            if(line < target) {
                result += QString(target - line, u'\n');
                line = target;
            }
            const bool begins = !i || place[i - 1].line + int(view(i - 1).count(u'\n')) < target;
            result += QString(begins ? indentOf[target] : piece.space, u' ');
            if(all[i].type == Token::Comment) {
                const int shift = indentOf[target] - oldIndent(target);
                QStringList parts = view(i).toString().split(u'\n');
                for(int k{}; k < parts.size(); ++k) {
                    QString& part = parts[k];
                    if(k) { // тело комментария едет вместе с началом
                        qsizetype lead{};
                        while(lead < part.size() && part[lead].isSpace()) ++lead;
                        part = QString(std::max(0, column(part, lead) + shift), u' ') + part.sliced(lead);
                    }
                    while(!part.isEmpty() && part.back().isSpace()) part.chop(1);
                }
                result += parts.join(u'\n');
            } else result += view(i);
            line += int(view(i).count(u'\n'));
        }
        result += QString(count - 1 - line, u'\n');

        Formatted out{.lines = result.split(u'\n')};
        if(out.lines.size() != count || !same(result)) return {};
        // Пустых подряд -- не больше одной, в начале -- ни одной, в конце --
        // только перевод последней строки. Внутри лексем не трогаем.
        std::vector<char> inner(count + 1, false);
        for(int i{}; i < int(all.size()); ++i)
            for(int k = 1, n = int(view(i).count(u'\n')); k <= n; ++k) inner[place[i].line + k] = true;
        bool empty = true;
        for(int i{}; i < count; ++i) {
            const bool blank = !inner[i] && out.lines[i].isEmpty();
            if(blank && empty && count > 1) out.superfluous.insert(i);
            empty = blank;
        }
        return out;
    }

    static int column(const QString& text, qsizetype to) {
        int column{};
        for(qsizetype i{}; i < to; ++i) column += text[i] == u'\t' ? Indent - column % Indent : 1;
        return column;
    }

    // Столбцы: в соседних строках с этого места стояло по лексеме, и хотя бы к
    // одной вели лишние пробелы. Остаются вровень, слева направо.
    void align(std::vector<std::vector<Piece>>& rows, const std::vector<char>& whole) {
        std::map<int, std::vector<std::pair<int, int>>> columns; // столбец -> (строка, номер в ней)
        for(int line{}; line < int(rows.size()); ++line)
            if(whole[line])
                for(int i = 1; i < int(rows[line].size()); ++i)
                    if(rows[line][i].gap > 0) columns[rows[line][i].old].emplace_back(line, i);
        for(const auto& [column, places]: columns) {
            for(size_t first{}; first < places.size();) {
                size_t last = first + 1;
                while(last < places.size() && places[last].first == places[last - 1].first + 1) ++last;
                const std::span group{places.begin() + first, places.begin() + last};
                first = last;
                const auto& [line, piece] = group.front();
                const bool comment = isTrailing(all[rows[line][piece].token], view(rows[line][piece].token));
                if(r::none_of(group, [&](const auto& at) { return rows[at.first][at.second].gap > 1; })) continue;
                if(group.size() == 1 && !comment) continue;
                // Комментарий в конце строки держится за свой столбец и один:
                // такие стоят вровень и через строку.
                int target = comment ? column : 0;
                for(const auto& [line, piece]: group) target = std::max(target, columnOf(rows[line], indentOf[line], piece));
                for(const auto& [line, piece]: group) rows[line][piece].space += target - columnOf(rows[line], indentOf[line], piece);
            }
        }
    }

    // Лексемы и переносы -- те же. Иначе это уже не форматирование.
    bool same(const QString& result) const {
        const auto other = tokenize(result);
        return r::equal(all, other, [&](const Token& a, const Token& b) {
            if(a.type != b.type || a.newLine != b.newLine) return false;
            const QStringView left = QStringView{text}.sliced(a.begin, a.end - a.begin), right = QStringView{result}.sliced(b.begin, b.end - b.begin);
            return a.type == Token::Comment ? QStringView{left}.toString().simplified() == right.toString().simplified() : left == right;
        });
    }

    const QString& text;
    const QStringList source;
    std::vector<Token> all;
    std::vector<int> code;    // номера без комментариев
    std::vector<int> number;  // обратно: номер в code или -1
    std::vector<Place> place; // где стояли
    std::vector<int> indentOf;
    std::vector<Role> role;
    QSet<int> carried;
    int lineBegin{};
};

} // namespace

QString Formatted::text() const {
    QStringList kept;
    for(int i{}; i < lines.size(); ++i)
        if(!superfluous.contains(i)) kept << lines[i];
    return kept.join(u'\n');
}

std::optional<Formatted> format(const QString& text) { return Formatter{text}.run(); }

} // namespace ScriptApi
