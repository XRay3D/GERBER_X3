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
#include "hatching.h"
#include "gc_pathutils.h"
#include "gi_point.h"
#include "project.h"

#include "geo/boolean.h"
#include "geo/fill.h"

namespace CrossHatch {

void Creator::create() {
    createRaster(
        gcp.tools.front(),
        gcp.params[GCode::Params::Depth].toDouble(),
        gcp.params[UseAngle].toDouble(),
        gcp.params[HathStep].toDouble(),
        gcp.params[Pass].toInt());
}

void Creator::createRaster(const Tool& tool, const double depth, const double angle, const double hatchStep, int prPass) {
    toolDiameter = tool.getDiameter(depth);

    // Чистовому нужна ровная стенка с одним припуском, а не гребешки от строк:
    // черновой обход по контуру при нём есть всегда.
    const bool finishing = takeAllowance(tool, depth);
    if(finishing) {
        leaveAllowance();
        if(prPass == NoProfilePass) prPass = Last;
    }

    // Поле снаружи шире фрезы, иначе вокруг детали она не помещается.
    switch(gcp.side()) {
    case GCode::Outer: groupedPaths(GCode::Grouping::Cutoff, toolDiameter + 1.0); break;
    case GCode::Inner: groupedPaths(GCode::Grouping::Copper); break;
    case GCode::On   : return;
    }

    dOffset = toolDiameter * 0.5;
    stepOver = tool.stepover();

    Geo::Polylines profilePaths;
    Geo::Polylines walled; // обход по стенке: между штрихами металл остаётся

    for(const Geo::Polygon& group: groupedPss) {
        // Карман -- группа, сжатая на радиус (delta у Inflate -- полная ширина).
        const Geo::Polygons pocket = toolOffset(Geo::Polygons{group}, -toolDiameter, tool);
        if(pocket.empty()) continue;

        if(prPass) profilePaths.append_range(pocket.contours());

        // Штриховка -- два прохода змейки со сдвигом на 90°.
        returnPs.append_range(Geo::zigzagFill(pocket, hatchStep, angle));
        returnPs.append_range(Geo::zigzagFill(pocket, hatchStep, angle + 90));
    }

    GCode::mergePolylines(returnPs, Geo::exitWeldTolerance);
    GCode::sortByProximity(returnPs, App::home().pos() + App::zero().pos());

    if(!profilePaths.empty() && prPass) {
        GCode::sortByProximity(profilePaths, App::home().pos() + App::zero().pos());
        if(gcp.convent())
            r::for_each(profilePaths, &Geo::Polyline::reverse);
    }

    if(finishing) walled = profilePaths;

    returnPss.clear();
    switch(prPass) {
    case NoProfilePass:
        if(!returnPs.empty()) returnPss.push_back(std::move(returnPs));
        break;
    case First:
        if(!profilePaths.empty()) returnPss.push_back(std::move(profilePaths));
        if(!returnPs.empty()) returnPss.push_back(std::move(returnPs));
        break;
    case Last:
        if(!returnPs.empty()) returnPss.push_back(std::move(returnPs));
        if(!profilePaths.empty()) returnPss.push_back(std::move(profilePaths));
        break;
    default: break;
    }

    if(finishing) {
        Geo::Polylines walls = wallContours();
        GCode::sortByProximity(walls, App::home().pos() + App::zero().pos());
        finishWalls(std::move(walls), walled.empty() ? Geo::Polygons{} : sweptAlong(std::move(walled), toolDiameter));
    }

    if(returnPss.size()) {
        gcp.toolPathss = std::move(returnPss);
        file_ = new File{std::move(gcp)};
        file_->setFileName(tool.nameEnc());
    }
}

/////////////////////////////////////////
File::File()
    : GCode::File() { }

// Текст УП здесь не строится: конструктор зовёт Creator из рабочего потока,
// а генерация трогает QJSEngine поста и буфер обмена -- это делает
// GCode::Form::fileHandler уже в GUI-потоке.
File::File(GCode::Params&& newGcp)
    : GCode::File{std::move(newGcp)} { }

void File::createGi() {
    createGiRaster();
    itemGroup()->setVisible(true);
}

} // namespace CrossHatch
