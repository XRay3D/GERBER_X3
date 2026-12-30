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

#include "gc_steps_js.h"

// Скрипт, который пишет УП обработки (scripts/<gcname>.js либо свой, выбранный в
// настройках), и параметры, которые он о себе объявил. Значения параметров у
// каждой обработки свои, даже если скрипт у нескольких один; скрипту они
// приходят как file.options.
namespace GCode::Generator {

// common_gcode.js рядом со скриптом; нет его или это он сам -- пусто.
GGCORE_EXPORT QString commonPath(const QString& path);
GGCORE_EXPORT ScriptInfo read(const QString& path);

// Где в настройках лежат значения параметров обработки.
GGCORE_EXPORT QString optionsGroup(const QString& gcName);
// Они же для выбранного скрипта. Можно звать из расчётного потока.
GGCORE_EXPORT QVariantMap optionValues(const QString& gcName);

} // namespace GCode::Generator
