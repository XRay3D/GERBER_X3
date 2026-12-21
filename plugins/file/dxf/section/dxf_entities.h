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
#pragma once

#include "dxf_block.h"
#include "dxf_codedata.h"
#include "dxf_sectionparser.h"
#include "entities/dxf_entity.h"

namespace Dxf {

class File;
struct Entity;

struct SectionENTITIES final : SectionParser {
    friend Block;
    explicit SectionENTITIES(File* file, Codes::iterator from, Codes::iterator to);
    SectionENTITIES(Blocks& blocks, CodeData& code, SectionParser* sp);

    virtual ~SectionENTITIES();
    // Section interface
    void parse() override;

private:
    std::shared_ptr<Entity> entityParse(CodeData& code);
    // Разобрать элемент и взять его в файл; негодный -- пропустить (nullptr).
    Entity* parseEntity(CodeData& code);
    Entities entities;
    Entity::Type key;
    SectionParser* sp;
    Blocks& blocks;
};

} // namespace Dxf
