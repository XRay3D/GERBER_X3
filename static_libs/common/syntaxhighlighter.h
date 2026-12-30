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
#pragma once

#include "settings.h"
#include <QSet>
#include <QSyntaxHighlighter>

// Подсветка текста УП, сверловки, Gerber и скриптов: одна на все окна, цвета -- из
// настроек (GuiColors::Syntax*). Отличаются форматы только комментариями и
// расширенными командами, слова «буква + число» разбираются одинаково. JavaScript
// разбирается отдельно.
class SyntaxHighlighter final : public QSyntaxHighlighter {
public:
    enum Format {
        GCode,    // ; и ( ) -- комментарии
        Excellon, // ; -- комментарий
        Gerber,   // G04…* -- комментарий, %…% -- расширенная команда, бывает на несколько строк
        JavaScript,
    };

    SyntaxHighlighter(QTextDocument* document, Format format);
    ~SyntaxHighlighter() override;

    // Перекрасить открытые окна: цвета в настройках сменились.
    static void rehighlightAll();

    // Имена, которые скрипту даёт программа: file, tp, ctx...
    void setApiNames(QSet<QString> names);

protected:
    void highlightBlock(const QString& text) override;

private:
    enum State {
        Default = -1, // так Qt помечает и строку до первой
        Extended,     // строка кончилась внутри %…%
        BlockComment, // внутри /* */
        Template,     // внутри `…`
    };

    void highlightGerber(const QString& text);
    void highlightScript(const QString& text);
    // Код в text[pos, end); возвращает состояние строки.
    int highlightCode(const QString& text, qsizetype pos, qsizetype end);
    // Шаблонная строка с pos до закрывающей `; в ${…} -- снова код.
    // Не закрылась -- end + 1.
    qsizetype highlightTemplate(const QString& text, qsizetype pos, qsizetype end);
    // Слова в text[begin, end).
    void highlightWords(const QString& text, qsizetype begin, qsizetype end);
    void paint(qsizetype begin, qsizetype end, GuiColors::Name color);

    const Format format_;
    QSet<QString> apiNames_;
};
