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

// То же по точкам (jc_voronoi): в диаграмму идут и тела меди, и открытые линии.
// Последними линиями -- рамка вокруг всего.
GCode::Lines jcVoronoi(const GCode::Job& job, const GCode::Bodies& copper, const GCode::Lines& open);

} // namespace Voronoi
