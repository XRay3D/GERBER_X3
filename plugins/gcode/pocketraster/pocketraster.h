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
#pragma once

#include "gc_creator.h"
#include "gc_file.h"

namespace PocketRaster {

constexpr auto POCKET_RASTER = "PocketRaster"_hash32;

class Creator : public GCode::Creator {
public:
    Creator() { }
    ~Creator() override = default;

    static inline const QString AccDistance = u"AccDistance"_s;
    static inline const QString Fast = u"Fast"_s;
    static inline const QString Pass = u"Pass"_s;
    static inline const QString UseAngle = u"UseAngle"_s;
    static inline const QString OneWay = u"OneWay"_s;     // HLDI: луч только при ходе в одну сторону
    static inline const QString SpotScan = u"SpotScan"_s; // угол и шаг -- по пятну лазера

    // Самая быстрая засветка вытянутым пятном: строки поперёк его длинной
    // стороны, и полоса за проход -- вся эта сторона. Шаг вырастает во столько
    // же раз, так что перекрытие строк остаётся заданным. angle -- для UseAngle.
    struct Scan {
        double angle;
        double step;
        double gain; // во сколько раз меньше строк
    };
    static std::optional<Scan> spotScan(const Tool& tool, bool mirrored);

    enum {
        NoProfilePass,
        First,
        Last
    };
    // Creator interface
protected:
    void create() override; // Creator interface
    uint32_t type() override;
    bool possibleTest() const override { return true; }

private:
    void createRaster(const Tool& tool, const double depth, const double angle, const int prPass);
    void createRasterAccLaser(const Tool& tool, const double depth, double angle, const int prPass);
    void addAcc(Geo::Polylines& src, const double accDistance, bool oneWay);
};

class [[= Serial::name("PocketRaster")]] File final : public GCode::File {
public:
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    explicit File();
    explicit File(GCode::Params&& gcp);
    QIcon icon() const override { return QIcon::fromTheme(u"raster-path"_s); }
    uint32_t type() const override { return POCKET_RASTER; }
    void createGi() override;
    // Построчная засветка: куски первой группы чередуются -- луч выключен,
    // включён, выключен... (см. Creator::addAcc).
    bool isIdle(size_t i, size_t j) const override { return isFastLaser() && i == 0 && j % 2 == 0; }

private:
    bool isFastLaser() const;
};

} // namespace PocketRaster
