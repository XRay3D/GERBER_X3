/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                          *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "pocketoffset.h"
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

void Creator::create() {
    assert(gcp.side() != GCode::On);

    const double depth = gcp.params[GCode::Params::Depth].toDouble();

    const auto it = gcp.params.find(OffsetSteps);
    const int steps = it == gcp.params.end() ? 0 : std::max(0, static_cast<int>(it->second.toInt()));

    // Припуск у стенок оставляют все фрезы, а снимает его последняя, самая
    // тонкая: стенка выходит одной поверхностью, вместе с углами.
    if(takeAllowance(gcp.tools.back(), depth)) leaveAllowance();

    if(gcp.tools.size() > 1)
        createMultiTool(gcp.tools, depth, steps);
    else if(steps)
        createFixedSteps(gcp.tools.front(), depth, steps);
    else
        createStdFull(gcp.tools.front(), depth);
}

namespace {

// Концентрические петли от region с шагом step: петля i -- офсет region на
// base + 2*step*i (delta у Geo::Inflate -- ПОЛНАЯ ширина, а контур уезжает
// на её половину, отсюда удвоение; при base == 0 первая петля -- сам
// region). Отрицательный шаг идёт внутрь и кончается сам, когда сжимать
// нечего; положительный не кончится никогда, там limit обязателен.
//
// Каждая петля считается офсетом ИСХОДНОЙ области на суммарную глубину, а НЕ
// офсетом предыдущей петли. Результат тот же -- офсеты диском складываются,
// (X ⊖ D(a)) ⊖ D(b) = X ⊖ D(a+b), -- а цена разная, и разная катастрофически:
// цепочка каждый раз подаёт на вход результат прошлого офсета, у которого дуг
// уже вдвое больше, и растёт это геометрически. На меди gerber1.gbr фрезой
// 0.5 мм седьмой виток занимал 8.8 с и 2.6 ГБ (первый -- 0.4 с), а восьмой
// падал с bad_alloc; от исходной области все 22 витка идут по 80-130 мс при
// ровных 150 МБ.
//
// Тот же факт независимости петель кормит и потоки: серия считается ВОЛНАМИ
// по Geo::InflateSeries -- по офсету на ядро, -- потому что одиночный
// Inflate распараллелен лишь частично, и последовательный цикл упирался в
// его серийный хвост. base для того здесь и есть: он вносит в серию первый
// отступ на радиус фрезы, который иначе считался бы отдельным офсетом ДО
// начала волн. Волна может пересчитать пару-тройку петель ЗА концом заливки
// (пустых), лимит по габариту держит этот перехлёст малым: эрозия глубже
// полуширины габарита пуста заведомо.
Geo::Polylines concentricLoops(const Geo::Polygons& region, double step, int limit = {}, double base = {}) {
    Geo::Polylines loops;
    if(region.empty()) return loops;

    int maxLoops = limit ? limit : std::numeric_limits<int>::max();
    if(step < 0.0) {
        const QRectF box = region.boundingRect();
        const double reach = std::min(box.width(), box.height()) * 0.5;
        const int cap = 1 + std::max(0, static_cast<int>(std::ceil((reach + base * 0.5) / -step)));
        maxLoops = std::min(maxLoops, cap);
    }

    const int wave = std::max(2u, std::thread::hardware_concurrency());
    for(int i{}; i < maxLoops;) {
        // Точка отмены: волн заранее не знает никто, и одна волна большой
        // области -- уже заметное время. Прогресс здесь не двигают, его шаг --
        // тело целиком.
        Geo::checkCancelled();
        const int n = std::min(wave, maxLoops - i);
        std::vector<double> deltas(static_cast<std::size_t>(n));
        for(int k{}; k < n; ++k) deltas[static_cast<std::size_t>(k)] = base + 2.0 * step * (i + k);
        for(const Geo::Polygons& loop: Geo::InflateSeries(region, deltas)) {
            if(loop.empty()) return loops;
            // contours() отдаёт уже без вырожденного: схлопнувшиеся в точку
            // куски офсета Geo отсеивает при материализации сама.
            loops.append_range(loop.contours());
        }
        i += n;
    }
    return loops;
}

// Мелочь, ради которой фрезу не опускают: обрывок, у которого и площадь меньше
// круга радиусом minFeature, и периметр короче четырёх minFeature, -- шум офсета.
void removeSmall(Geo::Polygons& region, double minFeature) {
    const double minArea = minFeature * minFeature * std::numbers::pi;
    const double minPerimeter = minFeature * 4.0;
    std::vector<Geo::Polygon> kept;
    for(const Geo::Polygon& polygon: region.all())
        if(std::abs(polygon.area()) >= minArea || polygon.perimeter() >= minPerimeter)
            kept.push_back(polygon);
    region = kept.empty() ? Geo::Polygons{} : Geo::Polygons{std::span<const Geo::Polygon>{kept}};
}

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

} // namespace

