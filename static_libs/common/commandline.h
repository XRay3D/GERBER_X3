/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                          *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include <QString>
#include <QStringList>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

// Команды сценария: что умеет командная строка и как об этом узнаёт программа.
// Каждый плагин отдаёт свои команды (AbstractFilePlugin::commands), общие --
// у главного окна (ggeasy/cli.cpp). Разбор строк, очередь и справка -- там же,
// по описаниям отсюда.
//
// Тексты здесь английские и не переводятся: --help печатается до загрузки
// переводов, а сценарий и его вывод не должны зависеть от языка программы.
namespace Cli {

// Команда не выполнена: остановка сценария, код возврата 1.
class GGCORE_EXPORT Error : public std::runtime_error {
public:
    explicit Error(const QString& message);
    ~Error() override; // ключевая функция: тип один на программу и все плагины
    QString message() const { return QString::fromUtf8(what()); }
};

// Команда записана неверно: нет такого параметра, значения. Код возврата 2.
class GGCORE_EXPORT UsageError : public Error {
public:
    using Error::Error;
    ~UsageError() override;
};

struct Param {
    // "tool.<diameter>" -- начало до «<» и любое продолжение.
    QString name;
    QString value;       // что писать после «=»: "yes|no", "<mm>"
    QString help;
    QString byDefault{}; // пусто -- умолчания нет
    bool required{};
    bool many{};         // можно повторять

    bool matches(const QString& given) const {
        const qsizetype open = name.indexOf(u'<');
        return open < 0 ? given == name : given.startsWith(name.first(open)) && given.size() > open;
    }
};

// Параметры, как их написали, в порядке записи.
class GGCORE_EXPORT Values {
public:
    std::vector<std::pair<QString, QString>> items;

    bool has(const QString& name) const;
    QString value(const QString& name, const QString& byDefault = {}) const;
    QStringList all(const QString& name) const;
};

struct Command {
    QString name;
    QString help;
    std::vector<Param> params; // первый можно писать без имени: open board.gbr
    std::function<void(const Values&)> run; // ошибку бросает: Error, UsageError
};

// Идёт сценарий (--batch, -c, --script): на вопросы отвечать некому. Окна
// сообщений закрываются сами, а их текст становится ошибкой команды.
GGCORE_EXPORT bool active();
GGCORE_EXPORT void start(); // после QApplication, до загрузки плагинов
GGCORE_EXPORT void stop();  // сценарий кончился, окно осталось человеку

// Ошибка, которую бросить нельзя: из слота, из цикла событий.
GGCORE_EXPORT void fail(const QString& message);
// Бросить накопленное fail() и закрытыми окнами; пусто -- вернуться молча.
GGCORE_EXPORT void check();

// Крутить события, пока не станет готово.
GGCORE_EXPORT void wait(const std::function<bool()>& ready);

// Строка о сделанном -- в stdout.
GGCORE_EXPORT void print(const QString& text);

// Разбор значений; name -- для сообщения об ошибке.
GGCORE_EXPORT double toNumber(const QString& name, const QString& value);
GGCORE_EXPORT int toInt(const QString& name, const QString& value);
GGCORE_EXPORT bool toBool(const QString& name, const QString& value);
GGCORE_EXPORT std::pair<double, double> toPair(const QString& name, const QString& value, QChar separator = u',');
GGCORE_EXPORT int toChoice(const QString& name, const QString& value, const QStringList& choices);
// Имя подходит под образец с * и ?.
GGCORE_EXPORT bool fits(const QString& mask, const QString& name);
// Число без хвоста нулей.
GGCORE_EXPORT QString number(double value);

} // namespace Cli
