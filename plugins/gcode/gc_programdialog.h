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

class CodeEditor;
class QLabel;
class QTimer;
class QToolButton;

namespace GCode {

class File;
class Viewer3d;

// Просмотр и правка УП: слева текст, справа 3D-вид траектории. Подсветка отрезков
// в 3D и выделение в тексте синхронизированы в обе стороны. Правленый текст
// хранит сам файл (File::setEditedText), окно отдаёт его по ходу набора.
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

    // Устаревшую правку перед записью в файл: взять как есть, вернуть расчётный
    // текст или отменить. false -- не писать.
    static bool resolveStale(File& file, QWidget* parent);

    void setProgram(const QString& text, const QString& windowTitle);

protected:
    bool event(QEvent* event) override;

private:
    int32_t fileId_{-1};
    QString text_;
    CodeEditor* tbCode;
    QToolButton* btnEdit;
    QToolButton* btnRevert;
    QToolButton* btnKeep;
    QLabel* lblState;
    QTimer* editTimer; // набранное отдаётся файлу, когда рука остановилась
    QString calculated_; // текст до правки: вернулись к нему -- правки нет
    bool loading_{};     // текст меняет программа, а не пользователь
    Viewer3d* viewer{};     // nullptr, если OpenGL недоступен
    int centeredLine_{-1};  // строка, на которую уже наведена камера
    bool centeringArmed_{}; // слежение выключено на время смены программы

    void syncViewerFromText();
    void syncTextFromViewer(int lineNo);
    File* file() const;
    void textEdited();
    void commitEdit();
    void updateState();
};

} // namespace GCode
