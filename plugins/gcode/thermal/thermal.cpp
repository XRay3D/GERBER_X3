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
#include "thermal.h"
#include "gi_point.h"
#include "project.h"

namespace Thermal {

Creator::Creator() {}

void Creator::create() {
    qDebug(__FUNCTION__);
    createThermal(
        App::project().file(gcp_.params[FileId].toInt()),
        gcp_.tools.front(),
        gcp_.params[GCode::Params::Depth].toDouble());
}

void Creator::createThermal(AbstractFile* file, const Tool& tool, const double depth) {
    toolDiameter = tool.getDiameter(depth);
    const double dOffset = toolDiameter * uScale * 0.5;

    dbgCurves(closedSrcCurves, u"closedSrcCurves"_s);

    {   // create tool path
        {// execute offset
            // ClipperOffset offset;
            // offset.AddCurves(closedSrcCurves, JoinType::Round, EndType::Polygon);
            // returnPs = offset.Execute(dOffset);
            returnPs = InflateRoundPolygon(closedSrcCurves, dOffset * 2);
        }
        dbgCurves(returnPs, u"returnPs"_s);

        // fix direction
        if(gcp_.side() == GCode::Outer && !gcp_.convent())
            ReverseCurves(returnPs);
        else if(gcp_.side() == GCode::Inner && gcp_.convent())
            ReverseCurves(returnPs);

        for(Curve& path: returnPs)
            path.push_back(path.front());

        if(returnPs.empty()) {
            emit fileReady(nullptr);
            return;
        }
    }

    Curves frameCurves;
    {// create frame
        const auto graphicObjects(file->graphicObjects());
        Clipper clipper;
        {
            Clipper2Lib::ClipperOffset offset;
            for(auto go: graphicObjects | v::filter([](auto* go) { return go->positive(); }))
                offset.AddCurves(go->fill /*polyLineW()*/, JoinType::Round, EndType::Polygon);
            offset.Execute(dOffset - 0.005 * uScale, frameCurves); // FIXME
            clipper.AddSubject(frameCurves);
        }
        if(!gcp_.params[IgnoreCopper].toInt()) {
            Clipper2Lib::ClipperOffset offset;
            for(auto go: graphicObjects) {
                //                if (go->closed()) {
                //                    if (go->positive())
                offset.AddCurves(go->fill /*polygonWholes()*/, JoinType::Round, EndType::Polygon);
                //                    else {
                //                        Curves curves(go->polygonWholes());
                //                        ReverseCurves(curves);
                //                        offset.AddCurves(curves, JoinType::Miter, EndType::Polygon);
                //                    }
                //                }
            }
            offset.Execute(dOffset - 0.005 * uScale, frameCurves); // FIXME
            clipper.AddClip(frameCurves);
        }
        for(const Curves& curves: supportPss)
            clipper.AddClip(curves);
        clipper.Execute(ClipType::Union, FillRule::EvenOdd, frameCurves);
    }

    {// Execute
        Clipper clipper;
        clipper.AddOpenSubject(returnPs);
        clipper.AddClip(frameCurves);
        clipper.Execute(ClipType::Difference, FillRule::Positive, frameCurves, returnPs);
        sortBeginEnd(returnPs, ~(App::home().pos() + App::zero().pos()));
    }

    if(returnPs.size())
        returnPss.push_back(sortB(returnPs, ~(App::home().pos() + App::zero().pos())));

    if(returnPss.empty()) {
        emit fileReady(nullptr);
    } else {
        sortB(returnPss, ~(App::home().pos() + App::zero().pos()));
        file_ = new File{std::move(gcp_), std::move(returnPss)};
        file_->setFileName(tool.nameEnc());
        emit fileReady(file_);
    }
}

//////////////////////////////////////////////////////

File::File()
    : GCode::File() {}

File::File(GCode::Params&& gcp, Curvess&& toolCurvess)
    : GCode::File(std::move(gcp), std::move(toolCurvess)) {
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
                saveLaserProfile(offset);
            else
                saveMillingProfile(offset);

            if(gcp_.params.contains(GCode::Params::NotTile))
                return;
        }
    }
}

void File::createGi() {
    createGiProfile();
    itemGroup()->setVisible(true);
}
} // namespace Thermal
