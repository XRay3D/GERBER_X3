/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.14                                                          *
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
    // Общий хвост всех режимов: разложить петли по группам «одна врезка -- один
    // проход» и собрать файл. cutArea -- область, заметённая фрезой.
    void finishPocket(const Tool& tool, Geo::Polygons&& cutArea);

    // Чистовой по стенкам кармана; cutArea -- что выбрано, прирастает заметённым.
    void finishPockets(Geo::Polygons& cutArea);

    // Тела, внутри которых и ходит фреза. Результат живёт в groupedPss.
    const std::vector<Geo::Polygon>& pocketBodies(const double depth);

    // Силуэт детали -- медь без дырок.
    Geo::Polygons solidBodies() const;

    // Обход детали по внешнему контуру -- снаружи и не фиксированными шагами.
    // Петли кладёт в returnPs; swept -- заметённая ими полоса, keepOut --
    // куда после них нельзя вести центр той же фрезы.
    struct ContourPass {
        Geo::Polygons swept;
        Geo::Polygons keepOut;
    };
    ContourPass outerContourPass();

    // Общая область заливки: врезка по телам в несколько потоков, вычет
    // выбранного одной разностью.
    Geo::Polygons fillRegion(const std::vector<Geo::Polygon>& bodies, const Geo::Polygons& forbidden, double minFeature);

    // Ровно steps витков текущей фрезой: изнутри -- в глубь тел, снаружи -- от
    // детали наружу.
    Geo::Polylines fixedStepLoops(const std::vector<Geo::Polygon>& bodies, int steps);

    // Витки внутрь тела, от его стенки; limit == 0 -- до заполнения.
    Geo::Polylines innerLoops(const Geo::Polygon& body, int limit = {}) const;

    // Полоса, которую при steps витках должна выбрать эта фреза, не будь в ней
    // тесных мест.
    Geo::Polygons stepBand(const Tool& tool, const double depth, int steps) const;

    void createFixedSteps(const Tool& tool, const double depth, int steps);
    void createStdFull(const Tool& tool, const double depth);
    // steps == 0 -- до заполнения.
    void createMultiTool(const std::vector<Tool>& tools, double depth, int steps);

protected:
    void create() override; // Creator interface
    uint32_t type() override { return POCKET_OFFSET; }
    bool possibleTest() const override { return true; }
};

} // namespace PocketOffset
