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

bool isKeyword(QStringView word) {
    static const QSet<QStringView> words{
        u"await", u"async", u"break", u"case", u"catch", u"class", u"const", u"continue", u"debugger", u"default",
        u"delete", u"do", u"else", u"extends", u"false", u"finally", u"for", u"function", u"get", u"if",
        u"in", u"instanceof", u"let", u"new", u"null", u"of", u"return", u"set", u"static", u"super",
        u"switch", u"this", u"throw", u"true", u"try", u"typeof", u"undefined", u"var", u"void", u"while",
        u"with", u"yield"};
    return words.contains(word);
}

bool isNamePart(QChar c) { return c.isLetterOrNumber() || c == u'_' || c == u'$'; }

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
    // До закрывающей кавычки включительно; не закрылась -- size + 1.
    auto quoted = [&](qsizetype pos, QChar quote) {
        for(; pos < size; ++pos) {
            if(text[pos] == u'\\') ++pos;
            else if(text[pos] == quote) return pos + 1;
        }
        return size + 1;
    };
    auto paintTo = [&](qsizetype begin, qsizetype end, GuiColors::Name color) {
        paint(begin, std::min(end, size), color);
        return end;
    };

    int state = Default;
    qsizetype pos{};
    if(previousBlockState() == BlockComment) {
        const qsizetype close = text.indexOf(u"*/");
        if(close < 0) state = BlockComment;
        pos = paintTo(0, close < 0 ? size : close + 2, GuiColors::SyntaxComment);
    } else if(previousBlockState() == Template) {
        const qsizetype end = quoted(0, u'`');
        if(end > size) state = Template;
        pos = paintTo(0, end, GuiColors::SyntaxString);
    }

    // Косая черта после значения -- деление, иначе -- начало регулярного выражения.
    bool afterValue{};
    while(pos < size) {
        const QChar c = text[pos];
        if(c.isSpace()) {
            ++pos;
        } else if(QStringView{text}.sliced(pos).startsWith(u"//")) {
            pos = paintTo(pos, size, GuiColors::SyntaxComment);
        } else if(QStringView{text}.sliced(pos).startsWith(u"/*")) {
            const qsizetype close = text.indexOf(u"*/", pos + 2);
            if(close < 0) state = BlockComment;
            pos = paintTo(pos, close < 0 ? size : close + 2, GuiColors::SyntaxComment);
        } else if(c == u'"' || c == u'\'' || c == u'`') {
            const qsizetype end = quoted(pos + 1, c);
            if(end > size && c == u'`') state = Template;
            pos = paintTo(pos, end, GuiColors::SyntaxString);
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
            while(end < size && (isNamePart(text[end]) || text[end] == u'.' || ((text[end] == u'-' || text[end] == u'+') && text[end - 1].toLower() == u'e' && !text.startsWith(u"0x")))) ++end;
            pos = paintTo(pos, end, GuiColors::SyntaxNumber);
            afterValue = true;
        } else if(isNamePart(c)) {
            qsizetype end = pos + 1;
            while(end < size && isNamePart(text[end])) ++end;
            const QString word = text.sliced(pos, end - pos);
            const bool member = pos > 0 && text[pos - 1] == u'.' && (pos < 2 || text[pos - 2] != u'.');
            const bool keyword = !member && isKeyword(word);
            if(keyword) paint(pos, end, GuiColors::SyntaxKeyword);
            else if(!member && apiNames_.contains(word)) paint(pos, end, GuiColors::SyntaxApi);
            // return /x/ и typeof /x/ -- выражение, а не деление
            afterValue = !keyword || word == u"this" || word == u"true" || word == u"false" || word == u"null";
            pos = end;
        } else {
            afterValue = c == u')' || c == u']' || c == u'}';
            ++pos;
        }
    }
    setCurrentBlockState(state);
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
