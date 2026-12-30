/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.14                                                          *
 * Date      :  December 26, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include "geo/boolean.h"

#include <QString>
#include <span>

namespace Shapes {

// Булева операция над выделенным. Одни фигуры -- на месте исходных встаёт
// результат ломаными (нетронутые фигуры остаются собой); «Объединение» ещё и
// сшивает открытые линии, чьи концы сходятся в допуске склейки проекта. Если
// выделена и медь файлов -- меняется она, а фигуры только режут её; то же с
// контурами файлов. Контуры без фигур сочетаются между собой либо режут медь.
//
// Операнд -- фигура или целая группа. Всё -- один шаг отмены с названием title.
// Возвращает пустую строку или причину, по которой ничего не сделано.
GGCORE_EXPORT QString combine(Geo::ClipType_ type, const QString& title);

GGCORE_EXPORT QString groupSelected();
GGCORE_EXPORT QString ungroupSelected();
void ungroup(std::span<const int32_t> groups);

} // namespace Shapes
