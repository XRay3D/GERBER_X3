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

#include <QString>

// Где лежат файлы программы. В Windows и Linux всё рядом с исполняемым файлом.
// В macOS программа -- это GGEasy.app, и у каждого вида файлов там своё место.
namespace Paths {

QString plugins();   // плагины программы
QString resources(); // то, что программа только читает: переводы, tools.json

// Скрипты и посты: их правит пользователь. Внутрь .app писать нельзя, при
// обновлении его заменяют целиком, и правки пропали бы. Поэтому в macOS они
// лежат в папке настроек программы.
QString scripts();

// Раскладывает вшитые в программу скрипты из ресурсов resources в папку dir.
// Своё программа обновляет до вшитой версии; файл, который правил
// пользователь, не трогает.
void extractScripts(const QString& resources, const QString& dir);

} // namespace Paths
