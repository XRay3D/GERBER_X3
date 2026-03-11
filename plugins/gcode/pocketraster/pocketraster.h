/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2025                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gc_creator.h"
#include "gc_file.h"

namespace PocketRaster {

constexpr auto POCKET_RASTER = md5::hash32("PocketRaster");

class Creator : public GCode::Creator {
public:
    Creator() {}
    ~Creator() override = default;

    enum {
        AccDistance = GCode::Params::UserParam,
        Fast,
        Pass,
        UseAngle,
    };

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
    void createRasterAccLaser(const Tool& tool, const double depth, const double angle, const int prPass);
    void addAcc(Curves& src, const /*cPoint::Type*/ int32_t accDistance);

    Curves calcScanLines(const Curves& src, const Curve& frame);
    Curves calcFrames(const Curves& src, const Curve& frame);
    Curve calcZigzag(const Curves& src);

    Curves merge(const Curves& scanLines, const Curves& frames);

    Rect rect;
};

class File final : public GCode::File {

public:
    explicit File();
    explicit File(GCode::Params&& gcp, Curvess&& toolCurvess, Curves&& pocketCurves);
    QIcon icon() const override { return QIcon::fromTheme(u"raster-path"_s); }
    uint32_t type() const override { return POCKET_RASTER; }
    void createGi() override;
    void genGcodeAndTile() override;
};

} // namespace PocketRaster
