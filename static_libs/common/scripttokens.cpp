/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "scripttokens.h"

#include <QSet>
#include <array>

namespace ScriptApi {

namespace {

bool isNamePart(QChar c) { return c.isLetterOrNumber() || c == u'_' || c == u'$'; }

// После этих слов начинается выражение: косая черта -- регулярное выражение.
bool beforeValue(QStringView word) {
    static const QSet<QStringView> words{
        u"await", u"case", u"delete", u"do", u"else", u"extends", u"in", u"instanceof", u"new", u"of",
        u"return", u"throw", u"typeof", u"void", u"yield"};
    return words.contains(word);
}

// Длинные раньше: >>> не должно стать >> и >.
constexpr std::array<QStringView, 33> marks{
    u">>>=", u"...", u"===", u"!==", u"**=", u"<<=", u">>=", u">>>", u"&&=", u"||=", u"??=",
    u"=>", u"==", u"!=", u"<=", u">=", u"&&", u"||", u"??", u"?.", u"++", u"--", u"+=", u"-=", u"*=", u"/=", u"%=",
    u"&=", u"|=", u"^=", u"<<", u">>", u"**"};

// Конец строки в кавычках: за закрывающей, а не закрыта -- до конца строки.
int quotedEnd(const QString& text, int i) {
    const int size = int(text.size());
    const QChar quote = text[i++];
    for(; i < size && text[i] != quote && text[i] != u'\n'; ++i)
        if(text[i] == u'\\') ++i;
    return std::min(i < size && text[i] == u'\n' ? i : i + 1, size);
}

// Конец шаблонной строки. В ${…} -- код, а в нём могут быть и свои строки.
int templateEnd(const QString& text, int i) {
    const int size = int(text.size());
    for(++i; i < size && text[i] != u'`'; ++i) {
        if(text[i] == u'\\') {
            ++i;
        } else if(text[i] == u'$' && i + 1 < size && text[i + 1] == u'{') {
            int depth = 1;
            for(i += 2; i < size && depth; ++i) {
                if(text[i] == u'{') ++depth;
                else if(text[i] == u'}') --depth;
                else if(text[i] == u'`') i = templateEnd(text, i) - 1;
                else if(text[i] == u'"' || text[i] == u'\'') i = std::max(i, quotedEnd(text, i) - 1);
            }
            --i;
        }
    }
    return std::min(i + 1, size);
}

} // namespace

bool isKeyword(QStringView word) {
    static const QSet<QStringView> words{
        u"async", u"await", u"break", u"case", u"catch", u"class", u"const", u"continue", u"debugger", u"default",
        u"delete", u"do", u"else", u"extends", u"false", u"finally", u"for", u"function", u"get", u"if",
        u"in", u"instanceof", u"let", u"new", u"null", u"of", u"return", u"set", u"static", u"super",
        u"switch", u"this", u"throw", u"true", u"try", u"typeof", u"undefined", u"var", u"void", u"while",
        u"with", u"yield"};
    return words.contains(word);
}

std::vector<Token> tokenize(const QString& text) {
    const int size = int(text.size());
    std::vector<Token> tokens;
    bool newLine = true;
    bool value{}; // перед этим местом -- законченное значение
    std::vector<bool> control; // открытые круглые скобки: условие if, for, while
    auto last = [&] { return tokens.empty() ? QStringView{} : QStringView{text}.sliced(tokens.back().begin, tokens.back().end - tokens.back().begin); };

    for(int i{}; i < size;) {
        const QChar c = text[i];
        const QChar next = i + 1 < size ? text[i + 1] : QChar{};
        if(c == u'\n') newLine = true;
        if(c.isSpace()) {
            ++i;
            continue;
        }
        Token token{Token::Mark, i, i + 1, -1, std::exchange(newLine, false)};
        int& end = token.end;
        if(c == u'/' && next == u'/') {
            token.type = Token::Comment;
            while(end < size && text[end] != u'\n') ++end;
        } else if(c == u'/' && next == u'*') {
            token.type = Token::Comment;
            const qsizetype close = text.indexOf(u"*/", i + 2);
            end = close < 0 ? size : int(close) + 2;
        } else if(isNamePart(c) && !c.isDigit()) {
            token.type = Token::Name;
            while(end < size && isNamePart(text[end])) ++end;
            const bool member = last() == u"." || last() == u"?.";
            value = member || !beforeValue(QStringView{text}.sliced(i, end - i));
        } else if(c.isDigit() || (c == u'.' && next.isDigit())) {
            token.type = Token::Number;
            const bool hex = c == u'0' && next.toLower() == u'x';
            while(end < size && (isNamePart(text[end]) || text[end] == u'.' || (!hex && (text[end] == u'-' || text[end] == u'+') && text[end - 1].toLower() == u'e'))) ++end;
            value = true;
        } else if(c == u'"' || c == u'\'' || c == u'`') {
            token.type = Token::String;
            end = c == u'`' ? templateEnd(text, i) : quotedEnd(text, i);
            value = true;
        } else if(c == u'/' && !value) {
            token.type = Token::Regexp;
            for(bool set{}; end < size && text[end] != u'\n' && (set || text[end] != u'/'); ++end) {
                if(text[end] == u'\\') ++end;
                else if(text[end] == u'[') set = true;
                else if(text[end] == u']') set = false;
            }
            end = std::min(end + 1, size);
            while(end < size && text[end].isLetter()) ++end;
            value = true;
        } else {
            const QStringView rest = QStringView{text}.sliced(i);
            for(const QStringView mark: marks)
                if(!mark.isEmpty() && rest.startsWith(mark)) {
                    if(mark == u"?." && i + 2 < size && text[i + 2].isDigit()) continue; // a ?.5 : b
                    end = i + int(mark.size());
                    break;
                }
            if(c == u'(') {
                control.push_back(last() == u"if" || last() == u"for" || last() == u"while" || last() == u"with");
                value = false;
            } else if(c == u')') {
                value = control.empty() || !control.back();
                if(!control.empty()) control.pop_back();
            } else if(end - i == 2 && (c == u'+' || c == u'-') && next == c) {
                // a++ -- всё ещё значение, ++a -- ещё нет
            } else {
                value = c == u']' || c == u'}';
            }
        }
        i = end;
        tokens.push_back(token);
    }
    pairBrackets(tokens, text);
    return tokens;
}

void pairBrackets(std::vector<Token>& tokens, const QString& text) {
    std::vector<int> open;
    for(int number{}; number < int(tokens.size()); ++number) {
        Token& token = tokens[number];
        token.pair = -1;
        if(token.type != Token::Mark) continue;
        const QChar c = text[token.begin];
        if(c == u'(' || c == u'[' || c == u'{') {
            open.push_back(number);
        } else if((c == u')' || c == u']' || c == u'}') && !open.empty()) {
            // Недописанное: незакрытые внутренние скобки пропускаем до своей.
            const QChar mate = c == u')' ? u'(' : c == u']' ? u'[' : u'{';
            int level = int(open.size()) - 1;
            while(level >= 0 && text[tokens[open[level]].begin] != mate) --level;
            if(level < 0) continue;
            tokens[open[level]].pair = number;
            token.pair = open[level];
            open.resize(level);
        }
    }
    for(const int number: open) tokens[number].pair = int(tokens.size()); // до конца текста
}

} // namespace ScriptApi
