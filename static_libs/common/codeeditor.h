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
#pragma once

#include "ggcore_export.h"
#include <QPlainTextEdit>
#include <QSet>

class QLineEdit;

// Редактор текста с номерами строк: скрипты и тексты УП. Подсветку даёт
// SyntaxHighlighter, всё остальное -- здесь: отступы, скобки, комментирование
// (Ctrl+/), поиск и замена (Ctrl+F, Ctrl+H, F3), размер шрифта (Ctrl+колесо),
// подчёркнутые ошибки, точки останова и строка, на которой стоит отладчик.
// Строки везде с нуля.
class GGCORE_EXPORT CodeEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit CodeEditor(QWidget* parent = nullptr);
    ~CodeEditor() override;

    // Чем начинается комментарий до конца строки; пусто -- комментировать нечем.
    void setLineComment(const QString& prefix) { lineComment_ = prefix; }
    // Язык со скобками: отступы, закрывающие скобки и кавычки ставятся сами.
    void setProgramming(bool programming) { programming_ = programming; }
    // Цвет текущих строк; без него -- бледный цвет выделения.
    void setCurrentLineColor(const QColor& color);
    // Кегль -- один на все редакторы, запоминается.
    void setCodeFontSize(int points);

    // Показать другой текст: у документа своя раскладка QPlainTextDocumentLayout.
    void showDocument(QTextDocument* document);
    // Заменить текст, сохранив место: строку, столбец и прокрутку.
    // undoable -- одним шагом отмены, иначе история начинается заново.
    void replaceText(const QString& text, bool undoable = false);
    // Привести строки [first, last] к виду lines, где отличаются только пробелы, а
    // лишние пустые убрать. Меняются одни пробелы, одним шагом отмены, поэтому
    // курсор, выделение и точки останова остаются при своём коде.
    static void respace(QTextDocument& document, const QStringList& lines, const QSet<int>& superfluous, int first, int last);
    int currentLine() const { return textCursor().blockNumber(); }
    // Показать строку посередине; column < 0 -- выделить её целиком.
    void goTo(int line, int column = 0);

    struct Mark {
        int line;
        int column; // < 0 -- вся строка
        QString message;
    };
    void setErrors(QList<Mark> errors);

    // Точки останова: щелчок на поле слева и F9. Держатся за строку текста и
    // едут вместе с ней.
    void setBreakpointsEnabled(bool enabled);
    void setBreakpoints(const QSet<int>& lines);
    QSet<int> breakpoints() const;
    void toggleBreakpoint(int line);
    // Строка, на которой стоит отладчик; -1 -- не стоит.
    void setExecutionLine(int line);

    void showFind(bool replace);

signals:
    void breakpointsChanged();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool event(QEvent* event) override;
    // Слева от текста: номера, точки, стрелка.
    int gutterWidth() const;

    const QString& lineComment() const { return lineComment_; }

private:
    class Gutter;
    class FindBar;
    friend class Gutter;
    friend class FindBar;

    void paintGutter(QPaintEvent* event);
    void layoutPanes();
    void updateExtraSelections();
    void matchBracket(QList<QTextEdit::ExtraSelection>& selections) const;
    QTextCursor lineCursor(int line) const;
    // f(курсор строки) для каждой строки выделения, одним шагом отмены.
    template <typename F>
    void forSelectedLines(F&& f);
    void toggleComment();
    void indent(bool deeper);
    void newLine();
    bool closePair(const QString& typed);

    Gutter* gutter_{};
    FindBar* findBar_{};
    QString lineComment_;
    QColor currentLineColor_;
    QList<Mark> errors_;
    int executionLine_{-1};
    bool programming_{};
    bool breakpointsEnabled_{};
};