// Что выбирает фреза: изнутри -- саму медь, снаружи -- всё, что медью НЕ
// занято, то есть поле вокруг детали ВМЕСТЕ с дырками в ней. Отсюда и общий
// вид «граница минус медь»: разность сама разложит вложенность, и остров в
// дырке останется нетронутым.
//
// Различаются случаи только самой границей.
//
// Наружных контуров НЕСКОЛЬКО -- граница габаритная рамка с отступом в диаметр
// САМОЙ ШИРОКОЙ фрезы набора (инструменты приходят отсортированными по
// убыванию диаметра): ей врезаться в поле первой, и меньшего отступа ей не
// хватит. Запас чуть больше диаметра -- иначе поле пережимается в ноль там,
// где деталь касается своего же габарита.
//
// Контур ОДИН -- рамки нет вовсе: материал за деталью не кончается, границу
// там задавать нечем и незачем. Снаружи остаётся один проход вокруг детали
// (outerContourPass), а карман сводится к её дыркам -- границей служит её же
// внешний контур.
//
// groupedPaths(Grouping::Cutoff) для этого не годится, хотя прежде звался
// именно он: тот выбрасывает поле, стоит появиться хоть одной дырке в меди.
const std::vector<Geo::Polygon>& Creator::pocketBodies(const double depth) {
    if(gcp.side() != GCode::Outer)
        return groupedPaths(GCode::Grouping::Copper);

    groupedPss.clear();
    if(closedSrc.empty()) return groupedPss;

    const Geo::Polygons solid = solidBodies();

    Geo::Polylines bound;
    if(solid.all().size() == 1)
        bound.push_back(solid.all().front().outer());
    else {
        const Tool& widest = gcp.tools.front();
        const QPointF shift = spotShift(widest); // поле -- во всю длину пятна
        const double margin = (widest.getDiameter(depth) + 2.0 * std::hypot(shift.x(), shift.y())) * 1.005;
        bound.push_back(GCode::boundingFrame(closedSrc.boundingRect(), margin));
    }

    // Вычитается медь КАК ЕСТЬ, со всей своей вложенностью: остров в дырке --
    // материал, и трогать его нельзя.
    groupedPss = (Geo::Polygons{bound} - closedSrc).all();
    return groupedPss;
}

// Деталь снаружи -- это её силуэт: дырка границей детали не является, а остров
// в дырке -- не наружный контур. Объединение сплошных границ разбирает и то, и
// другое разом: контуры острова и его носителя сливаются в один.
Geo::Polygons Creator::solidBodies() const {
    Geo::Polylines outers;
    for(const Geo::Polygon& body: closedSrc.all())
        outers.push_back(body.outer());
    return Geo::Polygons{outers};
}

