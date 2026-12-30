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
#pragma once

#include "ggcore_export.h"

#include <QObject>
#include <QSet>
#include <functional>

class QJSEngine;
class QWidget;

// Отладчик скриптов: точки останова, шаги, стек, значения. Открытого способа у
// QJSEngine нет, внутренний есть не во всякой сборке Qt: нет его -- available()
// ложно, и всё остальное молчит.
//
// Скрипт останавливается в настоящем запуске, на том месте, где его зовёт
// программа. Поток расчёта на остановке просто ждёт. Главный поток крутит цикл
// событий, но ввод принимает только окно отладчика: остальная программа в это
// время посреди вызова скрипта, и трогать её нельзя.
class GGCORE_EXPORT JsDebugger final : public QObject {
    Q_OBJECT
public:
    static JsDebugger& instance();
    static bool available();
    // Режим отладки включён. Из любого потока.
    static bool enabled();
    // Следить за движком: сразу после создания, до первого evaluate(). Вне режима
    // отладки не делает ничего, и скрипт идёт с обычной скоростью.
    static void attach(QJSEngine& engine);
    // Стоит скрипт главного потока: движки сейчас удалять нельзя.
    static bool holdsGui();
    // Скрипт этого движка остановил пользователь.
    static bool stopped(const QJSEngine& engine);

    void setEnabled(bool enabled);
    void setPauseOnErrors(bool pause);
    // Кому на остановке принимать ввод.
    void setWindow(QWidget* window) { window_ = window; }

    // Строки -- с нуля.
    void setBreakpoints(const QString& path, const QSet<int>& lines);
    QSet<int> breakpoints(const QString& path) const;

    struct Frame {
        QString function; // пусто -- верхний уровень файла
        QString path;
        int line;
    };
    struct Value {
        QString name;
        QString text;
        int handle{-1}; // есть что раскрыть: для members()
    };
    struct Pause {
        QList<Frame> stack; // верхний -- где стоит
        QString error;      // остановились на ошибке
    };

    enum Step {
        Continue,
        Over,
        Into,
        Out,
        Stop, // прервать скрипт
    };

    bool isPaused() const;
    void resume(Step step);

    using Values = std::function<void(const QList<Value>&)>;
    // Только на остановке; ответ -- в главном потоке, у стоящего расчёта -- позже.
    void locals(int frame, Values answer);
    void members(int handle, Values answer);
    void evaluate(int frame, const QString& expression, Values answer);

signals:
    void enabledChanged(bool enabled);
    void paused(const JsDebugger::Pause& pause);
    void resumed();
    void printed(const QString& text, bool error); // console.log и прочее

private:
    JsDebugger();
    class Hook;
    friend class Hook;
    struct State;
    static State& state();

    void ask(std::function<QList<Value>(Hook&)> job, Values answer);
    bool eventFilter(QObject* object, QEvent* event) override;

    QWidget* window_{};
};
