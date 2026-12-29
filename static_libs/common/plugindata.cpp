/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "plugindata.h"

#include <QCoreApplication>

// Имя и описание плагина приходят из его метаданных (description.json,
// PLUG_NAME/PLUG_INFO в CMakeLists.txt плагина), а lupdate их не видит.
// Поэтому строки перечислены здесь: добавляя плагин, добавьте и его строки.
[[maybe_unused]] static constexpr const char* pluginStrings[]{
    // Файлы
    QT_TRANSLATE_NOOP("PluginData", "Gerber X3"),
    QT_TRANSLATE_NOOP("PluginData", "Opening GerberX3 files, with support for all kinds of aperture macros and components."),
    QT_TRANSLATE_NOOP("PluginData", "Excellon"),
    QT_TRANSLATE_NOOP("PluginData", "Opening drill files like Excellon"),
    QT_TRANSLATE_NOOP("PluginData", "DXF"),
    QT_TRANSLATE_NOOP("PluginData", "Opening DXF Files"),
    // Обработки
    QT_TRANSLATE_NOOP("PluginData", "Profile"),
    QT_TRANSLATE_NOOP("PluginData", "Pocket Offset"),
    QT_TRANSLATE_NOOP("PluginData", "Pocket Raster"),
    QT_TRANSLATE_NOOP("PluginData", "Drill"),
    QT_TRANSLATE_NOOP("PluginData", "Thermal"),
    QT_TRANSLATE_NOOP("PluginData", "Crosshatch"),
    QT_TRANSLATE_NOOP("PluginData", "Voronoi"),
    QT_TRANSLATE_NOOP("PluginData", "Thread"),
    QT_TRANSLATE_NOOP("PluginData", "Scripted"),
    // Фигуры
    QT_TRANSLATE_NOOP("PluginData", "Circle"),
    QT_TRANSLATE_NOOP("PluginData", "Circle Arc"),
    QT_TRANSLATE_NOOP("PluginData", "Poly Line"),
    QT_TRANSLATE_NOOP("PluginData", "Rectangle"),
    QT_TRANSLATE_NOOP("PluginData", "Text"),
    QT_TRANSLATE_NOOP("PluginData", "Script Shape"),
    QT_TRANSLATE_NOOP("PluginData", "Shape built by a JavaScript script"),
};

QString PluginData::name() const {
    return QCoreApplication::translate("PluginData", info_[u"Name"_s].toString().toUtf8().constData());
}

QString PluginData::description() const {
    return QCoreApplication::translate("PluginData", info_[u"Info"_s].toString().toUtf8().constData());
}