// Явный проход вокруг детали -- ровно на радиус от её внешнего контура.
// Заливка сама его не даёт: снаружи поле зажато между деталью и рамкой, а та
// отстоит всего на диаметр -- после сжатия на радиус с каждой стороны от поля
// остаётся волосяной след, при единственном же контуре рамки нет вовсе.
// Фиксированные шаги -- другое дело: там витки и так обходят деталь кругом,
// туда этот проход не идёт.
//
// Возвращает заметённую полосу и то, куда фрезе после неё незачем: эрозия
// полосы на радиус -- места, где снимать уже нечего, -- и шаг заливки в обе
// стороны от самой траектории. Одной эрозии мало: от полосы шириной в диаметр
// она оставляет саму линию, нулевой площади, и первый виток заливки ложился
// точно на уже пройденный контур. Изнутри детали проходу этому места нет --
// там первая петля заливки и есть обход по контуру.
Creator::ContourPass Creator::outerContourPass() {
    if(gcp.side() != GCode::Outer || closedSrc.empty()) return {};

    Geo::Polylines loops;
    for(const Geo::Polygon& body: Geo::InflateSpot(solidBodies(), +toolDiameter, toolShift).all())
        loops.push_back(body.outer());
    if(loops.empty()) return {};

    // Заметённое -- полоса шириной в диаметр вдоль самой траектории. Раздуть
    // петлю как область здесь нельзя: она ТЕЛО, и внутри неё лежит деталь, к
    // которой фреза не прикасалась.
    const Geo::Polygons track{loops};
    ContourPass pass{
        .swept = toolShift.isNull() ? track.boundaryBand(dOffset) : sweptAlong(loops, toolDiameter, toolShift),
        .keepOut = track.boundaryBand(std::min(stepOver, toolDiameter))};
    pass.keepOut |= Geo::InflateSpot(pass.swept, -toolDiameter, toolShift);

    // Материал у этой петли ВНУТРИ: это обход детали, а не стенка кармана. Для
    // stacking() сторону материала выражает ориентация контура (см. там же),
    // отсюда разворот -- и попутный ход получается тот же, что у Profile
    // снаружи.
    for(Geo::Polyline& loop: loops)
        loop.reverse();

    returnPs.append_range(std::move(loops));
    return pass;
}

// Общая область заливки: тела, врезанные на радиус, минус уже выбранное, с
// отсевом мелочи. forbidden -- куда нельзя вести ЦЕНТР фрезы; minFeature --
// порог отсева (0 -- не отсеивать).
//
// Врезка -- по телам в несколько потоков: тела независимы, и каждый поток
// работает ТОЛЬКО со своим -- у потоков нет ни одного общего региона.
// Общий регион CGAL потокам давать нельзя вовсе: даже его разложение на
// полигоны лишь снаружи const (BFS-обходчик метит грани флагом visited), а
// конкурентные overlay поверх одного арранжемента роняют разность.
//
// Вычет выбранного -- ОДНОЙ разностью из объединения, а не по телу: тела
// не пересекаются, поэтому (⋃A) - F = ⋃(A - F), но одна разность против
// большого F дешевле десятков таких же. Отсев мелочи от переноса на
// объединение не меняется: он попольгонный.
Geo::Polygons Creator::fillRegion(const std::vector<Geo::Polygon>& bodies, const Geo::Polygons& forbidden, double minFeature) {
    std::vector<Geo::Polygons> eroded(bodies.size());
    Geo::parallelFor(bodies.size(), [&](std::size_t i) {
        eroded[i] = Geo::InflateSpot(Geo::Polygons{bodies[i]}, -toolDiameter, toolShift);
        eroded[i].all(); // материализация тут же, в своём потоке
    });

    std::vector<Geo::Polygon> parts;
    for(const Geo::Polygons& region: eroded)
        parts.append_range(region.all());

    Geo::Polygons all{std::span<const Geo::Polygon>{parts}};
    if(!forbidden.empty()) all -= forbidden;
    if(minFeature > 0.0) removeSmall(all, minFeature);
    return all;
}

// Область, которую фреза заметает вдоль траектории. Прежде она собиралась
// отдельными офсетами внутрь и наружу; в точном домене это ровно раздувание
// самой траектории на диаметр.
void Creator::finishPocket(const Tool& tool, Geo::Polygons&& cutArea) {
    stacking(returnPs);
    if(allowance_ > 0.0) finishPockets(cutArea);
    if(returnPss.empty()) return; // пустой файл отправит createGc
    gcp.toolPathss = std::move(returnPss);
    gcp.setPocketAreaCurves(std::move(cutArea));
    file_ = new File{std::move(gcp)};
    file_->setFileName(tool.nameEnc());
}

void Creator::finishPockets(Geo::Polygons& cutArea) {
    Geo::Polylines walls = wallContours();
    GCode::sortByProximity(walls, App::home().pos() + App::zero().pos());
    cutArea |= finishWalls(std::move(walls), cutArea);
}

