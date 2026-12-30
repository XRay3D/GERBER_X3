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

#include <QWidget>
#include <map>

class CodeEditor;
class QFileSystemWatcher;
class QLabel;
class QSplitter;
class QTextDocument;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;
namespace ScriptApi {
struct Kind;
}

// Редактор скриптов: одно окно на все скрипты программы. Слева -- список по
// видам (ScriptApi::kinds()), справа -- текст с подсказками. Правленое, но не
// сохранённое живёт здесь же, пока окно не закрыто: файлы на диске меняет только
// «Сохранить», а формы, фигуры и УП перечитывают их сами.
class GGCORE_EXPORT ScriptEditor : public QWidget {
    Q_OBJECT
public:
    // Показать окно на этом скрипте (пусто -- на прошлом). Нет такого файла --
    // начнётся новый, с образцом. Над модальным окном редактор становится его
    // дочерним, чтобы им можно было пользоваться, и после него возвращается.
    static ScriptEditor* open(const QString& path = {});
    // Программа закрывается: спросить о несохранённом. false -- остаёмся.
    static bool canClose();

    QString currentPath() const { return current_; }
    CodeEditor* editor() const { return edit_; }

    void showScript(const QString& path);
    bool save(const QString& path);

signals:
    void scriptSaved(const QString& path);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool event(QEvent* event) override;

private:
    explicit ScriptEditor(QWidget* parent);
    ~ScriptEditor() override;

    struct Buffer {
        const ScriptApi::Kind* kind{};
        QTextDocument* document{};
        QByteArray disk;  // файл, каким он прочитан или записан
        bool exists{};    // файл на диске есть
        bool crlf{};
        int position{}, scroll{};
        QTreeWidgetItem* item{};
    };

    Buffer* buffer(const QString& path);
    Buffer& load(const QString& path, const ScriptApi::Kind& kind);
    void drop(const QString& path);
    bool modified(const Buffer& buffer) const;
    bool maybeSave();

    void fillTree();
    void updateItem(const QString& path);
    void updateState();
    void checkSyntax();
    void showProblem(const QString& text, int line = -1);
    void diskChanged();

    void createScript();
    void restoreScript();
    void deleteScript();

    std::map<QString, Buffer> buffers_;
    QString current_;
    CodeEditor* edit_{};
    QTreeWidget* tree_{};
    QLabel* lblPath_{};
    QLabel* lblProblem_{};
    QSplitter* splitter_{};
    QTimer* syntaxTimer_{};
    QTimer* diskTimer_{};
    QFileSystemWatcher* watcher_{};
    QAction* actSave_{};
    QAction* actRestore_{};
    QAction* actDelete_{};
    bool asking_{};
};
