/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 16, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gc_creator.h"

namespace Voronoi {

// Скелет между телами меди: рёбра диаграммы Вороного, по обе стороны от которых
// разные тела. Последней линией -- рамка вокруг всего.
GCode::Lines boostVoronoi(const GCode::Job& job, const GCode::Bodies& copper);

} // namespace Voronoi
