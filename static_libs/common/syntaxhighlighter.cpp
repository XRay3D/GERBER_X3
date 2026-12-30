/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "syntaxhighlighter.h"
#include "app.h"
#include "scripttokens.h"

#include <QRegularExpression>
#include <ctre.hpp>

namespace {

std::vector<SyntaxHighlighter*>& highlighters() {
    static std::vector<SyntaxHighlighter*> value;
    return value;
}

GuiColors::Name wordColor(char16_t letter) {
    switch(letter) {
    case 'G': return GuiColors::SyntaxG;
    case 'M': return GuiColors::SyntaxM;
    case 'D':
    case 'T': return GuiColors::SyntaxTool;
    case 'X': return GuiColors::SyntaxX;
    case 'Y': return GuiColors::SyntaxY;
    case 'Z': return GuiColors::SyntaxZ;
    case 'I':
    case 'J':
    case 'K':
    case 'R': return GuiColors::SyntaxArc;
    case 'N': return GuiColors::SyntaxNumber; // номер строки
    default : return GuiColors::SyntaxParam;
    }
}

// У команд и инструментов число -- часть имени (G1, M30, T2), у остальных --
// значение.
bool isName(GuiColors::Name color) {
    return color == GuiColors::SyntaxG || color == GuiColors::SyntaxM || color == GuiColors::SyntaxTool;
}

bool isNamePart(QChar c) { return c.isLetterOrNumber() || c == u'_' || c == u'$'; }

// Встроенные объекты языка. console программа добавляет сама, но зовут его так же.
bool isBuiltin(QStringView word) {
    static const QSet<QStringView> words{u"Array", u"Boolean", u"Date", u"Error", u"Infinity", u"JSON", u"Map", u"Math", u"NaN",
        u"Number", u"Object", u"RegExp", u"Set", u"String", u"console", u"isFinite", u"isNaN", u"parseFloat", u"parseInt"};
    return words.contains(word);
}

// Дальше объявлена функция: name = function, name: (a, b) =>, name = a =>.
bool startsFunction(QStringView rest) {
    static const QRegularExpression pattern{QStringLiteral(R"(^\s*[:=]\s*(async\s+)?(function\b|\([^()]*\)\s*=>|[\w$]+\s*=>))")};
    return pattern.matchView(rest).hasMatch();
}

} // namespace

SyntaxHighlighter::SyntaxHighlighter(QTextDocument* document, Format format)
    : QSyntaxHighlighter{document}
    , format_{format} {
    highlighters().push_back(this);
}

SyntaxHighlighter::~SyntaxHighlighter() { std::erase(highlighters(), this); }

void SyntaxHighlighter::rehighlightAll() {
    std::ranges::for_each(highlighters(), &SyntaxHighlighter::rehighlight);
}

void SyntaxHighlighter::highlightBlock(const QString& text) {
    if(format_ == Gerber) return highlightGerber(text);
    if(format_ == JavaScript) return highlightScript(text);

    for(qsizetype pos{}; pos < text.size();) {
        qsizetype comment = pos;
        while(comment < text.size() && text[comment] != u';' && !(format_ == GCode && text[comment] == u'(')) ++comment;
        highlightWords(text, pos, comment);
        if(comment == text.size()) break;
        const qsizetype close = text[comment] == u'(' ? text.indexOf(u')', comment) : -1;
        pos = close < 0 ? text.size() : close + 1;
        paint(comment, pos, GuiColors::SyntaxComment);
    }
}

void SyntaxHighlighter::highlightGerber(const QString& text) {
    bool extended = previousBlockState() == Extended;
    for(qsizetype pos{}; pos < text.size();) {
        if(extended || text[pos] == u'%') {
            const qsizetype close = text.indexOf(u'%', extended ? pos : pos + 1);
            const qsizetype end = close < 0 ? text.size() : close + 1;
            paint(pos, end, GuiColors::SyntaxExtended);
            extended = close < 0;
            pos = end;
        } else if(QStringView{text}.sliced(pos).startsWith(u"G04")) {
            const qsizetype close = text.indexOf(u'*', pos);
            const qsizetype end = close < 0 ? text.size() : close;
            paint(pos, end, GuiColors::SyntaxComment);
            pos = end;
        } else {
            // Команда -- до * включительно или до расширенной команды.
            qsizetype end = pos;
            while(end < text.size() && text[end] != u'%' && text[end] != u'*') ++end;
            highlightWords(text, pos, end);
            pos = end + (end < text.size() && text[end] == u'*');
        }
    }
    setCurrentBlockState(extended ? Extended : Default);
}

void SyntaxHighlighter::setApiNames(QSet<QString> names) {
    if(names == apiNames_) return;
    apiNames_ = std::move(names);
    rehighlight();
}

void SyntaxHighlighter::highlightScript(const QString& text) {
    const qsizetype size = text.size();
    qsizetype pos{};
    if(previousBlockState() == BlockComment) {
        const qsizetype close = text.indexOf(u"*/");
        pos = close < 0 ? size : close + 2;
        paint(0, pos, GuiColors::SyntaxComment);
        if(close < 0) return setCurrentBlockState(BlockComment);
    } else if(previousBlockState() == Template) {
        pos = highlightTemplate(text, 0, size);
        if(pos > size) return setCurrentBlockState(Template);
    }
    setCurrentBlockState(highlightCode(text, pos, size));
}

