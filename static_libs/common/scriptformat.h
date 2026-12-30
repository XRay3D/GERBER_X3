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

#include <QSet>
#include <QStringList>
#include <optional>

namespace ScriptApi {

// Текст с ровными отступами и пробелами. Меняются только они: сами лексемы и
// переносы строк -- как у автора, поэтому выполняется скрипт по-прежнему.
struct Formatted {
    QStringList lines;     // ровно столько же строк, сколько было
    QSet<int> superfluous; // лишние пустые: вторая подряд, в начале и в конце
    QString text() const;
};

// nullopt -- скобки не сходятся, форматировать нечего.
//
// Отступ -- четыре пробела на скобку и на тело без скобок. Продолжение
// выражения сохраняет свой сдвиг от его начала, а столбцы, выровненные в
// соседних строках, остаются столбцами.
GGCORE_EXPORT std::optional<Formatted> format(const QString& text);

} // namespace ScriptApi
