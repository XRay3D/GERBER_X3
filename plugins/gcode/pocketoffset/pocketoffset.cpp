/*******************************************************************************
 * Author    :  Damir Bakiev * Version   :  na * Date      :  XXXXX XX, 2025 *
 * Website   :  na * Copyright :  Damir Bakiev 2016-2025 * License   : * Use,
 *modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt *
 *******************************************************************************/
#include "pocketoffset.h"
#include "project.h"
// #include <QStringBuilder>

namespace PocketOffset {

// //dbgCurves(clipFrame, u"clipFrame %1"_s.arg(tIdx), Qt::red);
#if 0 // FIXME

void Creator::create() {
    setMax(10000);

    assert(gcp_.side() != GCode::On);

    if(gcp_.tools.size() > 1)
        createMultiTool(gcp_.tools, gcp_.params[GCode::Params::Depth].toDouble());
    else if(gcp_.params.contains(OffsetSteps) && gcp_.params[OffsetSteps].toInt() > 0)
        createFixedSteps(gcp_.tools.front(), gcp_.params[GCode::Params::Depth].toDouble(), gcp_.params[OffsetSteps].toInt());
    else
        createStdFull(gcp_.tools.front(), gcp_.params[GCode::Params::Depth].toDouble());
}

void Creator::createFixedSteps(const Tool& tool, const double depth, int steps) {
    Timer t{__FUNCTION__};
    if(gcp_.side() == GCode::On)
        return;

    toolDiameter = tool.getDiameter(depth) * uScale;
    dOffset = toolDiameter / 2;
    stepOver = tool.stepover() * uScale;

    Curves cutAreaCurves;

    auto calculate = [&cutAreaCurves, steps, this](Curves&& curves) {
        cutAreaCurves += Inflate(curves, -dOffset, JT::Round, ET::Polygon, uScale); // inner
        int counter = steps;
        do {
            if(counter == 1)
                cutAreaCurves += Inflate(curves, dOffset, JT::Round, ET::Polygon, uScale); // outer
            returnPs += curves;
            CleanCurves(curves, uScale * 0.001);
            curves = Inflate(curves, stepOver, JT::Miter, ET::Polygon, uScale);
        } while(curves.size() && --counter);
    };

    if(gcp_.side() == GCode::Inner) {
        dOffset = -dOffset, stepOver = -stepOver;
        for(Curves curves: groupedCurves(GCode::Grouping::Copper)) {
            curves = Inflate(curves, dOffset, JT::Round, ET::Polygon, uScale);
            if(curves.empty())
                continue;
            // if (App::settings().gbrCleanPolygons()) CleanCurves(curves, uScale * 0.0005);
            calculate(std::move(curves));
        }
    } else {// Outer
        Curves curves{Inflate(closedSrcCurves, +dOffset, JT::Round, ET::Polygon, uScale)};
        if(curves.empty()) {
            emit fileReady(nullptr);
            return;
        }
        calculate(std::move(curves));
    }

    if(returnPs.empty()) {
        emit fileReady(nullptr);
        return;
    }

    stacking(returnPs);
    assert(returnPss.size());

    file_ = new File{std::move(gcp_), std::move(returnPss), std::move(cutAreaCurves)};
    file_->setFileName(tool.nameEnc());
    emit fileReady(file_);
}

void Creator::createStdFull(const Tool& tool, const double depth) {
    Timer t{__FUNCTION__};

    if(gcp_.side() == GCode::On)
        return;

    toolDiameter = tool.getDiameter(depth) * uScale;
    dOffset = toolDiameter / 2;
    stepOver = tool.stepover() * uScale;
    Curves cutAreaCurves;

    if(gcp_.side() == GCode::Outer)
        groupedCurves(GCode::Grouping::Cutoff, static_cast</*Point::Type*/ int32_t>(toolDiameter * 1.005));
    else // Inner:
        groupedCurves(GCode::Grouping::Copper);

    // dbgCurves(groupedPss, "groupedPss", Qt::red);

    setCurrent(0);

    for(Curves curves: groupedPss) {
        curves = Inflate(curves, -dOffset, JT::Round, ET::Polygon, uScale);
        // if (App::settings().gbrCleanPolygons()) CleanCurves(curves, uScale * 0.0005);
        cutAreaCurves += curves;
        do {
            CleanCurves(curves, uScale * 0.001);
            returnPs += curves;
            curves = Inflate(curves, -stepOver, JT::Miter, ET::Polygon, uScale);
        } while(curves.size());
    }

    if(returnPs.empty()) {
        emit fileReady(nullptr);
        return;
    }

    stacking(returnPs);

    assert(returnPss.size());

    cutAreaCurves = Inflate(cutAreaCurves, dOffset, JT::Round, ET::Polygon, uScale);

    file_ = new File{std::move(gcp_), std::move(returnPss), std::move(cutAreaCurves)};
    file_->setFileName(tool.nameEnc());
    emit fileReady(file_);
}

void Creator::createMultiTool(const std::vector<Tool>& tools, double depth) {

    if(gcp_.side() == GCode::Outer)
        groupedCurves(GCode::Grouping::Cutoff, tools.front().getDiameter(depth) * 1.005 * uScale);
    else // Inner:
        groupedCurves(GCode::Grouping::Copper);

    auto removeSmall = [](Curves& curves, double dOffset) {
        const auto ta = dOffset * dOffset * pi;
        const auto tp = dOffset * 4;
        std::erase_if(curves, [ta, tp](auto& curve) {
            const auto a = abs(Area(curve));
            const auto p = Perimeter(curve);
            return a < ta && p < tp;
        });
    };

    Curvess fillCurves;
    fillCurves.resize(tools.size());

    for(size_t tIdx{}, size = tools.size(); const auto& tool: tools) {
        returnPs.clear();
        toolDiameter = tool.getDiameter(depth) * uScale;
        dOffset = toolDiameter / 2;
        stepOver = tool.stepover() * uScale;

        Curves clipFrame; // "обтравочная" рамка
        for(size_t i{}; tIdx && i <= tIdx; ++i) {
            // "обтравочная" рамка для текущего инструмента и предыдущих УП
            Curves tmp = Inflate(fillCurves[i], -dOffset + uScale * 0.001, JT::Round, ET::Polygon, uScale);
            // объединение рамок
            clipFrame = CL2::Union(clipFrame, tmp, FR::EvenOdd);
        }

        Curves cutAreaCurves;

        {
            Timer t{"groupedPss"};
            for([[maybe_unused]] size_t pIdx{}; const Curves& curves: groupedPss) {
                Curves wp = Inflate(curves, -dOffset + 2, JT::Round, ET::Polygon, uScale); // + 2 <- поправка при расчёте впритык.

                if(tIdx) // обрезка текущего пути предыдущим
                    wp = CL2::Difference(wp, clipFrame, FR::EvenOdd);

                if(tIdx == size - 1)
                    removeSmall(wp, dOffset * 0.5); // последний
                else if(tIdx /*+ 1 != size*/)
                    removeSmall(wp, dOffset * 2.0); // остальные

                // //dbgCurves(wp, u"wp %1"_s.arg(pIdx), Qt::red);

                fillCurves[tIdx] += wp;

                cutAreaCurves += wp;

                do {
                    CleanCurves(wp, uScale * 0.0005); //-V1030
                    returnPs += wp;
                    wp = Inflate(wp, -stepOver, JT::Miter, ET::Polygon, uScale);
                } while(wp.size());
                ++pIdx;
            } // for (const Curves& curves : groupedPss_) {
        }

        if(returnPs.empty()) {
            emit fileReady(nullptr);
            continue;
        }

        // make a fill box for the toolpath and create a file
        Timer t{"cutAreaCurves"};
        // //dbgCurves(cutAreaCurves, "cutAreaCurves", Qt::green);
        cutAreaCurves = Inflate(cutAreaCurves, dOffset, JT::Round, ET::Polygon, uScale);

        stacking(returnPs);
        assert(returnPss.size());

        gcp_.params[GCode::Params::MultiToolIndex] = tIdx;

        file_ = new File{GCode::Params{gcp_}, std::move(returnPss), std::move(cutAreaCurves)};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);

        // make a bounding box for the next tool
        fillCurves[tIdx] = Inflate(fillCurves[tIdx], dOffset, JT::Round, ET::Polygon, uScale);
        ++tIdx;
    } // for (int tIdx = 0; tIdx < tools.size(); ++tIdx) {
}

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
    auto& proj = App::project();
    const QRectF rect = proj.worckRect();
    for(size_t x{}; x < proj.stepsX(); ++x) {
        for(size_t y{}; y < proj.stepsY(); ++y) {
            const QPointF offset{(rect.width() + proj.spaceX()) * x, (rect.height() + proj.spaceY()) * y};
            if(toolType() == Tool::Laser)
                saveLaserPocket(offset);
            else
                saveMillingPocket(offset);

            if(gcp_.params.contains(GCode::Params::NotTile))
                return;
        }
    }
}

void File::createGi() {
    //    switch (gcp_.gcType) {
    //    case GCode::Raster:
    //        createGiRaster();
    //        break;
    //    case GCode::Pocket:
    createGiPocket();
    //        break;
    //    default:
    //        break;
    //    }

    itemGroup()->setVisible(true);
}
#else
void Creator::create() {}
void Creator::createFixedSteps(const Tool &tool, const double depth,
                               int steps) {}
void Creator::createStdFull(const Tool &tool, const double depth) {}
void Creator::createMultiTool(const std::vector<Tool> &tools, double depth) {}
File::File() {}
File::File(GCode::Params &&gcp, Curvess &&toolCurvess, Curves &&pocketCurves) {}
void File::genGcodeAndTile() {}
void File::createGi() {}
#endif

} // namespace PocketOffset
