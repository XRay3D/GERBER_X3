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

// //dbgPaths(clipFrame, u"clipFrame %1"_s.arg(tIdx), Qt::red);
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

    Paths cutAreaPaths;

    auto calculate = [&cutAreaPaths, steps, this](Paths&& paths) {
        cutAreaPaths += Inflate(paths, -dOffset, JT::Round, ET::Polygon, uScale); // inner
        int counter = steps;
        do {
            if(counter == 1)
                cutAreaPaths += Inflate(paths, dOffset, JT::Round, ET::Polygon, uScale); // outer
            returnPs += paths;
            CleanPaths(paths, uScale * 0.001);
            paths = Inflate(paths, stepOver, JT::Miter, ET::Polygon, uScale);
        } while(paths.size() && --counter);
    };

    if(gcp_.side() == GCode::Inner) {
        dOffset = -dOffset, stepOver = -stepOver;
        for(Paths paths: groupedCurves(GCode::Grouping::Copper)) {
            paths = Inflate(paths, dOffset, JT::Round, ET::Polygon, uScale);
            if(paths.empty())
                continue;
            // if (App::settings().gbrCleanPolygons()) CleanPaths(paths, uScale * 0.0005);
            calculate(std::move(paths));
        }
    } else {// Outer
        Paths paths{Inflate(closedSrcPaths, +dOffset, JT::Round, ET::Polygon, uScale)};
        if(paths.empty()) {
            emit fileReady(nullptr);
            return;
        }
        calculate(std::move(paths));
    }

    if(returnPs.empty()) {
        emit fileReady(nullptr);
        return;
    }

    stacking(returnPs);
    assert(returnPss.size());

    file_ = new File{std::move(gcp_), std::move(returnPss), std::move(cutAreaPaths)};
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
    Paths cutAreaPaths;

    if(gcp_.side() == GCode::Outer)
        groupedCurves(GCode::Grouping::Cutoff, static_cast</*cPoint::Type*/ int32_t>(toolDiameter * 1.005));
    else // Inner:
        groupedCurves(GCode::Grouping::Copper);

    // dbgPaths(groupedPss, "groupedPss", Qt::red);

    setCurrent(0);

    for(Paths paths: groupedPss) {
        paths = Inflate(paths, -dOffset, JT::Round, ET::Polygon, uScale);
        // if (App::settings().gbrCleanPolygons()) CleanPaths(paths, uScale * 0.0005);
        cutAreaPaths += paths;
        do {
            CleanPaths(paths, uScale * 0.001);
            returnPs += paths;
            paths = Inflate(paths, -stepOver, JT::Miter, ET::Polygon, uScale);
        } while(paths.size());
    }

    if(returnPs.empty()) {
        emit fileReady(nullptr);
        return;
    }

    stacking(returnPs);

    assert(returnPss.size());

    cutAreaPaths = Inflate(cutAreaPaths, dOffset, JT::Round, ET::Polygon, uScale);

    file_ = new File{std::move(gcp_), std::move(returnPss), std::move(cutAreaPaths)};
    file_->setFileName(tool.nameEnc());
    emit fileReady(file_);
}

void Creator::createMultiTool(const std::vector<Tool>& tools, double depth) {

    if(gcp_.side() == GCode::Outer)
        groupedCurves(GCode::Grouping::Cutoff, tools.front().getDiameter(depth) * 1.005 * uScale);
    else // Inner:
        groupedCurves(GCode::Grouping::Copper);

    auto removeSmall = [](Paths& paths, double dOffset) {
        const auto ta = dOffset * dOffset * pi;
        const auto tp = dOffset * 4;
        std::erase_if(paths, [ta, tp](auto& path) {
            const auto a = abs(Area(path));
            const auto p = Perimeter(path);
            return a < ta && p < tp;
        });
    };

    Pathss fillPaths;
    fillPaths.resize(tools.size());

    for(size_t tIdx{}, size = tools.size(); const auto& tool: tools) {
        returnPs.clear();
        toolDiameter = tool.getDiameter(depth) * uScale;
        dOffset = toolDiameter / 2;
        stepOver = tool.stepover() * uScale;

        Paths clipFrame; // "обтравочная" рамка
        for(size_t i{}; tIdx && i <= tIdx; ++i) {
            // "обтравочная" рамка для текущего инструмента и предыдущих УП
            Paths tmp = Inflate(fillPaths[i], -dOffset + uScale * 0.001, JT::Round, ET::Polygon, uScale);
            // объединение рамок
            clipFrame = CL2::Union(clipFrame, tmp, FR::EvenOdd);
        }

        Paths cutAreaPaths;

        {
            Timer t{"groupedPss"};
            for([[maybe_unused]] size_t pIdx{}; const Paths& paths: groupedPss) {
                Paths wp = Inflate(paths, -dOffset + 2, JT::Round, ET::Polygon, uScale); // + 2 <- поправка при расчёте впритык.

                if(tIdx) // обрезка текущего пути предыдущим
                    wp = CL2::Difference(wp, clipFrame, FR::EvenOdd);

                if(tIdx == size - 1)
                    removeSmall(wp, dOffset * 0.5); // последний
                else if(tIdx /*+ 1 != size*/)
                    removeSmall(wp, dOffset * 2.0); // остальные

                // //dbgPaths(wp, u"wp %1"_s.arg(pIdx), Qt::red);

                fillPaths[tIdx] += wp;

                cutAreaPaths += wp;

                do {
                    CleanPaths(wp, uScale * 0.0005); //-V1030
                    returnPs += wp;
                    wp = Inflate(wp, -stepOver, JT::Miter, ET::Polygon, uScale);
                } while(wp.size());
                ++pIdx;
            } // for (const Paths& paths : groupedPss_) {
        }

        if(returnPs.empty()) {
            emit fileReady(nullptr);
            continue;
        }

        // make a fill box for the toolpath and create a file
        Timer t{"cutAreaPaths"};
        // //dbgPaths(cutAreaPaths, "cutAreaPaths", Qt::green);
        cutAreaPaths = Inflate(cutAreaPaths, dOffset, JT::Round, ET::Polygon, uScale);

        stacking(returnPs);
        assert(returnPss.size());

        gcp_.params[GCode::Params::MultiToolIndex] = tIdx;

        file_ = new File{GCode::Params{gcp_}, std::move(returnPss), std::move(cutAreaPaths)};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);

        // make a bounding box for the next tool
        fillPaths[tIdx] = Inflate(fillPaths[tIdx], dOffset, JT::Round, ET::Polygon, uScale);
        ++tIdx;
    } // for (int tIdx = 0; tIdx < tools.size(); ++tIdx) {
}

File::File()
    : GCode::File() {}

File::File(GCode::Params&& gcp, Pathss&& toolPathss, Paths&& pocketPaths)
    : GCode::File(std::move(gcp), std::move(toolPathss), std::move(pocketPaths)) {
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
File::File(GCode::Params &&gcp, Pathss &&toolPathss, Paths &&pocketPaths) {}
void File::genGcodeAndTile() {}
void File::createGi() {}
#endif

} // namespace PocketOffset