qsizetype SyntaxHighlighter::highlightTemplate(const QString& text, qsizetype pos, qsizetype end) {
    qsizetype begin = pos;
    for(; pos < end && text[pos] != u'`'; ++pos) {
        if(text[pos] == u'\\') {
            ++pos;
        } else if(text[pos] == u'$' && pos + 1 < end && text[pos + 1] == u'{') {
            qsizetype close = pos + 2;
            for(int depth = 1; close < end; ++close) {
                if(text[close] == u'{') ++depth;
                else if(text[close] == u'}' && !--depth) break;
            }
            if(close >= end) continue; // выражение на несколько строк -- как строка
            paint(begin, pos, GuiColors::SyntaxString);
            highlightCode(text, pos + 2, close);
            pos = close;
            begin = close + 1;
        }
    }
    const qsizetype stop = std::min(pos + 1, end);
    paint(begin, stop, GuiColors::SyntaxString);
    return pos < end ? stop : end + 1;
}

int SyntaxHighlighter::highlightCode(const QString& text, qsizetype pos, qsizetype size) {
    auto paintTo = [&](qsizetype begin, qsizetype end, GuiColors::Name color) {
        paint(begin, std::min(end, size), color);
        return end;
    };
    auto next = [&](qsizetype i) { // следующий знак после пробелов
        while(i < size && text[i].isSpace()) ++i;
        return i < size ? text[i] : QChar{};
    };

    // Косая черта после значения -- деление, иначе -- начало регулярного выражения.
    bool afterValue{};
    QChar last; // предыдущий знак, не пробел; в начале строки его нет
    while(pos < size) {
        const QChar c = text[pos];
        if(c.isSpace()) {
            ++pos;
            continue;
        }
        if(QStringView{text}.sliced(pos).startsWith(u"//")) {
            paint(pos, size, GuiColors::SyntaxComment);
            break;
        }
        if(QStringView{text}.sliced(pos).startsWith(u"/*")) {
            const qsizetype close = text.indexOf(u"*/", pos + 2);
            pos = paintTo(pos, close < 0 ? size : close + 2, GuiColors::SyntaxComment);
            if(close < 0) return BlockComment;
            continue;
        }
        if(c == u'`') {
            paint(pos, pos + 1, GuiColors::SyntaxString);
            pos = highlightTemplate(text, pos + 1, size);
            if(pos > size) return Template;
            afterValue = true;
        } else if(c == u'"' || c == u'\'') {
            qsizetype end = pos + 1;
            while(end < size && text[end] != c) end += text[end] == u'\\' ? 2 : 1;
            pos = paintTo(pos, end + 1, GuiColors::SyntaxString);
            afterValue = true;
        } else if(c == u'/' && !afterValue) {
            qsizetype end = pos + 1;
            for(bool set{}; end < size && (set || text[end] != u'/'); ++end) {
                if(text[end] == u'\\') ++end;
                else if(text[end] == u'[') set = true;
                else if(text[end] == u']') set = false;
            }
            ++end;
            while(end < size && text[end].isLetter()) ++end;
            pos = paintTo(pos, end, GuiColors::SyntaxString);
            afterValue = true;
        } else if(c.isDigit() || (c == u'.' && pos + 1 < size && text[pos + 1].isDigit())) {
            qsizetype end = pos + 1;
            while(end < size && (isNamePart(text[end]) || text[end] == u'.' || ((text[end] == u'-' || text[end] == u'+') && text[end - 1].toLower() == u'e' && !QStringView{text}.sliced(pos).startsWith(u"0x")))) ++end;
            pos = paintTo(pos, end, GuiColors::SyntaxNumber);
            afterValue = true;
        } else if(isNamePart(c)) {
            qsizetype end = pos + 1;
            while(end < size && isNamePart(text[end])) ++end;
            const QStringView word = QStringView{text}.sliced(pos, end - pos);
            const bool member = last == u'.' && (pos < 3 || QStringView{text}.sliced(pos - 3, 3) != u"...");
            const QChar after = next(end);
            // Ключ объекта; в начале строки -- если это не default: в switch.
            const bool key = after == u':' && (last == u'{' || last == u',' || (last.isNull() && word != u"default"));
            const bool keyword = !member && !key && ScriptApi::isKeyword(word);
            if(keyword) paint(pos, end, GuiColors::SyntaxKeyword);
            else if(!member && !key && (apiNames_.contains(word.toString()) || isBuiltin(word))) paint(pos, end, GuiColors::SyntaxApi);
            else if(after == u'(' || startsFunction(QStringView{text}.sliced(end, size - end))) paint(pos, end, GuiColors::SyntaxFunction);
            else if(member || key) paint(pos, end, GuiColors::SyntaxField);
            // return /x/ и typeof /x/ -- выражение, а не деление
            afterValue = !keyword || word == u"this" || word == u"true" || word == u"false" || word == u"null";
            pos = end;
        } else {
            afterValue = c == u')' || c == u']' || c == u'}';
            ++pos;
        }
        last = text[std::min(pos, size) - 1];
    }
    return Default;
}

void SyntaxHighlighter::highlightWords(const QString& text, qsizetype begin, qsizetype end) {
    const std::u16string_view data = std::u16string_view{text}.substr(begin, end - begin);
    for(auto [word, letter, number]: ctre::search_all<R"(([A-Z])([+\-]?(?:\d+\.?\d*|\.\d+)))">(data)) {
        const qsizetype start = begin + std::distance(data.data(), word.data());
        // Буква внутри слова -- не адрес: SET_PIN1, SPEED2.
        if(start > 0 && (text[start - 1].isLetter() || text[start - 1] == u'_')) continue;
        const GuiColors::Name color = wordColor(*letter.data());
        const qsizetype stop = start + qsizetype(word.size());
        paint(start, isName(color) ? stop : start + 1, color);
        if(!isName(color)) paint(start + 1, stop, GuiColors::SyntaxNumber);
    }
}

void SyntaxHighlighter::paint(qsizetype begin, qsizetype end, GuiColors::Name color) {
    setFormat(int(begin), int(end - begin), App::settings().guiColor(color));
}
