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
#include "thermal.h"
#include "gc_pathutils.h"
#include "gc_steps.h"
#include "gi_point.h"
#include "project.h"

#include "geo/boolean.h"

namespace Thermal {

Creator::Creator() { }

// Цепочка термобарьеров: кольцо вокруг пада на радиус фрезы -> направление ->
// вырезать из колец запретную медь и спицы -> порядок.
void Creator::create(GCode::Job& job) {
    using namespace GCode::Steps;
    using GCode::Bodies, GCode::Cutter, GCode::Lines, GCode::Region;

    const Tool& tool = job.tools().front();
    const Cutter cutter = job.cutter(tool);

    // Изоляционное кольцо -- офсет пада на радиус фрезы (delta у offset --
    // ПОЛНАЯ ширина, контур уезжает на половину). Направление -- по стороне и ходу.
    Lines rings = job.closed() | offset(cutter, cutter.diameter) | contours()
        | reversed(job.side() == GCode::Outer ? !job.convent() : job.side() == GCode::Inner && job.convent())
        | tap(job, "contours");
    if(rings.empty()) return;

    Region frame;
    { // Где резать НЕЛЬЗЯ, -- позитивы файла (а без IgnoreCopper -- вся медь),
      // раздутые чуть меньше чем на радиус, чтобы кольцо у соседней меди не
      // задевало её, плюс спицы-мосты из превью. Офсет ОДИН на объединение:
      // сумма Минковского дистрибутивна, пообъектный офсет со сборкой давал
      // бы то же самое, только за N вызовов.
      //
      // Медь приходит в координатах файла, а пады -- уже сдвинутыми
      // (getDataForGC): переносим рамку туда же, до офсета -- масштаб файла
      // не должен задевать запас на радиус фрезы.
      //
      // Слияние -- ОДНИМ вызовом (параллельное дерево в joinAll), а не
      // цепочкой |=: та квадратична, на плотном гербере это зависание.
        Region copper = join(job.takeKeepOut());
        if(!job.keepOutTransform().isIdentity())
            copper = Geo::transformed(copper, job.keepOutTransform());
        frame = copper | offset(cutter, cutter.diameter - 0.01);

        // Спицы уже в своём размере -- их не раздувать; и тоже одним слиянием.
        Bodies spokes;
        for(const Lines& bridges: job.support())
            spokes.append_range(Region{bridges}.all());
        if(!spokes.empty())
            frame |= join(spokes) | tap(job, "spokes");
    }

    // Кольца режутся рамкой КАК ПУТИ: разрезанное кольцо возвращается открытыми
    // дугами, целое остаётся замкнутым как есть.
    rings = rings | clip(frame, Geo::ClipType_::Difference) | nearest(job.start());

    if(rings.empty()) return;
    GCode::Passes passes;
    passes.push_back(std::move(rings));
    deliver(new File{job.result(std::move(passes))}, tool);
}

//////////////////////////////////////////////////////

File::File()
    : GCode::File() { }

// Текст УП здесь не строится: конструктор зовёт Creator из рабочего потока,
// а генерация трогает QJSEngine поста и буфер обмена -- это делает
// GCode::Form::fileHandler уже в GUI-потоке.
File::File(GCode::Params&& newGcp)
    : GCode::File{std::move(newGcp)} { }

void File::createGi() {
    createGiProfile();
    itemGroup()->setVisible(true);
}
} // namespace Thermal
