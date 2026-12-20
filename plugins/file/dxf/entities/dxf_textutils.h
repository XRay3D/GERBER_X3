/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "geo/polygon.h"

class QPainterPath;
class QString;

namespace Dxf {

// Заливка текста по контурам глифов. Обход у них задан форматом шрифта и
// зеркалом трансформа, а канон Geo читает контур по часовой как пустоту --
// напрямую в Geo::Polygons строка с таким обходом не давала ничего.
Geo::Polygons textFill(const QPainterPath& path);

// TEXT: коды %% заменены знаками, подчёркивания и прочее отброшены.
QString plainText(const QString& raw);

// MTEXT без кодов форматирования: остаются строки, разделённые '\n'.
QString plainMText(const QString& raw);

} // namespace Dxf
