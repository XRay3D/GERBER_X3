/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_blocks.h"
#include "dxf_file.h"

namespace Dxf {
SectionBLOCKS::SectionBLOCKS(File* file, Codes::iterator from, Codes::iterator to)
    : SectionParser(from, to, file)
    , blocks(file->blocks()) {
    parse();
}

void SectionBLOCKS::parse() {
    CodeData code;
    while(hasNext()) {
        code = nextCode();
        if(!code.isMark(u"BLOCK")) continue;
        auto block = new Block{blocks, this};
        if(!block->blockName.isEmpty()) {
            delete std::exchange(blocks[block->blockName], block); // имя повторилось -- верен последний
        } else { // вставить такой блок всё равно некому
            delete block;
            qWarning() << u"DXF: block without a name skipped"_s;
        }
    }
}

} // namespace Dxf