// Витки внутрь тела, от стенки. Отступ на радиус -- это base серии: офсеты
// диском складываются, и первый уходит в общую волну, а не считается до неё.
// У вытянутого пятна отступ не диск -- он идёт отдельно.
Geo::Polylines Creator::innerLoops(const Geo::Polygon& body, int limit) const {
    if(toolShift.isNull())
        return concentricLoops(Geo::Polygons{body}, -stepOver, limit, -toolDiameter);
    return concentricLoops(Geo::InflateSpot(Geo::Polygons{body}, -toolDiameter, toolShift), -stepOver, limit);
}

Geo::Polylines Creator::fixedStepLoops(const std::vector<Geo::Polygon>& bodies, int steps) {
    Geo::Polylines loops;
    if(gcp.side() == GCode::Inner) {
        for(const Geo::Polygon& body: bodies) {
            loops.append_range(innerLoops(body, steps));
            incCurrent();
        }
        return loops;
    }
    // Снаружи петли идут ОТ детали наружу и сами кончиться не могут:
    // ограничение по числу шагов здесь единственное.
    //
    // Первая петля обходит саму деталь, и материал, край которого она
    // оставляет, у неё ВНУТРИ -- как в outerContourPass, отсюда разворот.
    // У остальных он снаружи: там ещё не снятое поле.
    // Вытянутое пятно отходит от детали на свой размах, а не на радиус: первая
    // петля считается отдельно, остальные -- от неё.
    const bool round = toolShift.isNull();
    const Geo::Polygons first = round ? closedSrc : Geo::InflateSpot(closedSrc, +toolDiameter, toolShift);
    const double base = round ? toolDiameter : 0.0;
    loops = concentricLoops(first, +stepOver, 1, base);
    r::for_each(loops, &Geo::Polyline::reverse);
    if(steps > 1)
        loops.append_range(concentricLoops(
            first, +stepOver, steps - 1, base + 2.0 * stepOver));
    incCurrent();
    return loops;
}

Geo::Polygons Creator::stepBand(const Tool& tool, const double depth, int steps) const {
    if(const QPointF shift = spotShift(tool); !shift.isNull()) { // размах пятна -- дважды: до первого витка и за последним
        const double sign = gcp.side() == GCode::Outer ? +1.0 : -1.0;
        const Geo::Polygons band = Geo::InflateSpot(Geo::InflateSpot(closedSrc, sign * tool.getDiameter(depth), shift),
            sign * (tool.getDiameter(depth) + 2.0 * tool.stepover() * (steps - 1)), shift);
        return gcp.side() == GCode::Outer ? band - closedSrc : closedSrc - band;
    }
    const double width = tool.getDiameter(depth) + tool.stepover() * (steps - 1);
    return gcp.side() == GCode::Outer
        ? Geo::Inflate(closedSrc, 2.0 * width) - closedSrc
        : closedSrc - Geo::Inflate(closedSrc, -2.0 * width);
}

void Creator::createFixedSteps(const Tool& tool, const double depth, int steps) {
    Timer t{__FUNCTION__};
    if(gcp.side() == GCode::On) return;

    toolDiameter = tool.getDiameter(depth);
    toolShift = spotShift(tool);
    dOffset = toolDiameter * 0.5;
    stepOver = tool.stepover();

    const bool inner = gcp.side() == GCode::Inner;
    const std::vector<Geo::Polygon> none;
    const std::vector<Geo::Polygon>& bodies = inner ? groupedPaths(GCode::Grouping::Copper) : none;
    setMax(inner ? bodies.size() : 1);
    setCurrent();
    returnPs = fixedStepLoops(bodies, steps);

    if(returnPs.empty() && allowance_ == 0.0) return; // пустой файл отправит createGc
    // Полоса считается по стенкам, а не по виткам, и включает места, куда фреза
    // не вошла: чистовому нужно выбранное на самом деле.
    finishPocket(tool, allowance_ > 0.0 ? sweptAlong(returnPs, toolDiameter) : stepBand(tool, depth, steps));
}

