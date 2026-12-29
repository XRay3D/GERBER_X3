/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gc_creator.h"

namespace Drilling {

// Отверстия, которые не сверлят, а фрезеруют: обходом по контуру или карманом.
// Пути считает сама сверловка из общих шагов (gc_steps.h), УП -- её же: правка
// открывает форму сверловки с таблицей, текст пишет drilling.js.
class Creator final : public GCode::Creator {
public:
    // Чем фрезеруется отверстие; нет ключа -- УП сверлит.
    static inline const QString HoleMilling = u"HoleMilling"_s;
    enum Milling : int {
        Drill,
        Profile,
        Pocket,
    };

protected:
    void create(GCode::Job& job) override;
    bool possibleTest() const override { return true; }
};

} // namespace Drilling
