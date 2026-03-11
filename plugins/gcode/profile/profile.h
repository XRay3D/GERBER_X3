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

#include <QIcon>
#include <QPixmap>

namespace Profile {

struct Settings {
    int sort{};
};

inline Settings settings;

inline constexpr auto PROFILE = md5::hash32("Profile");

class File final : public GCode::File {
public:
    explicit File();
    explicit File(GCode::Params&& gcp, Curvess&& toolCurvess);
    QIcon icon() const override { return QIcon::fromTheme(u"profile-curve"_s); }
    uint32_t type() const override { return PROFILE; }
    void createGi() override;
    void genGcodeAndTile() override;
}; // File

class Creator : public GCode::Creator {

public:
    Creator() = default;
    ~Creator() override = default;

    enum {
        BridgeLen = GCode::Params::UserParam,
        TrimmingCorners,
        TrimmingOpenCurves,
        BridgeAlignType,
        BridgeValue,
        BridgeValue2,
    };

private:
    void createProfile(const Tool& tool, const double depth);
    void trimmingOpenCurves(Curves& curves);

    Point from;

    void cornerTrimming();
    void makeBridges();

    void reorder();
    void reduceDistance(Point& from, Curve& to);
    enum NodeType {
        ntAny,
        ntOpen,
        ntClosed
    };
#if 0 // FIXME
    void polyTreeToCurves(PolyTree& polytree, Curves& rpaths);
#endif

    //    void addPolyNodeToCurves(PolyTree& polynode, NodeType nodetype, Curves& curves);
    //    void closedCurvesFromPolyTree(PolyTree& polytree, Curves& curves);
    //    void openCurvesFromPolyTree(const PolyTree& polytree, Curves& curves);

protected:
    void create() override; // Creator interface
    uint32_t type() override { return PROFILE; }
    bool possibleTest() const override { return true; }
};

} // namespace Profile