void Creator::createStdFull(const Tool& tool, const double depth) {
    Timer t{__FUNCTION__};
    if(gcp.side() == GCode::On) return;

    toolDiameter = tool.getDiameter(depth);
    toolShift = spotShift(tool);
    dOffset = toolDiameter * 0.5;
    stepOver = tool.stepover();

    // Снаружи первым идёт обход детали по контуру, и заливка начинается уже за
    // заметённой им полосой.
    auto [cutArea, forbidden] = outerContourPass();

    // dbgPaths(cutArea.contours(), {});

    // Первая петля заливки отстоит от границы на РАДИУС: центр круглой фрезы
    // ближе не подойдёт. delta -- полная ширина, отсюда целый диаметр.
    const std::vector<Geo::Polygon>& bodies = pocketBodies(depth);
    setMax(bodies.size() + 1);
    setCurrent(1); // контурный проход позади

    // Витки идут телом за телом, а не одной серией по всей области: серия
    // объединения математически та же (эрозия объединения есть объединение
    // эрозий), но её мелкие витки таскают за собой ВСЮ область, и волна
    // ждёт самый дорогой из них. По-тельные серии короче и ровнее.
    Geo::Polylines fill;
    if(forbidden.empty()) {
        // Ни вычета, ни отсева -- серия целиком выражается офсетами самого
        // тела (первая петля на радиус -- это base), и врезка уходит в
        // общую волну вместо отдельного счёта до неё.
        for(const Geo::Polygon& body: bodies) {
            fill.append_range(innerLoops(body));
            incCurrent();
        }
    } else {
        // Мелочь отсеивается потому, что поле резал контурный проход: после
        // него у самой полосы остаются обрывки в волос толщиной.
        const Geo::Polygons region = fillRegion(bodies, forbidden, dOffset * 0.5);
        setMax(region.all().size() + 1);
        setCurrent(1);
        for(const Geo::Polygon& part: region.all()) {
            fill.append_range(concentricLoops(Geo::Polygons{part}, -stepOver));
            incCurrent();
        }
    }

    if(!fill.empty()) {
        cutArea |= Geo::InflateSpot(fill, toolDiameter, toolShift);
        returnPs.append_range(std::move(fill));
    }

    // dbgPaths(returnPs, {});

    if(returnPs.empty() && allowance_ == 0.0) return; // пустой файл отправит createGc
    finishPocket(tool, std::move(cutArea));
}

