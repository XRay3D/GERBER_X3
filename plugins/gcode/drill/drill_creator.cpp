/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "drill_creator.h"
#include "drill_file.h"

#include "gc_steps.h"

namespace Drilling {

namespace {

using namespace GCode::Steps;
using GCode::Bodies, GCode::Cut, GCode::Cutter, GCode::Finish, GCode::Job, GCode::Lines, GCode::Passes, GCode::Region;

// Обход отверстий по контуру: середина фрезы на радиус от края (а с чистовым --
// ещё на припуск), порядок изнутри наружу, каждое отверстие -- своя врезка.
Passes holeProfile(Job& job, const Cutter& cutter, const Finish& finish) {
    auto target = [&](double allowance) {
        if(job.side() == GCode::On) return GCode::Steps::contours(job.closed());
        const double delta = cutter.diameter + 2.0 * allowance;
        return job.closed() | offset(cutter, job.side() == GCode::Outer ? +delta : -delta) | contours();
    };

    Lines rough = target(finish.allowance);
    if(rough.empty() && !finish) return {};

    Passes passes = std::move(rough) | tap(job, "contours") | order(job) | each();
    for(Lines& group: passes) group = std::move(group) | tap(job, "corners");

    if(finish) {
        Lines milled;
        for(const Lines& group: passes) milled.append_range(group);
        finish.apply(job, passes, target(0.0) | order(job) | tap(job, "corners"),
            milled.empty() ? Region{} : std::move(milled) | swept(cutter));
    }
    return passes;
}

// Отверстия карманом: витки от стенки внутрь, вложенные -- одной врезкой.
Cut holePocket(Job& job, const Cutter& cutter, Finish& finish) {
    const Region source = finish ? finish.leave(job, job.closed()) : job.closed();
    const Bodies holes = pocketBodies(source, job.side(), cutter);
    job.setMax(static_cast<int>(holes.size()) + 1);
    job.setCurrent(1);

    Lines fill;
    for(const Geo::Polygon& hole: holes) {
        fill.append_range(innerLoops(hole, cutter));
        job.incCurrent();
    }
    if(fill.empty() && !finish) return {};

    Cut cut;
    if(!fill.empty()) cut.swept |= fill | offset(cutter, cutter.diameter);
    cut.passes = std::move(fill) | tap(job, "loops") | stack(cutter, job);
    if(finish)
        cut.swept |= finish.apply(job, cut.passes, finish.wallContours(job) | nearest(job.start()), cut.swept);
    return cut;
}

} // namespace

void Creator::create(Job& job) {
    const Tool& tool = job.tools().front();
    const Cutter cutter = job.cutter(tool);
    Finish finish = Finish::take(job, tool, job.depth());

    GCode::Params result;
    if(job.value(HoleMilling).toInt() == Profile) {
        Passes passes = holeProfile(job, cutter, finish);
        if(passes.empty()) return;
        result = job.result(std::move(passes));
    } else {
        Cut cut = holePocket(job, cutter, finish);
        if(cut.empty()) return;
        result = job.result(std::move(cut));
    }
    // Текст строит форма, в GUI-потоке: здесь рабочий.
    deliver(new File{std::move(result), File::Deferred}, tool);
}

} // namespace Drilling
