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

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

struct QMetaObject;
class QJSValue;

// Что программа даёт скриптам: виды скриптов, их объекты и члены этих объектов.
// Отсюда подсказки в редакторе.
//
// Имена и типы регистрирует тот модуль, чьи это скрипты, и берёт их из самих
// привязок -- из метаобъекта, рефлексией, из живого объекта JS, -- поэтому
// устареть они не могут. Подписи и пояснения берутся из справки: таблица или
// список после строки
//     <!-- script-api: Тип -->
// описывает члены этого типа, код в первой ячейке -- подпись, остальное --
// пояснение. Полноту проверяет тест common_scriptapi_help.
//
// Тип -- имя из Kind::types либо number, string, bool, function, any, void.
// «T[]» -- массив: его члены -- у типа Array, где T -- тип элемента.
namespace ScriptApi {

struct Member {
    QString name;
    QString type;       // значение, а у функции -- результат
    bool function{};
    QString argument{}; // функция берёт функцию: тип первого параметра той
    QString signature{}; // «offset(delta)»; пусто -- из справки, нет и там -- имя
    QString text{};      // пояснение; пусто -- из справки
};

struct GGCORE_EXPORT Kind {
    QString id;                     // toolpaths, hooks, posts, generate, shapes
    std::function<QString()> title; // на языке программы
    QString dir;                    // внутри Paths::scripts(); пусто -- сама папка
    QString topic;                  // справка об этих скриптах
    QStringList pages;              // откуда пояснения: темы справки
    QString sample;                 // новый скрипт
    // Как может называться новый файл (без .js); пусто -- как угодно.
    std::function<QStringList()> fileNames;
    // Годен ли сохранённый файл; пусто -- годен, иначе «файл:строка: текст».
    std::function<QString(const QString& path)> check;
    std::function<void()> saved; // файл записан -- применить
    // Выполнить заново на том, что есть в проекте; нет -- запускают в форме.
    std::function<void()> run;

    std::map<QString, QList<Member>> types;
    QList<Member> globals;
    // Функции, которые зовёт сама программа: типы их параметров.
    std::map<QString, QStringList> entries;
    // Параметр с таким именем в прочих функциях, если иначе тип не узнать.
    std::map<QString, QString> names;
    // Массивы со своими полями: тип -- тип элемента.
    std::map<QString, QString> items;
    // Методы типа, доступные и функциями другого: tp.offset(region, d) -- это
    // region.offset(d). Тип -- чьи пояснения подойдут.
    std::map<QString, QStringList> bases;
    // Описания в скрипте: options = [{…}] -- «Option[]», params = { a: {…} } --
    // «Param{}», post = {…} -- «Post».
    std::map<QString, QString> literals;
    // Общий файл, чьи функции видны скрипту (common_gcode.js рядом).
    QString common;

    // «имя тип», «имя() тип» -- функция, «имя(T) тип» -- берёт функцию от T.
    void add(const QString& type, const QStringList& members);
    // Свойства и Q_INVOKABLE; types -- типы того, что в C++ просто QJSValue.
    void addObject(const QString& type, const QMetaObject& object, const std::map<QString, QString>& types);
    // Поля живого объекта. Вложенный становится типом «Тип.поле», если нет
    // описанного раньше типа с тем же составом.
    void addFields(const QString& type, const QJSValue& object);
};

// Регистрация откладывается до первого обращения: к нему загружены плагины и
// открыт проект. Сначала -- с меньшим order: виды (0), потом дополнения к ним.
GGCORE_EXPORT void provide(std::function<void()> provider, int order = 1);

// Виды в порядке регистрации. Ссылки живут до конца программы.
GGCORE_EXPORT Kind& add(Kind kind);
GGCORE_EXPORT const std::vector<std::unique_ptr<Kind>>& kinds();
GGCORE_EXPORT Kind* kind(const QString& id);
// Вид скрипта по его папке; nullptr -- это не скрипт программы.
GGCORE_EXPORT const Kind* kindOf(const QString& path);

// Член типа с подписью и пояснением. «T[]» разбирается здесь же.
GGCORE_EXPORT QList<Member> members(const Kind& kind, const QString& type);
// Члены, о которых в справке ничего нет, и описанные, которых нет в программе.
GGCORE_EXPORT QStringList problems(const Kind& kind);

////////////////////////////////////////////////////////////////////////////////
// Разбор текста скрипта. Скрипт не исполняется и может быть недописан.

struct Completions {
    int start{};   // откуда заменять: начало уже набранного слова
    bool member{}; // после точки
    bool key{};    // поле описания: дальше -- двоеточие
    QList<Member> items;
};

struct Hint {
    Member function;
    int argument{}; // который из параметров сейчас набирают
};

class GGCORE_EXPORT Script {
public:
    // common -- текст Kind::common.
    Script(const Kind& kind, const QString& text, const QString& common = {});
    ~Script();

    // Что можно вписать на этом месте.
    Completions complete(int position) const;
    // Подпись функции, внутри скобок которой стоит курсор.
    std::optional<Hint> hint(int position) const;
    // Что за имя под курсором.
    std::optional<Member> at(int position) const;
    // Имена, которые даёт программа: их красит подсветка.
    static QSet<QString> apiNames(const Kind& kind);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Ошибка синтаксиса: строка (с нуля) и текст. Ничего не исполняет.
struct SyntaxError {
    int line;
    QString text;
};
GGCORE_EXPORT std::optional<SyntaxError> syntaxError(const QString& text);

} // namespace ScriptApi