void Creator::createMultiTool(const std::vector<Tool>& tools, double depth, int steps) {
    Timer t{__FUNCTION__};
    if(gcp.side() == GCode::On) return;

    // При счётных витках карман -- полоса, которую должна выбрать самая широкая
    // фреза: сама она идёт по ней этими витками, а остальным достаются тесные
    // места, куда она не вошла.
    const std::vector<Geo::Polygon> bodies = steps ? stepBand(tools.front(), depth, steps).all() : pocketBodies(depth);
    const std::vector<Geo::Polygon> stepBodies = steps && gcp.side() == GCode::Inner
        ? groupedPaths(GCode::Grouping::Copper)
        : std::vector<Geo::Polygon>{};

    setMax(2 * tools.size() + (steps ? std::max<size_t>(stepBodies.size(), 1) : 0));
    setCurrent();

    const auto skip = gcp.params.find(SkipShort);
    // Чистовой проходит стенку целиком, и пропущенный угол резал бы полной
    // фрезой: с ним выбирается всё.
    const double skipShort = skip != gcp.params.end() && allowance_ == 0.0 ? skip->second.toDouble() : 0.0;

    // Выбранное предыдущими, более крупными фрезами: инструменты приходят
    // отсортированными по убыванию диаметра, и каждый следующий дорабатывает
    // только то, куда предыдущий не дотянулся.
    Geo::Polygons cleared;

    for(size_t tIdx{}, size = tools.size(); const Tool& tool: tools) {
        returnPs.clear();
        returnPss.clear();
        // Файл прошлой фрезы больше не наш: не обнулив его, пустая последняя
        // итерация отправила бы его вторично -- createGc в конце шлёт file_
        // как есть.
        file_ = nullptr;
        toolDiameter = tool.getDiameter(depth);
        toolShift = spotShift(tool);
        dOffset = toolDiameter * 0.5;
        stepOver = tool.stepover();

        // Обход детали по контуру достаётся САМОЙ ШИРОКОЙ фрезе -- она идёт
        // первой, и поле у самой детали её же и ждёт. Прочим там делать
        // нечего: заметённую полосу они обходят, как и всё уже выбранное.
        // Со счётными витками обход -- первый из них.
        auto [cutArea, keepOut] = tIdx == 0 && !steps ? outerContourPass() : ContourPass{};
        const bool counted = steps && tIdx == 0;
        if(counted) {
            returnPs = fixedStepLoops(stepBodies, steps);
            if(!returnPs.empty()) cutArea = sweptAlong(returnPs, toolDiameter, toolShift);
        }
        incCurrent();

        // Куда нельзя вести ЦЕНТР этой фрезы: вглубь уже выбранного, отступив
        // от его края на радиус. Ближе к краю фреза ещё снимает материал.
        // Край полосы счётных витков и край снятого -- одна и та же линия,
        // посчитанная двумя путями: без допуска по ней шли бы пустые петли.
        const double margin = steps ? 4.0 * Geo::exitWeldTolerance : 0.0;
        const Geo::Polygons forbidden = cleared.empty()
            ? std::move(keepOut)
            : Geo::InflateSpot(cleared, margin - toolDiameter, toolShift);

        // Отсев -- тот же, что у одиночной фрезы (createStdFull): только волосяные
        // обрывки от вычета. Область здесь -- для ЦЕНТРА фрезы, и маленькая она
        // ещё не значит, что фреза не войдёт: порог крупнее отдавал такие места
        // следующей, тонкой, и та выбирала их в несколько раз дольше.
        Geo::Polylines fill;
        const Geo::Polygons region = counted
            ? Geo::Polygons{}
            : fillRegion(bodies, forbidden, forbidden.empty() ? 0.0 : dOffset * 0.5);
        const Geo::Polylines edge = tIdx && skipShort > 0.0 ? forbidden.contours() : Geo::Polylines{};
        std::vector<Geo::Polygon> skipped;
        for(const Geo::Polygon& part: region.all()) {
            Geo::checkCancelled();
            if(!edge.empty() && part.perimeter() < skipShort && isDeadEnd(part, edge))
                skipped.push_back(part);
            else
                fill.append_range(concentricLoops(Geo::Polygons{part}, -stepOver));
        }
        incCurrent();

        if(!fill.empty()) {
            cutArea |= Geo::InflateSpot(fill, toolDiameter, toolShift);
            returnPs.append_range(std::move(fill));
        }

        const bool finishing = allowance_ > 0.0 && tIdx + 1 == size;
        if(!returnPs.empty() || finishing) {
            stacking(returnPs);
            if(finishing) {
                cleared |= cutArea;
                Geo::Polygons finished = cleared;
                finishPockets(finished);
                cutArea |= finished - cleared;
            }
            if(!returnPss.empty()) {
                cleared |= cutArea;
                // Параметры КОПИРУЮТСЯ, а не переносятся: прежний код делал
                // File{std::move(gcp)} прямо в цикле, и второму инструменту
                // доставался уже выпотрошенный gcp -- ни инструментов, ни
                // исходной геометрии.
                GCode::Params toolGcp = gcp;
                toolGcp.params[GCode::Params::MultiToolIndex] = static_cast<ssize_t>(tIdx);
                toolGcp.toolPathss = std::move(returnPss);
                toolGcp.setPocketAreaCurves(std::move(cutArea));
                file_ = new File{std::move(toolGcp)};
                file_->setFileName(tool.nameEnc());
            }
        }

        // Пропущенный угол следующей, ещё более тонкой фрезе тоже не достаётся.
        if(!skipped.empty())
            cleared |= Geo::InflateSpot(Geo::Polygons{std::span<const Geo::Polygon>{skipped}}, toolDiameter, toolShift);

        // Последний файл -- хоть готовый, хоть пустой -- отправит сам
        // Creator::createGc.
        if(++tIdx < size) emit fileReady(file_, run_, false);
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
