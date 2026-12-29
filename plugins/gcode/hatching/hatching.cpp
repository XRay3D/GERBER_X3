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
#include "gc_steps.h"
#include "gi_point.h"
#include "project.h"

#include "geo/boolean.h"
#include "geo/fill.h"

namespace CrossHatch {

// Цепочка штриховки: тела -> карман на радиус внутрь -> две змейки под прямым
// углом (и обход по контуру) -> склейка -> порядок -> чистовой.
void Creator::create(GCode::Job& job) {
    using namespace GCode::Steps;
    using GCode::Bodies, GCode::Cutter, GCode::Finish, GCode::Lines, GCode::Passes, GCode::Region;

    if(job.side() == GCode::On) return;

    const Tool& tool = job.tools().front();
    const Cutter cutter = job.cutter(tool);
    const double angle = job.value(UseAngle).toDouble();
    const double hatchStep = job.value(HathStep).toDouble();
    int prPass = job.value(Pass).toInt();

    // Чистовому нужна ровная стенка с одним припуском, а не гребешки от строк:
    // черновой обход по контуру при нём есть всегда.
    Finish finish = Finish::take(job, tool, job.depth());
    const Region source = finish ? finish.leave(job, job.closed()) : job.closed();
    if(finish && prPass == NoProfilePass) prPass = Last;

    // Поле снаружи шире фрезы, иначе вокруг детали она не помещается.
    const Bodies pockets = job.side() == GCode::Outer ? cutouts(source, cutter.diameter + 1.0) : bodies(source);

    Lines rows, walls;

    for(const Geo::Polygon& body: pockets) {
        // Карман -- тело, сжатое на радиус (delta у offset -- полная ширина).
        const Region pocket = Region{body} | offset(cutter, -cutter.diameter) | tap(job, "area");
        if(pocket.empty()) continue;

        if(prPass) walls.append_range(pocket | contours());

        // Штриховка -- два прохода змейки со сдвигом на 90°.
        rows.append_range(pocket | zigzag(hatchStep, angle));
        rows.append_range(pocket | zigzag(hatchStep, angle + 90));
    }

    rows = std::move(rows) | tap(job, "rows") | merge(Geo::exitWeldTolerance) | nearest(job.start());

    if(!walls.empty() && prPass)
        walls = std::move(walls) | tap(job, "walls") | nearest(job.start()) | reversed(job.convent());

    // Обход по стенке: между штрихами металл остаётся.
    const Lines walled = finish ? walls : Lines{};

    Passes passes;
    switch(prPass) {
    case NoProfilePass:
        if(!rows.empty()) passes.push_back(std::move(rows));
        break;
    case First:
        if(!walls.empty()) passes.push_back(std::move(walls));
        if(!rows.empty()) passes.push_back(std::move(rows));
        break;
    case Last:
        if(!rows.empty()) passes.push_back(std::move(rows));
        if(!walls.empty()) passes.push_back(std::move(walls));
        break;
    default: break;
    }

    if(finish)
        finish.apply(job, passes, finish.wallContours(job) | nearest(job.start()),
            walled.empty() ? Region{} : walled | swept(cutter));

    if(passes.size())
        deliver(new File{job.result(std::move(passes))}, tool);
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
