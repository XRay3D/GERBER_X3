/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "gc_creator.h"
#include "gc_file.h"

// Программная обработка: пути строит сценарий scripts/toolpaths/<имя>.js теми
// же шагами ядра, из которых собраны встроенные обработки (gc_steps.h), и
// называет готовую стратегию вывода. Текст УП сценарий не пишет: его делает
// scripts/toolpath.js общими стратегиями common_gcode.js и пост.

namespace Toolpath {

constexpr auto TOOLPATH = "Toolpath"_hash32;

class [[= Serial::name("Toolpath")]] File final : public GCode::File {
public:
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    explicit File();
    explicit File(GCode::Params&& gcp);
    QIcon icon() const override { return QIcon::fromTheme(u"script-path"_s); }
    uint32_t type() const override { return TOOLPATH; }
    void createGi() override;
};

class Creator : public GCode::Creator {
public:
    // Сценарий (имя файла) и его значения -- под тем же ключом (storeOptions).
    static inline const QString Script = u"Script"_s;
    // Что сценарий выбрал: стратегия вывода и кирпичи вида на сцене.
    static inline const QString Strategy = u"Strategy"_s;
    static inline const QString View = u"View"_s;
    static inline const QString Depths = u"Depths"_s; // свои глубины врезок через пробел

    static inline const QStringList strategies{u"profile"_s, u"pocket"_s, u"raster"_s};

protected:
    void create(GCode::Job& job) override;
    uint32_t type() override { return TOOLPATH; }
};

} // namespace Toolpath
