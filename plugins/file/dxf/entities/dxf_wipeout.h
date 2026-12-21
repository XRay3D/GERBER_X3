/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  * * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once
#include "dxf_entity.h"
namespace Dxf {
struct Wipeout final : Entity {
    using Entity::Entity;
    // Entity interface
    Type type() const override { return Type::WIPEOUT; }
    DxfGo toGo() const override {
        qWarning("%s NOT IMPLEMENTED!", __PRETTY_FUNCTION__);
        return {};
    }
    void parse(CodeData& code) override {
        do {
            code = sp->nextCode();
        } while(code.code() != 0);
    }
};
} // namespace Dxf
