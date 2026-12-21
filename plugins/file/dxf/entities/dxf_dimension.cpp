/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_dimension.h"
#include "dxf_file.h"

namespace Dxf {

void Dimension::parse(CodeData& code) {
    do {
        switch(code.code()) {
        case BlockName: blockName = code.string(); break;
        default       : Entity::parse(code);
        }
        code = sp->nextCode();
    } while(code.code() != 0);
}

void Dimension::draw(const Placement* outer) const {
    const Blocks& blocks = sp->file->blocks();
    const auto it = blocks.find(blockName);
    if(it == blocks.end()) return;
    if(outer && outer->contains(blockName)) {
        qWarning() << u"DXF: dimension block inserts itself, skipped:"_s << blockName;
        return;
    }
    // Блок размера начерчен уже на своём месте, сдвигать его не надо.
    Placement at = outer ? *outer : Placement{};
    at.blockName = blockName;
    at.outer = outer;
    for(const Entity* entity: it->second->entities)
        if(!entity->hidden) entity->draw(&at);
}

} // namespace Dxf
