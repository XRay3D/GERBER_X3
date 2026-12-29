/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 13, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "voronoi.h"
#include "gc_pathutils.h"
#include "gc_steps.h"
#include "gi_gcpath.h"
#include "gi_point.h"
#include "project.h"

namespace Voronoi {

namespace {

using namespace GCode::Steps;
using GCode::Bodies, GCode::Cutter, GCode::Job, GCode::Lines, GCode::Passes, GCode::Region;

// Концентрические петли заливки от region с шагом step: первая -- сам
// region, каждая следующая смещена на step.
Lines concentricLoops(const Region& region, double step) {
    Lines result;
    for(int i{};; ++i) {
        Geo::checkCancelled();
        const Region loop = i ? region | offset(2.0 * step * i) : region;
        if(loop.empty()) break;
        result.append_range(loop | contours());
    }
    return result;
}

// Линии скелета там, где зазор между медью уже заданного, и больше ничего.
// Центр инструмента шириной gap не подойдёт к меди ближе его половины: что
// от скелета лежит в этой полосе, туда карман и не заходит.
Lines narrow(const Lines& skeleton, const Bodies& copper, const Cutter& cutter, double gap) {
    const Region body = join(copper);
    const Region tight = gap > 0.0 ? body | offset(gap) : body | offset(cutter, cutter.diameter);
    return skeleton | clip(tight, Geo::ClipType_::Intersection);
}

} // namespace

// Цепочка Вороного: тела меди -> скелет между ними (с рамкой) -> либо сами
// линии, либо полоса вокруг них, выбранная карманом, с перемычками в тесных местах.
void Creator::create(Job& job) {
    const Tool& tool = job.tools().front();
    const Cutter cutter = job.cutter(tool);
    const double width = job.value(Width).toDouble();

    const Bodies copper = bodies(job.closed());
    Lines skeleton;
    switch(job.value(VoronoiType).toInt()) {
    case 0: skeleton = boostVoronoi(job, copper); break;
    case 1: skeleton = jcVoronoi(job, copper, job.open()); break;
    }

    // Пустой результат -- просто без файла.
    if(skeleton.empty()) return;

    // Последняя линия скелета -- рамка; вставке сценария достаётся сам скелет.
    Geo::Polyline frame = std::move(skeleton.back());
    skeleton.pop_back();
    skeleton = std::move(skeleton) | tap(job, "skeleton");

    Passes passes;
    if(job.value(NarrowOnly).toBool()) {
        if(skeleton.empty()) return;
        Lines lines = narrow(skeleton, copper, cutter, job.value(NarrowGap).toDouble());
        if(lines.empty()) return;
        passes.push_back(std::move(lines) | nearest(job.start()));
        deliver(new File{job.result(std::move(passes))}, tool);
    } else if(width < cutter.diameter) {
        if(skeleton.empty()) return; // ничего, кроме рамки, -- скелетить не между чем
        passes.push_back(std::move(skeleton) | nearest(job.start()));
        deliver(new File{job.result(std::move(passes))}, tool);
    } else {
        job.message(tr("Create Offset"));

        // Полоса шириной width вокруг скелета вместе с рамкой -- delta у offset
        // уже ПОЛНАЯ ширина.
        //
        // Рамка -- ЛИНИЯ, а не тело: замкнутый контур раздувается как площадь, и
        // вместо полосы вдоль рамки получалась бы вся плата целиком, минус медь
        // -- «карман на всё свободное место». Для того снимаем флаг замкнутости
        // и замыкаем путь повтором первой точки.
        Lines lines = skeleton;
        if(frame.closed) {
            frame.closed = false;
            frame.push_back(frame.front());
        }
        lines.push_back(std::move(frame));
        Region band = lines | offset(width);

        // Не резать медь.
        if(!copper.empty()) band -= join(copper);

        // Карман: концентрическая заливка получившейся области, первая петля --
        // сама область, отступившая от границы на радиус фрезы.
        const Region region = band | offset(-cutter.diameter);
        const Lines first = region | contours();
        Lines loops = concentricLoops(region, -cutter.stepOver);
        if(loops.empty()) return; // карману негде пройти -- файла не будет
        passes = std::move(loops) | tap(job, "loops") | stack(cutter, job);

        // Перемычки: куски скелета, до которых карман не дотянулся (слишком
        // узкое место для полного прохода фрезой), остаются одиночными
        // проходами по самой линии.
        Lines bridges = skeleton | clip(Region{first}, Geo::ClipType_::Difference) | nearest(job.start());
        for(const Geo::Polyline& path: bridges)
            passes.push_back(Lines{path});

        // Заметённая площадь: первый виток кармана (он отстоит от края полосы
        // на радиус) и перемычки, раздутые на диаметр фрезы.
        Region milled = Region{first} | offset(cutter.diameter);
        if(!bridges.empty()) milled |= bridges | offset(cutter.diameter);

        std::erase_if(passes, [](const Lines& group) { return group.empty(); });
        if(passes.empty()) return;

        deliver(new File{job.result(std::move(passes), std::move(milled))}, tool);
    }
}

/////////////////////////////////////////////////////////////

File::File()
    : GCode::File() { }

// Текст УП здесь не строится: конструктор зовёт Creator из рабочего потока,
// а генерация трогает QJSEngine поста и буфер обмена -- это делает
// GCode::Form::fileHandler уже в GUI-потоке.
File::File(GCode::Params&& newGcp)
    : GCode::File{std::move(newGcp)} { }

void File::createGi() {
    if(gcp.toolPathss.size() > 1) {
        Gi::Item* item;
        item = new Gi::GcPath{{gcp.toolPathss.back().back()}, this};
        itemGroup()->push_back(item);
        createGiPocket();
    } else
        createGiProfile();

    itemGroup()->setVisible(true);
}
} // namespace Voronoi
