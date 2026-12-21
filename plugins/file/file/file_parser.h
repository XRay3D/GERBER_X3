/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  April 20, 2026                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "file_types.h"

class AbstractFile;
class AbstractFilePlugin;

namespace TmpFile {

class Parser {
    AbstractFilePlugin* const interface;

public:
    explicit Parser(AbstractFilePlugin* const interface);
    AbstractFile* parseFile(const QString& fileName);

protected:
    File* file = nullptr;
};

} // namespace TmpFile
