/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once
// Справка программы: окно со справкой всех модулей, ссылки между ними, поиск,
// справка по элементу (F1 и указатель «?»). Только Qt, без зависимостей от
// программы. Справку модуля подключает help_add_module() (cmake/HelpModule.cmake),
// устройство модуля -- helpregistry.h.
//
// Тема -- адрес в справке: "help:<модуль>/<страница>.md#<якорь>". Без страницы
// -- index.md модуля, без якоря -- начало страницы. Внутри страниц ссылки на
// свой модуль относительные ("bridges.md#ширина"), на чужой -- темой.
#include <QPoint>
#include <QString>
#include <functional>

class QAction;
class QObject;
class QWidget;

namespace Help {

// Язык справки ("ru", "en"); страницы, которых нет на нём, -- на русском.
void setLanguage(const QString& language);
// Заголовок окна и начальная страница (кнопка «В начало», справка без темы).
void setTitle(const QString& title);
void setStartTopic(const QString& topic);
// Справка из каталога на диске (doc/ модуля или дерево исходников) --
// перекрывает встроенную; то же делает переменная HELP_DIR.
void addSearchPath(const QString& path);

// Окно справки на теме (пустая -- начальная страница). Окно одно; parent --
// главное окно программы.
void show(const QString& topic = {}, QWidget* parent = nullptr);

// Тема виджета или действия (QAction) -- для F1 и указателя «?». Тем же
// служит строка <!-- help-widget: Класс/objectName --> в самой справке.
void setTopic(QObject* object, const QString& topic);
QString topic(const QObject* object);

// Своё правило для элемента под курсором (например, предмет на сцене
// QGraphicsView): тема или пусто, если правило не про этот виджет.
using Resolver = std::function<QString(QWidget* widget, QPoint globalPos)>;
void addResolver(Resolver resolver);

// Тема элемента: свои правила, тема действия в меню или кнопке, тема виджета
// и его родителей, привязки из справки; пусто -- ничего не нашлось.
QString topicAt(QWidget* widget, QPoint globalPos = {});
// Окно справки на теме элемента (ничего не нашлось -- начальная страница).
void showFor(QWidget* widget, QPoint globalPos = {});

// F1 -- справка по элементу в фокусе, Shift+F1 -- указатель «?». На всё
// приложение, в том числе в диалогах.
void installShortcuts(QWidget* mainWindow);
// «Что это?»: указатель «?», щелчок по элементу открывает справку о нём,
// Esc или правая кнопка -- отмена.
void enterPointerMode();
bool inPointerMode();
QAction* whatsThisAction(QObject* parent);

} // namespace Help
