/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 11, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <QDialog>
#include <QSyntaxHighlighter>

class QTextDocument;
class QTextBrowser;

namespace GCode {

class File;
class Viewer3d;

// Просмотр УП: слева текст с подсветкой синтаксиса, справа 3D-вид траектории.
// Подсветка отрезков в 3D и выделение в тексте синхронизированы в обе стороны.
class Dialog : public QDialog {
    Q_OBJECT
public:
    Dialog(const QString& text, const QString& windowTitle, QWidget* parent = nullptr);
    ~Dialog() override;

    // Окно на файл ровно одно. Реестр держит сам Dialog, а не место вызова:
    // обновлять и закрывать его надо из File::regenerate и из деструктора узла,
    // и обоим неоткуда узнать про чужую статическую карту.
    static Dialog* showFor(int32_t fileId, const QString& text, const QString& windowTitle, QWidget* parent);
    // Текст УП пересобран (зовёт File::regenerate) -- показать новый, сохранив
    // место в тексте и камеру. Окна для файла нет -- ничего не делает.
    static void programChanged(const File& file);
    // Файл удалён -- смотреть больше нечего.
    static void programClosed(int32_t fileId);

    void setProgram(const QString& text, const QString& windowTitle);

private:
    int32_t fileId_{-1};
    QString text_;
    QTextEdit* tbLine;
    QTextBrowser* tbCode;
    Viewer3d* viewer{};     // nullptr, если OpenGL недоступен
    int centeredLine_{-1};  // строка, на которую уже наведена камера
    bool centeringArmed_{}; // слежение выключено на время смены программы

    void syncViewerFromText();
    void syncTextFromViewer(int lineNo);
    void updateExtraSelections();
};

class Highlighter final : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit Highlighter(QTextDocument* parent);

protected:
    // QSyntaxHighlighter interface
    void highlightBlock(const QString& text) override final;
};

} // namespace GCode
