/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2026                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once
// Все модули справки программы. Модуль -- каталог doc/ рядом с исходниками
// приложения, плагина или библиотеки:
//   doc/help.json      {"id", "title", "group", "order", "pages": [...]}
//   doc/<язык>/*.md    страницы, первая -- index.md
//   doc/<язык>/images/ снимки
// В сборку каталог попадает ресурсами :/help/<id>/ (help_add_module в
// cmake/HelpModule.cmake), и реестр находит его сам: плагин, загруженный до
// открытия справки, уже в ней. Каталоги на диске (addSearchPath, HELP_DIR)
// перекрывают одноимённые модули из ресурсов -- справку можно править без
// пересборки.
#include "helpdoc.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <memory>
#include <vector>

namespace Help {

struct Module {
    QString id;
    QString title;
    QString group;
    int order{};
    QStringList pages; // порядок страниц; index.md первая
    QString root;      // ":/help/<id>" или каталог doc/ на диске
    bool onDisk{};
};

struct Page {
    const Module* module{};
    QString name;  // "index.md"
    QString file;  // путь с учётом языка
    QString title; // первый заголовок 1-го уровня или имя файла
    std::vector<Section> sections;
};

class Registry {
public:
    static Registry& instance();

    // Язык страниц; нет страницы на нём -- русская (FallbackLanguage).
    static constexpr auto FallbackLanguage = "ru";
    void setLanguage(const QString& language);
    QString language() const { return language_; }

    // Каталог doc/ модуля или дерево, в котором искать */doc/help.json.
    void addSearchPath(const QString& path);
    QStringList searchPaths() const { return searchPaths_; }

    // Перечитать модули и страницы (плагины догрузились, справку поправили).
    void reload();

    const std::vector<std::unique_ptr<Module>>& modules();
    const Module* module(const QString& id);
    // Страницы всех модулей в порядке содержания, разобранные.
    const std::vector<Page>& pages();
    const Page* page(const QString& moduleId, const QString& name);

    // Файл страницы на текущем языке или на запасном; пусто -- страницы нет.
    QString pageFile(const Module& module, const QString& name) const;

    // Тема -- адрес в справке: "help:<id>/<страница>#<якорь>" (или без
    // "help:"; без страницы -- index.md). Возвращает адрес qrc:/ или file:,
    // недействительный -- если нет модуля или страницы.
    QUrl url(const QString& topic);
    // Обратно: адрес -> "help:<id>/<страница>#<якорь>"; пусто -- не справка.
    QString topic(const QUrl& url);
    const Page* pageAt(const QUrl& url);

    // Привязки виджетов: "<Класс>/<objectName>" или "<Класс>" -> тема.
    const QHash<QString, QString>& bindings();

    // Ошибки разбора help.json и т.п. -- для проверки ссылок.
    const QStringList& problems() const { return problems_; }

private:
    Registry();
    void scan();
    void scanDir(const QString& dir, bool onDisk);
    void addModule(const QString& root, bool onDisk);
    void parsePages();

    QString language_{QString::fromLatin1(FallbackLanguage)};
    QStringList searchPaths_;
    std::vector<std::unique_ptr<Module>> modules_;
    std::vector<Page> pages_;
    QHash<QString, QString> bindings_;
    QStringList problems_;
    bool scanned_{};
    bool parsed_{};
};

QString localPath(const QUrl& url); // qrc:/a -> :/a, file:/a -> /a

} // namespace Help
