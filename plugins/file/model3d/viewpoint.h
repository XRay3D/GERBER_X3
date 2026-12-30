/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                                *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "model3d.h"

namespace M3d {

// Точка в координатах вида: x, y -- плоскость вида, w -- к зрителю.
struct ViewPoint {
    double x{}, y{}, w{};
    QPointF flat() const { return {x, y}; }
};

// Оси подобраны так, чтобы вид читался «снаружи» детали, поэтому у обратных
// видов первая ось зеркалится.
inline ViewPoint toView(View v, double x, double y, double z) {
    switch(v) {
    case View::Top   : return {x, y, z};
    case View::Bottom: return {-x, y, -z};
    case View::Front : return {x, z, -y};
    case View::Back  : return {-x, z, y};
    case View::Right : return {y, z, x};
    case View::Left  : return {-y, z, -x};
    default          : return {};
    }
}
inline ViewPoint toView(View v, const QVector3D& p) { return toView(v, p.x(), p.y(), p.z()); }
inline ViewPoint toView(View v, const std::array<double, 3>& p) { return toView(v, p[0], p[1], p[2]); }

} // namespace M3d
