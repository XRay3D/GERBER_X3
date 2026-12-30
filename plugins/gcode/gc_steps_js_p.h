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

// Объект, через который сценарий зовёт C++ (в JS он скрыт за методами обёрток,
// см. prelude в gc_steps_js.cpp). Отдельным заголовком ради moc: в самой
// привязке рефлексия, которую ему разбирать незачем.

#include <QJSValue>
#include <QObject>

namespace GCode {

class StepsEngine;

class StepsApi final : public QObject {
    Q_OBJECT
    StepsEngine& run_;

public:
    explicit StepsApi(StepsEngine& run)
        : run_{run} { }

    // Шаг по имени: self -- значение слева, args -- остальные аргументы.
    Q_INVOKABLE QJSValue call(const QString& step, const QJSValue& self, const QJSValue& args);
    // Имена шагов: region | lines | free.
    Q_INVOKABLE QJSValue names(const QString& kind) const;
    // Свойства tp: инструмент, глубина, сторона, направление.
    Q_INVOKABLE QJSValue context() const;

    Q_INVOKABLE QJSValue source();
    Q_INVOKABLE QJSValue open();
    // Значения из сырых данных и обратно.
    Q_INVOKABLE QJSValue lines(const QJSValue& array);
    Q_INVOKABLE QJSValue region(const QJSValue& array);
    Q_INVOKABLE QJSValue toArray(const QJSValue& handle);
    Q_INVOKABLE QJSValue flatten(const QJSValue& handle, double tolerance);
    Q_INVOKABLE void append(const QJSValue& to, const QJSValue& from);
    Q_INVOKABLE int count(const QJSValue& handle);
    Q_INVOKABLE QJSValue measure(const QJSValue& value);

    // Результат обработки.
    // depth -- своя глубина врезки; undefined -- глубина из формы.
    Q_INVOKABLE void cut(const QJSValue& lines, const QJSValue& depth);
    Q_INVOKABLE void cutEach(const QJSValue& lines, const QJSValue& depth);
    Q_INVOKABLE void finish(const QJSValue& lines);
    Q_INVOKABLE QJSValue passes();
    Q_INVOKABLE void setPasses(const QJSValue& array, const QJSValue& depths);
    Q_INVOKABLE double toolDiameter(double depth) const; // на высоте depth от кончика
    Q_INVOKABLE void area(const QJSValue& region);

    Q_INVOKABLE void message(const QString& text);
    Q_INVOKABLE void progress(int value, int max);
};

} // namespace GCode
