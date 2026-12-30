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

// Кривые эскизов, лежащие в одной плоскости, сцепленные концами.
struct SketchPlane {
    double height; // к зрителю
    Geo::Polylines lines;
};

// Эскизы, нарисованные в плоскостях, на которые смотрит этот вид, от ближней к
// зрителю. use -- брать ли эскизы детали.
std::vector<SketchPlane> sketchPlanes(const std::vector<Sketch>& sketches, M3d::View view, const std::function<bool(const Sketch&)>& use);

} // namespace Step
