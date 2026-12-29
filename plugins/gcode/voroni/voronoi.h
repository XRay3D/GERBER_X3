/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 13, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "types.h"
#include "voronoi_boost.h"
#include "voronoi_jc.h"

namespace Voronoi {

class Creator : public GCode::Creator {
public:
    Creator() { }
    ~Creator() override = default;

protected:
    void create(GCode::Job& job) override; // Creator interface
    uint32_t type() override { return VORONOI; }
};

} // namespace Voronoi
