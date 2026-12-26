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

#include <QString>
#include <span>

namespace Shapes {

// Возвращают пустую строку или причину, по которой ничего не сделано.
GGCORE_EXPORT QString groupSelected();
GGCORE_EXPORT QString ungroupSelected();
void ungroup(std::span<const int32_t> groups);

} // namespace Shapes
