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
#include "voronoi.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "jc_voronoi.h"
#include "project.h"

// namespace ClipperLib {
// inline size_t qHash(const cPoint& key, uint /*seed*/ = 0) { return qHash(QByteArray(reinterpret_cast<const char*>(&key), sizeof(cPoint))); }
// } // namespace ClipperLib

namespace Voronoi {

inline size_t qHash(const Creator::Pair& tag, uint = 0) {
    return ::qHash(tag.first.x ^ tag.second.x) ^ ::qHash(tag.first.y ^ tag.second.y);
}

void Creator::create() {
    const auto& tool = gcp_.tools.front();
    const auto depth = gcp_.params[GCode::Params::Depth].toDouble();
    const auto width = gcp_.params[Width].toDouble();

    groupedCurves(GCode::Grouping::Copper);
    switch(gcp_.params[VoronoiType].toInt()) {
    case 0:
        boostVoronoi();
        break;
    case 1:
        jcVoronoi();
        break;
    }

    if(width < tool.getDiameter(depth)) {
        returnPs.resize(returnPs.size() - 1); // remove frame

        file_ = new File{std::move(gcp_), {sortBeginEnd(returnPs, ~(App::home().pos() + App::zero().pos()))}, {}};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);
    } else {
        Curves copy{returnPs};
        copy.resize(copy.size() - 1); // remove frame
        createOffset(tool, depth, width);

        {// создание пермычек.
            Clipper clipper;
            clipper.AddClip(openSrcCurves);
            clipper.AddOpenSubject(copy);
            clipper.Execute(ClipType::Difference, FillRule::NonZero, copy, copy);
            sortBeginEnd(copy, ~(App::home().pos() + App::zero().pos()));
            for(auto&& p: copy)
                returnPss.emplace_back(Curves{p});
        }
        dbgCurves(returnPs, u"создание пермычек"_s);
        {// создание заливки.
            Clipper2Lib::ClipperOffset offset(uScale);
            offset.AddCurves(openSrcCurves, JoinType::Round, EndType::Polygon);
            offset.AddCurves(copy, JoinType::Round, EndType::Round);
            offset.Execute(dOffset + 10, openSrcCurves); // FIXME maybe dOffset * 0.5
        }
        // erase empty curves
        auto begin = returnPss.begin();
        while(begin != returnPss.end())
            if(begin->empty())
                returnPss.erase(begin);
            else
                ++begin;

        file_ = new File{std::move(gcp_), std::move(returnPss), std::move(openSrcCurves)};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);
    }
}

void Creator::createOffset(const Tool& tool, double depth, const double width) {
    msg = tr("Create Offset");
    toolDiameter = tool.getDiameter(depth) * uScale;
    dOffset = toolDiameter / 2;
    stepOver = tool.stepover() * uScale;
    const Curve frame{returnPs.back()};
    // returnPs.pop_back();
    {// create offset
      // ClipperOffset offset;
      // offset.AddCurves(returnPs, JoinType::Round /*JoinType::Miter*/, EndType::Round);
      // returnPs = offset.Execute(width * uScale * 0.5);
        returnPs = Inflate(returnPs, width * uScale * 0.5, JoinType::Round /*JoinType::Miter*/, EndType::Round);
    }
    {// fit offset to copper
        Clipper clipper;
        clipper.AddSubject(returnPs);
        for(const Curves& curves: groupedPss)
            clipper.AddClip(curves);
        // clipper.Execute(ClipType::Difference, returnPs, FillRule::Positive, FillRule::Negative);
        clipper.Execute(ClipType::Difference, FillRule::Positive, returnPs);
    }
    if(0) {// cut to copper rect
        Clipper clipper;
        clipper.AddSubject(returnPs);
        clipper.AddClip({frame});
        clipper.Execute(ClipType::Intersection, FillRule::NonZero, returnPs);
        CleanCurves(returnPs, 0.001 * uScale);
    }
    {// create pocket
        // ClipperOffset offset(uScale);
        // offset.AddCurves(returnPs, JoinType::Round, EndType::Polygon);
        // Curves tmpCurves1;
        // tmpCurves1 = offset.Execute(-dOffset);
        Curves tmpCurves1 = InflateRoundPolygon(returnPs, -dOffset);
        openSrcCurves = tmpCurves1;
        Curves tmpCurves;
        do {
            tmpCurves += tmpCurves1;
            // offset.Clear();
            // offset.AddCurves(tmpCurves1, JoinType::Miter, EndType::Polygon);
            // tmpCurves1 = offset.Execute(-stepOver);
            tmpCurves1 = InflateMiterPolygon(tmpCurves1, -stepOver);
        } while(tmpCurves1.size());
        returnPs = tmpCurves;
    }
    if(returnPs.empty()) {
        emit fileReady(nullptr);
        return;
    }
    stacking(returnPs);
    // returnPss_.push_back({frame});
}

/////////////////////////////////////////////////////////////

File::File()
    : GCode::File() {}

File::File(GCode::Params&& gcp, Curvess&& toolCurvess, Curves&& pocketCurves)
    : GCode::File(std::move(gcp), std::move(toolCurvess), std::move(pocketCurves)) {
    if(gcp_.tools.front().diameter()) {
        initSave();
        addInfo();
        statFile();
        genGcodeAndTile();
        endFile();
    }
}

void File::genGcodeAndTile() {
    const QRectF rect = App::project().worckRect();
    for(size_t x = 0; x < App::project().stepsX(); ++x) {
        for(size_t y = 0; y < App::project().stepsY(); ++y) {
            const QPointF offset((rect.width() + App::project().spaceX()) * x, (rect.height() + App::project().spaceY()) * y);

            if(toolType() == Tool::Laser)
                if(toolCurvess_.size() > 1)
                    saveLaserPocket(offset);
                else
                    saveLaserProfile(offset);
            else if(toolCurvess_.size() > 1)
                saveMillingPocket(offset);
            else
                saveMillingProfile(offset);

            if(gcp_.params.contains(GCode::Params::NotTile))
                return;
        }
    }
}

void File::createGi() {
    if(toolCurvess_.size() > 1) {
        Gi::Item* item;
        item = new Gi::GcCurve{toolCurvess_.back().back(), this};
        // item->setPen(QPen(Qt::black, gcp_.getToolDiameter(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        // item->setPenColorPtr(&App::settings().guiColor(GuiColors::CutArea));
        itemGroup()->push_back(item);
        createGiPocket();
    } else
        createGiProfile();

    itemGroup()->setVisible(true);
}
} // namespace Voronoi
