/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_generator.h"

#include "app.h"
#include "gc_types.h"

#include <QDir>
#include <QFileInfo>

namespace GCode::Generator {

QString commonPath(const QString& path) {
    const QString common = QFileInfo{path}.dir().filePath(u"common_gcode.js"_s);
    return QFileInfo{path}.fileName() != u"common_gcode.js" && QFile::exists(common) ? common : QString{};
}

ScriptInfo read(const QString& path) { return ScriptInfo::read(path, commonPath(path)); }

QString optionsGroup(const QString& gcName) { return u"GCode/ScriptOptions/"_s + gcName; }

QVariantMap optionValues(const QString& gcName) {
    return readOptionValues(optionsGroup(gcName), read(App::gcSettings().scriptPath(gcName)).options);
}

} // namespace GCode::Generator
