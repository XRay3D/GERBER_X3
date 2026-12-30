/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "step_reader.h"
#include "step_types.h"

namespace Step {

// Отверстия, которые с этой стороны можно сверлить: ось идёт вдоль взгляда, и
// устье ничем не закрыто. zero -- высота (к зрителю), от которой считается глубина.
std::vector<Hole> openHoles(const M3d::Model& mesh, const std::vector<Solid::Hole>& holes, M3d::View view, double zero);

} // namespace Step
