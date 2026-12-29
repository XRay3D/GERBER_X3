/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.0                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gc_creator.h"
#include "gc_file.h"
#include "gc_steps.h"

namespace PocketOffset {

constexpr auto POCKET_OFFSET = "PocketOffset"_hash32;

class[[= Serial::name("PocketOffset")]] File final : public GCode::File {
public:
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    explicit File();
    explicit File(GCode::Params&& gcp);
    QIcon icon() const override { return QIcon::fromTheme(u"pocket-path"_s); }
    uint32_t type() const override { return POCKET_OFFSET; }
    void createGi() override;
};

class Creator : public GCode::Creator {
public:
    using GCode::Creator::Creator;

    static inline const QString OffsetSteps = u"OffsetSteps"_s;
    static inline const QString SkipShort = u"SkipShort"_s; // мм, 0 -- дорабатывать всё

private:
    // Общий хвост режимов с одной фрезой: разложить петли по врезкам «одна
    // врезка -- один проход», чистовой, файл. cutArea -- заметённое фрезой.
    void finishPocket(GCode::Job& job, const GCode::Finish& finish, const GCode::Cutter& cutter, GCode::Lines&& loops, GCode::Region&& cutArea);

    // source -- что выбирать: выделенное, а с чистовым -- оно же за вычетом припуска.
    void createFixedSteps(GCode::Job& job, const GCode::Region& source, const GCode::Finish& finish, int steps);
    void createStdFull(GCode::Job& job, const GCode::Region& source, const GCode::Finish& finish);
    // steps == 0 -- до заполнения.
    void createMultiTool(GCode::Job& job, const GCode::Region& source, const GCode::Finish& finish, int steps);

protected:
    void create(GCode::Job& job) override; // Creator interface
    uint32_t type() override { return POCKET_OFFSET; }
    bool possibleTest() const override { return true; }
};

} // namespace PocketOffset
