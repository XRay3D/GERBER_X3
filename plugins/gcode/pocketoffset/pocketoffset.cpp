/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "pocketoffset.h"
#include "gc_steps.h"
#include "gi_point.h"
#include "project.h"

#include <geo/parallel.h>
#include <geo/util.h>
#include <gi_dbg.h>

#include <limits>
#include <numbers>
#include <span>
#include <thread>
// #include <QStringBuilder>

namespace PocketOffset {

// //dbgPaths(clipFrame, u"clipFrame %1"_s.arg(tIdx), Qt::red);

namespace {

using namespace GCode::Steps;
using GCode::Bodies, GCode::Cut, GCode::Cutter, GCode::Finish, GCode::Job, GCode::Lines, GCode::Passes, GCode::Region;

// Угол или тупик: место, у которого с выбранным ровно один общий участок
// границы. Если их два и больше, место лежит МЕЖДУ выбранными и разделяет
// медь по сторонам, а если ни одного -- крупная фреза в карман вовсе не вошла.
// Такое пропускать нельзя, какой бы мелочью оно ни было: осталось бы замыкание.
bool isDeadEnd(const Geo::Polygon& place, const Geo::Polylines& forbidden) {
    if(!place.holes().empty()) return false;
    const Geo::Polyline contour = place.outer();
    const QRectF rect = contour.boundingRect().adjusted(-1e-3, -1e-3, +1e-3, +1e-3);
    // Прямой контур даёт габарит нулевой толщины, и QRectF::intersects его не видит.
    auto near = forbidden | v::filter([&rect](const Geo::Polyline& path) {
        return path.boundingRect().adjusted(-1e-3, -1e-3, +1e-3, +1e-3).intersects(rect);
    });
    auto cleared = [&near](QPointF point) {
        return r::any_of(near, [point](const Geo::Polyline& path) {
            return GCode::closestPoint(path, point).distance < Geo::exitWeldTolerance;
        });
    };

    std::vector<bool> edges;
    for(const auto& [from, to]: Geo::segments(contour)) {
        const auto arc = Geo::arcOf(from, to, from.bulge);
        edges.push_back(cleared(arc ? arc->pointAt(0.5) : (QPointF{from} + QPointF{to}) * 0.5));
    }
    int runs{};
    for(size_t i{}; i < edges.size(); ++i)
        runs += edges[i] && !edges[i ? i - 1 : edges.size() - 1];
    return runs == 1;
}


// Ровно steps витков: изнутри -- в глубь тел, снаружи -- от детали наружу.
Lines fixedStepLoops(const Job& job, const Region& source, const Bodies& bodies, const Cutter& cutter, int steps) {
    Lines result;
    if(job.side() == GCode::Inner) {
        for(const Geo::Polygon& body: bodies) {
            result.append_range(innerLoops(body, cutter, steps));
            job.incCurrent();
        }
        return result;
    }
    // Снаружи петли идут ОТ детали наружу и сами кончиться не могут:
    // ограничение по числу шагов здесь единственное.
    //
    // Первая петля обходит саму деталь, и материал, край которого она
    // оставляет, у неё ВНУТРИ -- как в outline, отсюда разворот.
    // У остальных он снаружи: там ещё не снятое поле.
    // Вытянутое пятно отходит от детали на свой размах, а не на радиус: первая
    // петля считается отдельно, остальные -- от неё.
    const bool round = cutter.shift.isNull();
    const Region first = round ? source : source | offset(cutter, +cutter.diameter);
    const double base = round ? cutter.diameter : 0.0;
    result = first | loops(+cutter.stepOver, 1, base) | reversed();
    if(steps > 1)
        result.append_range(first | loops(+cutter.stepOver, steps - 1, base + 2.0 * cutter.stepOver));
    job.incCurrent();
    return result;
}

// Полоса, которую при steps витках должна выбрать эта фреза, не будь в ней
// тесных мест.
Region stepBand(const Job& job, const Region& source, const Cutter& cutter, int steps) {
    if(!cutter.shift.isNull()) { // размах пятна -- дважды: до первого витка и за последним
        const double sign = job.side() == GCode::Outer ? +1.0 : -1.0;
        const Region band = source
            | offset(cutter, sign * cutter.diameter)
            | offset(cutter, sign * (cutter.diameter + 2.0 * cutter.stepOver * (steps - 1)));
        return job.side() == GCode::Outer ? band - source : source - band;
    }
    const double width = cutter.diameter + cutter.stepOver * (steps - 1);
    return job.side() == GCode::Outer
        ? offset(source, 2.0 * width) - source
        : source - offset(source, -2.0 * width);
}

// Чистовой по стенкам кармана; cutArea -- что выбрано, прирастает заметённым.
void finishWalls(Job& job, const Finish& finish, Cut& cut) {
    cut.swept |= finish.apply(job, cut.passes, finish.wallContours(job) | nearest(job.start()), cut.swept);
}

} // namespace

void Creator::create(Job& job) {
    assert(job.side() != GCode::On);

    const int steps = std::max(0, static_cast<int>(job.value(OffsetSteps).toInt())); // 0 -- до заполнения

    // Припуск у стенок оставляют все фрезы, а снимает его последняя, самая
    // тонкая: стенка выходит одной поверхностью, вместе с углами.
    Finish finish = Finish::take(job, job.tools().back(), job.depth());
    const Region source = finish ? finish.leave(job, job.closed()) : job.closed();

    if(job.tools().size() > 1)
        createMultiTool(job, source, finish, steps);
    else if(steps)
        createFixedSteps(job, source, finish, steps);
    else
        createStdFull(job, source, finish);
}

// Общий хвост режимов с одной фрезой: разложить петли по врезкам, чистовой, файл.
void Creator::finishPocket(Job& job, const Finish& finish, const Cutter& cutter, Lines&& loops, Region&& cutArea) {
    Cut cut{std::move(loops) | tap(job, "loops") | stack(cutter, job), std::move(cutArea)};
    if(finish) finishWalls(job, finish, cut);
    if(cut.empty()) return; // пустой файл отправит createGc
    deliver(new File{job.result(std::move(cut))}, *cutter.tool);
}

void Creator::createFixedSteps(Job& job, const Region& source, const Finish& finish, int steps) {
    Timer t{__FUNCTION__};
    if(job.side() == GCode::On) return;

    const Tool& tool = job.tools().front();
    const Cutter cutter = job.cutter(tool);

    const bool inner = job.side() == GCode::Inner;
    const Bodies bodies = inner ? GCode::Steps::bodies(source) : Bodies{};
    job.setMax(inner ? bodies.size() : 1);
    job.setCurrent();
    Lines result = fixedStepLoops(job, source, bodies, cutter, steps);

    if(result.empty() && !finish) return; // пустой файл отправит createGc
    // Полоса считается по стенкам, а не по виткам, и включает места, куда фреза
    // не вошла: чистовому нужно выбранное на самом деле.
    Region cutArea = finish ? result | swept(cutter) : stepBand(job, source, cutter, steps);
    finishPocket(job, finish, cutter, std::move(result), std::move(cutArea));
}

void Creator::createStdFull(Job& job, const Region& source, const Finish& finish) {
    Timer t{__FUNCTION__};
    if(job.side() == GCode::On) return;

    const Tool& tool = job.tools().front();
    const Cutter cutter = job.cutter(tool);

    // Снаружи первым идёт обход детали по контуру, и заливка начинается уже за
    // заметённой им полосой.
    auto [result, cutArea, forbidden] = job.side() == GCode::Outer ? source | outline(cutter) : Outline{};

    // Первая петля заливки отстоит от границы на РАДИУС: центр круглой фрезы
    // ближе не подойдёт. delta -- полная ширина, отсюда целый диаметр.
    const Bodies bodies = pocketBodies(source, job.side(), job.cutter(job.tools().front()));
    job.setMax(bodies.size() + 1);
    job.setCurrent(1); // контурный проход позади

    // Витки идут телом за телом, а не одной серией по всей области: серия
    // объединения математически та же (эрозия объединения есть объединение
    // эрозий), но её мелкие витки таскают за собой ВСЮ область, и волна
    // ждёт самый дорогой из них. По-тельные серии короче и ровнее.
    Lines fill;
    if(forbidden.empty()) {
        // Ни вычета, ни отсева -- серия целиком выражается офсетами самого
        // тела (первая петля на радиус -- это base), и врезка уходит в
        // общую волну вместо отдельного счёта до неё.
        for(const Geo::Polygon& body: bodies) {
            fill.append_range(innerLoops(body, cutter));
            job.incCurrent();
        }
    } else {
        // Мелочь отсеивается потому, что поле резал контурный проход: после
        // него у самой полосы остаются обрывки в волос толщиной.
        const Region region = fillArea(bodies, cutter, forbidden, cutter.radius() * 0.5) | tap(job, "area");
        job.setMax(region.all().size() + 1);
        job.setCurrent(1);
        for(const Geo::Polygon& part: region.all()) {
            fill.append_range(Region{part} | loops(-cutter.stepOver));
            job.incCurrent();
        }
    }

    if(!fill.empty()) {
        cutArea |= fill | offset(cutter, cutter.diameter);
        result.append_range(std::move(fill));
    }

    if(result.empty() && !finish) return; // пустой файл отправит createGc
    finishPocket(job, finish, cutter, std::move(result), std::move(cutArea));
}

void Creator::createMultiTool(Job& job, const Region& source, const Finish& finish, int steps) {
    Timer t{__FUNCTION__};
    if(job.side() == GCode::On) return;

    const std::vector<Tool>& tools = job.tools();
    const Cutter widest = job.cutter(tools.front());

    // При счётных витках карман -- полоса, которую должна выбрать самая широкая
    // фреза: сама она идёт по ней этими витками, а остальным достаются тесные
    // места, куда она не вошла.
    const Bodies bodies = steps ? stepBand(job, source, widest, steps).all() : pocketBodies(source, job.side(), widest);
    const Bodies stepBodies = steps && job.side() == GCode::Inner ? GCode::Steps::bodies(source) : Bodies{};

    job.setMax(2 * tools.size() + (steps ? std::max<size_t>(stepBodies.size(), 1) : 0));
    job.setCurrent();

    // Чистовой проходит стенку целиком, и пропущенный угол резал бы полной
    // фрезой: с ним выбирается всё.
    const double skipShort = finish ? 0.0 : job.value(SkipShort).toDouble();

    // Выбранное предыдущими, более крупными фрезами: инструменты приходят
    // отсортированными по убыванию диаметра, и каждый следующий дорабатывает
    // только то, куда предыдущий не дотянулся.
    Region cleared;

    for(size_t tIdx{}, size = tools.size(); const Tool& tool: tools) {
        const Cutter cutter = job.cutter(tool);

        // Обход детали по контуру достаётся САМОЙ ШИРОКОЙ фрезе -- она идёт
        // первой, и поле у самой детали её же и ждёт. Прочим там делать
        // нечего: заметённую полосу они обходят, как и всё уже выбранное.
        // Со счётными витками обход -- первый из них.
        auto [result, cutArea, keepOut] = tIdx == 0 && !steps && job.side() == GCode::Outer ? source | outline(cutter) : Outline{};
        const bool counted = steps && tIdx == 0;
        if(counted) {
            result = fixedStepLoops(job, source, stepBodies, cutter, steps);
            if(!result.empty()) cutArea = result | swept(cutter);
        }
        job.incCurrent();

        // Куда нельзя вести ЦЕНТР этой фрезы: вглубь уже выбранного, отступив
        // от его края на радиус. Ближе к краю фреза ещё снимает материал.
        // Край полосы счётных витков и край снятого -- одна и та же линия,
        // посчитанная двумя путями: без допуска по ней шли бы пустые петли.
        const double margin = steps ? 4.0 * Geo::exitWeldTolerance : 0.0;
        const Region forbidden = cleared.empty()
            ? std::move(keepOut)
            : cleared | offset(cutter, margin - cutter.diameter);

        // Отсев -- тот же, что у одиночной фрезы (createStdFull): только волосяные
        // обрывки от вычета. Область здесь -- для ЦЕНТРА фрезы, и маленькая она
        // ещё не значит, что фреза не войдёт: порог крупнее отдавал такие места
        // следующей, тонкой, и та выбирала их в несколько раз дольше.
        Lines fill;
        const Region region = counted
            ? Region{}
            : fillArea(bodies, cutter, forbidden, forbidden.empty() ? 0.0 : cutter.radius() * 0.5) | tap(job, "area");
        const Lines edge = tIdx && skipShort > 0.0 ? forbidden.contours() : Lines{};
        Bodies skipped;
        for(const Geo::Polygon& part: region.all()) {
            Geo::checkCancelled();
            if(!edge.empty() && part.perimeter() < skipShort && isDeadEnd(part, edge))
                skipped.push_back(part);
            else
                fill.append_range(Region{part} | loops(-cutter.stepOver));
        }
        job.incCurrent();

        if(!fill.empty()) {
            cutArea |= fill | offset(cutter, cutter.diameter);
            result.append_range(std::move(fill));
        }

        const bool finishing = finish && tIdx + 1 == size;
        if(!result.empty() || finishing) {
            Cut cut{std::move(result) | tap(job, "loops") | stack(cutter, job), std::move(cutArea)};
            if(finishing) {
                cleared |= cut.swept;
                Cut walls{std::move(cut.passes), cleared};
                finishWalls(job, finish, walls);
                cut.passes = std::move(walls.passes);
                cut.swept |= walls.swept - cleared;
            }
            if(!cut.empty()) {
                cleared |= cut.swept;
                // Параметры каждой фрезы -- свои: номер инструмента у УП разный.
                job.setParam(GCode::Params::MultiToolIndex, static_cast<ssize_t>(tIdx));
                deliver(new File{job.result(std::move(cut))}, tool);
            }
        }

        // Пропущенный угол следующей, ещё более тонкой фрезе тоже не достаётся.
        if(!skipped.empty())
            cleared |= GCode::Steps::join(skipped) | offset(cutter, cutter.diameter);

        // Последний файл -- хоть готовый, хоть пустой -- отправит сам
        // Creator::createGc.
        if(++tIdx < size) next();
    }
}

File::File()
    : GCode::File() { }

// Текст УП здесь не строится: конструктор зовёт Creator из рабочего потока,
// а генерация трогает QJSEngine поста и буфер обмена -- это делает
// GCode::Form::fileHandler уже в GUI-потоке.
File::File(GCode::Params&& newGcp)
    : GCode::File{std::move(newGcp)} { }

void File::createGi() {
    // switch (gcp.gcType) {
    // case GCode::Raster:
    // createGiRaster();
    // break;
    // case GCode::Pocket:
    createGiPocket();
    // break;
    // default: break;
    // }

    itemGroup()->setVisible(true);
}

} // namespace PocketOffset
