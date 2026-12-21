/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_attrib.h"
namespace Dxf {

void Attrib::parse(CodeData& code) {
    do {
        switch(code.code()) {
        default: Entity::parse(code);
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

DxfGo Attrib::toGo() const {
    qInfo("Attrib");
    return {};
}

} // namespace Dxf
