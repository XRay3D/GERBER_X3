/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                         *
 * Date      :  December 27, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <QStringList>

// Где лежат файлы программы. То, что она только читает, в Windows и Linux рядом с
// исполняемым файлом, а в macOS -- по своим местам внутри GGEasy.app.
namespace Paths {

QString plugins();   // плагины программы
QString resources(); // то, что программа только читает: переводы, tools.json

// Скрипты и посты: их правит пользователь, поэтому лежат они в папке данных
// программы, рядом с базой инструментов, а не с исполняемым файлом: новая версия
// ставится в новую папку, а в .app писать и вовсе нельзя.
QString scripts();
// Где они лежали в 1.0.1 и раньше (пусто -- нигде). Нужно только для переноса.
QString oldScripts();
// Перенести из прежней папки своё и правленое. Есть новая папка -- не делает ничего.
void adoptScripts(const QString& from, const QString& to);

// Раскладывает вшитые в программу скрипты из ресурсов resources в папку dir:
//   - файла нет или его не меняли -- кладёт вшитую версию, такой же пропускает;
//   - пользователь менял, а вшитый всё тот же -- не трогает;
//   - пользователь менял, а в новой программе он другой -- заменяет, прежний
//     сохраняет в scripts/backup.
// Возвращает заменённые с сохранением; за весь запуск они в replacedScripts().
QStringList extractScripts(const QString& resources, const QString& dir);
QStringList& replacedScripts();

// Сохранить копию скрипта в scripts/backup/<время запуска>/. Пусто -- не вышло.
QString backupScript(const QString& path);
// Вшитая версия скрипта -- путь в ресурсах; пусто -- скрипт пользователя.
QString scriptOrigin(const QString& path);

} // namespace Paths
