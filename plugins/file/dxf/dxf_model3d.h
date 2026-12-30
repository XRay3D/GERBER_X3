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

// 3D-геометрия DXF -- многогранные и полигональные сети POLYLINE, 3DFACE --
// в модель, по которой строятся её виды (M3d). Плоские сущности сюда не
// попадают: они рисуются в свой слой.

#include "model3d.h"

namespace Dxf {

using M3d::AllViews;
using M3d::View;
using M3d::viewBit;

struct Face3D;
struct PolyLine;

// POLYLINE с флагом 64 (многогранная сеть) или 16 (полигональная сеть).
void addPolyLine(M3d::Model& mesh, const PolyLine& pl);
// 3DFACE с ненулевой Z.
void addFace3D(M3d::Model& mesh, const Face3D& face);

} // namespace Dxf
