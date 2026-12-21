/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  April 20, 2026                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "dxf_thumbnailimage.h"

namespace Dxf {

SectionTHUMBNAILIMAGE::SectionTHUMBNAILIMAGE(File* file, Codes::iterator from, Codes::iterator to)
    : SectionParser(from, to, file) {
}

} // namespace Dxf
