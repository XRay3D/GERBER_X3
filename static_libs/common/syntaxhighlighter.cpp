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
