/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_steps.h"

#include "gc_creator.h"
#include "gc_pathutils.h"

#include "app.h"
#include "gi_point.h"
#include "project.h"
#include "settings.h"
#include "utils.h"

#include "geo/cancel.h"
#include "geo/fill.h"
#include "geo/parallel.h"
#include "geo/path.h"
#include "geo/util.h"

#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <thread>

namespace GCode {

//------------------------------------------------------------------------------
// Задание

Job::Job(Creator& shell, Params&& params, Region&& closed, Lines&& open)
    : shell_{shell}
    , params_{std::move(params)}
    , closed_{std::move(closed)}
    , open_{std::move(open)} { }

// Геометрия программы лежит в координатах файла, а снизу УП зеркалится по X:
// там поворот пятна лазера берётся встречный, чтобы на станке оно осталось
// таким, как задано в инструменте.
Cutter Job::cutter(const Tool& tool, double depth) const {
    current_ = &tool;
    return {&tool, tool.getDiameter(depth), tool.stepover(), tool.spotShift(mirrored())};
}

QPointF Job::start() const { return App::home().pos() + App::zero().pos(); }

double Job::glue() const { return App::project().glue(); }

void Job::setMax(int max) const { Progress::setMax(max); }
void Job::setCurrent(int current) const { Progress::setCurrent(current); }
void Job::incCurrent() const { Progress::incCurrent(); }
void Job::message(const QString& text) const { shell_.setMsg(text); }
std::stop_token Job::stopToken() const { return shell_.stopToken(); }

Params Job::result(Passes&& passes) const {
    if(taps_) taps_->tap("passes", passes);
    Params out = params_;
    out.toolPathss = std::move(passes);
    return out;
}

Params Job::result(Passes&& passes, Region&& area) const {
    Params out = result(std::move(passes));
    out.setPocketAreaCurves(std::move(area));
    return out;
}

void Job::tapSource() {
    if(taps_) taps_->tap("source", closed_);
}

namespace {

// Полоса, которую фреза сняла вдоль петель. Замкнутый контур для Inflate --
// залитая фигура, а при счётных витках середина остаётся нетронутой: петли
// размыкаются, повторив первую вершину в конце.
// shift -- вытянутость пятна лазера, у фрезы ноль.
Region sweptAlong(Lines loops, double diameter, QPointF shift) {
    for(Geo::Polyline& loop: loops)
        if(loop.closed) {
            loop.push_back(Geo::Vertex{loop.front()});
            loop.closed = false;
        }
    return Geo::InflateSpot(loops, diameter, shift);
}

// Жил в myclipper.h вместе с целочисленным клиппером; здесь он нужен сам по
// себе -- половина стороны квадрата, вписанного в пятно фрезы.
constexpr double sqrt1_2 = std::numbers::sqrt2 * 0.5;

// Укорачивает полилинию с НАЧАЛА на `length` вдоль пути. Длина считается по
// дуге, а не по хорде, поэтому на скруглении обрезка не промахивается.
// Возвращает false, если укорачивать оказалось нечего -- путь короче.
bool trimFront(Geo::Polyline& path, double length) {
    if(path.size() < 2) return false;
    if(length <= 0.0) return true;
    Geo::Polyline rest = Geo::splitAt(path, length).second;
    if(rest.empty()) return false; // съели весь путь
    rest.width = path.width;
    path = std::move(rest);
    return path.size() >= 2;
}


void dogBone(Geo::Polyline& path, double toolDiameter, bool convent) {
    const double trimDepth = (toolDiameter - toolDiameter * sqrt1_2) * sqrt1_2;
    const double sqareSide = toolDiameter * sqrt1_2 * 0.5;

    // Угол ВНУТРЕННЕГО стыка в том направлении обхода, которое выставил
    // order, то есть в согласии с Params::reversedTravel. Перевернёшь
    // разворот там -- углы здесь станут дополнительными, и подрезка перестанет
    // находить хоть что-то, МОЛЧА. Знак нырка идёт за testAngle, а не за
    // convent сам по себе: 90 -- поворот налево, кость ныряет направо.
    const double testAngle = convent ? 90.0 : 270.0;
    const double trimAngle = convent ? -45.0 : +45.0;

    // Вершина нырка или nullopt, если угол не тот или кость в него не влезает.
    auto dogBone = [=](const Geo::Vertex& prev, const Geo::Vertex& corner,
                       const Geo::Vertex& next) -> std::optional<QPointF> {
        // Стык с дугой пропускается: QLineF по вершинам даёт угол ХОРДЫ, а не
        // касательной, и нырок ушёл бы не туда. Прежде дуг здесь не было вовсе
        // -- всё приходило ломаными из целочисленного клиппера.
        if(prev.isArc() || corner.isArc()) return {};

        QLineF l1{prev, corner};
        QLineF l2{corner, next};
        if(std::abs(l1.angleTo(l2) - testAngle) > 1.e-3) return {};       // угол не прямой
        if(l1.length() < sqareSide || l2.length() < sqareSide) return {}; // кость не влезает

        l2.setAngle(l1.angle() + trimAngle);
        l2.setLength(trimDepth);
        return l2.p2();
    };

    // Прежний обход шёл сырыми указателями по path.data() и вставлял вершины в
    // середину, держась на заранее выданном reserve. Здесь путь собирается
    // заново -- то же самое, но без зависимости от перевыделения.
    const std::size_t count = path.size();
    if(count < 3) return;

    Geo::Polyline out;
    out.closed = path.closed;
    out.width = path.width;
    out.reserve(count * 3);

    // У разомкнутого пути крайние вершины углами не бывают: соседа с одной
    // стороны просто нет.
    const std::size_t first = path.closed ? 0 : 1;
    const std::size_t last = path.closed ? count : count - 1;

    // Индексами, а не рэнджами: соседей у замкнутого пути надо брать по кругу, и
    // v::pairwise/adjacent последнюю пару (back -> front) не дают.
    for(std::size_t i{}; i < count; ++i) {
        const Geo::Vertex& corner = path[i];
        std::optional<QPointF> trim;
        if(first <= i && i < last)
            trim = dogBone(path[(i + count - 1) % count], corner, path[(i + 1) % count]);
        if(trim) // дойти до угла, нырнуть и вернуться (прогиб у них нулевой)
            out.append_range(std::array{corner, Geo::Vertex{*trim}});
        out.push_back(corner); // прогиб исходящего сегмента остаётся на ней
    }

    path = std::move(out);
}


} // namespace

namespace Steps::Fn {

//------------------------------------------------------------------------------
// Регион -> регион

Region offset(const Region& region, const Cutter& cutter, double delta) {
    return Geo::InflateSpot(region, delta, cutter.shift);
}

Region offset(const Lines& lines, const Cutter& cutter, double delta) {
    return Geo::InflateSpot(lines, delta, cutter.shift);
}

Region offset(const Region& region, double delta) { return Geo::Inflate(region, delta); }

Region offset(const Lines& lines, double delta) { return Geo::Inflate(lines, delta); }

// Деталь снаружи -- это её силуэт: дырка границей детали не является, а остров
// в дырке -- не наружный контур. Объединение сплошных границ разбирает и то, и
// другое разом: контуры острова и его носителя сливаются в один.
Region solid(const Region& region) {
    Lines outers;
    for(const Geo::Polygon& body: region.all())
        outers.push_back(body.outer());
    return Region{outers};
}

// Разбор региона на тела с отверстиями. Дерево вложенности для этого не нужно:
// Geo::Polygons и ЕСТЬ разобранная вложенность.
Bodies bodies(const Region& region) { return region.all(); }

Bodies cutouts(const Region& region, double margin, bool keepFrame) {
    Bodies result;
    if(region.empty()) return result;

    // Вырезы -- всё, что осталось от габаритной рамки после вычитания меди.
    // Прежде то же самое получалось объединением с рамкой по EvenOdd и
    // разбором дерева; здесь это прямая разность в точном домене.
    const Region frame{Lines{boundingFrame(region.boundingRect(), margin)}};
    result = (frame - region).all();

    // Среди вырезов есть «поле» между рамкой и деталью -- сама рамка с
    // деталью в качестве дырки. Оно не вырез, а артефакт рамки. Узнаётся
    // по габариту: порядок тел после разности ничем не гарантирован.
    if(!keepFrame && result.size() > 1) {
        const QRectF fr = frame.boundingRect();
        auto isFrame = [&fr](const Geo::Polygon& p) {
            const QRectF r = p.boundingRect();
            constexpr double eps = 1e-6;
            return std::abs(r.left() - fr.left()) < eps && std::abs(r.top() - fr.top()) < eps
                && std::abs(r.right() - fr.right()) < eps && std::abs(r.bottom() - fr.bottom()) < eps;
        };
        if(auto it = r::find_if(result, isFrame); it != result.end())
            result.erase(it);
    }
    return result;
}

Region join(const Bodies& bodies) { return Region{std::span<const Geo::Polygon>{bodies}}; }

// Мелочь, ради которой фрезу не опускают: обрывок, у которого и площадь меньше
// круга радиусом minFeature, и периметр короче четырёх minFeature, -- шум офсета.
Region removeSmall(Region region, double minFeature) {
    const double minArea = minFeature * minFeature * std::numbers::pi;
    const double minPerimeter = minFeature * 4.0;
    std::vector<Geo::Polygon> kept;
    for(const Geo::Polygon& polygon: region.all())
        if(std::abs(polygon.area()) >= minArea || polygon.perimeter() >= minPerimeter)
            kept.push_back(polygon);
    return kept.empty() ? Region{} : Region{std::span<const Geo::Polygon>{kept}};
}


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
Bodies pocketBodies(const Region& region, SideOfMilling side, const Cutter& widest) {
    if(side != Outer) return region.all();
    if(region.empty()) return {};

    const Region body = solid(region);

    Lines bound;
    if(body.all().size() == 1)
        bound.push_back(body.all().front().outer());
    else {
        // поле -- во всю длину пятна
        const double margin = (widest.diameter + 2.0 * std::hypot(widest.shift.x(), widest.shift.y())) * 1.005;
        bound.push_back(boundingFrame(region.boundingRect(), margin));
    }

    // Вычитается медь КАК ЕСТЬ, со всей своей вложенностью: остров в дырке --
    // материал, и трогать его нельзя.
    return (Region{bound} - region).all();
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
Region fillArea(const Bodies& bodies, const Cutter& cutter, const Region& forbidden, double minFeature) {
    std::vector<Region> eroded(bodies.size());
    Geo::parallelFor(bodies.size(), [&](std::size_t i) {
        eroded[i] = Geo::InflateSpot(Region{bodies[i]}, -cutter.diameter, cutter.shift);
        eroded[i].all(); // материализация тут же, в своём потоке
    });

    Bodies parts;
    for(const Region& region: eroded)
        parts.append_range(region.all());

    Region all{std::span<const Geo::Polygon>{parts}};
    if(!forbidden.empty()) all -= forbidden;
    if(minFeature > 0.0) all = removeSmall(std::move(all), minFeature);
    return all;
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
Outline outline(const Region& region, const Cutter& cutter) {
    Outline pass;
    if(region.empty()) return pass;

    for(const Geo::Polygon& body: Geo::InflateSpot(solid(region), +cutter.diameter, cutter.shift).all())
        pass.loops.push_back(body.outer());
    if(pass.loops.empty()) return pass;

    // Заметённое -- полоса шириной в диаметр вдоль самой траектории. Раздуть
    // петлю как область здесь нельзя: она ТЕЛО, и внутри неё лежит деталь, к
    // которой фреза не прикасалась.
    const Region track{pass.loops};
    pass.swept = cutter.shift.isNull() ? track.boundaryBand(cutter.radius()) : sweptAlong(pass.loops, cutter.diameter, cutter.shift);
    pass.keepOut = track.boundaryBand(std::min(cutter.stepOver, cutter.diameter));
    pass.keepOut |= Geo::InflateSpot(pass.swept, -cutter.diameter, cutter.shift);

    // Материал у этой петли ВНУТРИ: это обход детали, а не стенка кармана. Для
    // stack() сторону материала выражает ориентация контура (см. там же),
    // отсюда разворот -- и попутный ход получается тот же, что у профиля
    // снаружи.
    for(Geo::Polyline& loop: pass.loops)
        loop.reverse();
    return pass;
}

//------------------------------------------------------------------------------
// Регион -> линии

Lines contours(const Region& region) { return region.contours(); }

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
Lines loops(const Region& region, double step, int limit, double base) {
    Lines loops;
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


// Витки внутрь тела, от стенки. Отступ на радиус -- это base серии: офсеты
// диском складываются, и первый уходит в общую волну, а не считается до неё.
// У вытянутого пятна отступ не диск -- он идёт отдельно.
Lines innerLoops(const Geo::Polygon& body, const Cutter& cutter, int limit) {
    if(cutter.shift.isNull())
        return loops(Region{body}, -cutter.stepOver, limit, -cutter.diameter);
    return loops(Geo::InflateSpot(Region{body}, -cutter.diameter, cutter.shift), -cutter.stepOver, limit, 0.0);
}

Lines zigzag(const Region& region, double step, double angle) { return Geo::zigzagFill(region, step, angle); }

//------------------------------------------------------------------------------
// Линии -> линии

Lines clip(const Lines& lines, const Region& region, Geo::ClipType_ type) {
    return Geo::clipOpen(type, lines, region);
}

Lines order(Lines contours, const Job& job, Order mode) {
    if(contours.empty()) return contours;

    // Вложенность концентрических контуров -- то, ради чего прежде строился
    // PolyTree: объединение по EvenOdd вместе с синтетической рамкой вокруг
    // всего. Рамка была нужна лишь затем, чтобы у реальных контуров глубина
    // считалась от единицы; у nestingForest она 0-базовая, так что ни рамки,
    // ни отбрасывания её ветки (`nesting > 2`) больше нет.
    const NestingForest forest = nestingForest(contours);

    Geo::Polylines ordered;
    ordered.reserve(contours.size());

    if(mode == Order::ByDepth) {
        std::map<int, Geo::Polylines> byDepth;
        for(auto&& [i, path]: v::enumerate(contours))
            byDepth[forest.depth[i]].emplace_back(std::move(path));

        const QPointF start = job.start();
        for(auto& [depth, paths]: byDepth) {
            if(paths.size() > 1)
                sortByProximity(paths, start);
            ordered.append_range(paths | v::as_rvalue); // именно as_rvalue: иначе копия
        }
    } else {
        QPointF from = App::settings().mkrZeroOffset();
        auto walk = [&](this auto&& walk, std::size_t idx) -> void {
            Geo::Polyline path = std::move(contours[idx]);
            // Врезаться дешевле там, где инструмент уже оказался.
            rotateToNearest(path, from);
            from = path.back();
            ordered.emplace_back(std::move(path));
            for(std::size_t child: forest.children[idx])
                walk(child);
        };
        for(std::size_t root: forest.roots)
            walk(root);
    }

    // Изнутри наружу: обход строился от объемлющих контуров к вложенным, а
    // снимать материал начинают с внутренних.
    r::reverse(ordered);

    if(job.reversedTravel())
        r::for_each(ordered, &Geo::Polyline::reverse);

    // Чистки StripDuplicates/SimplifyPath не стало: они убирали шум
    // целочисленного клиппера, которого у точного домена нет.
    r::for_each(ordered, &Geo::Polyline::close); // замкнутость -- ФЛАГ, а не повтор вершины
    return ordered;
}


Lines nearest(Lines lines, QPointF from) {
    sortByProximity(lines, from);
    return lines;
}

Passes nearest(Passes passes, QPointF from) {
    sortByProximity(passes, from);
    return passes;
}

Lines merge(Lines lines, double glue, bool loops) {
    mergePolylines(lines, glue, loops);
    return lines;
}

Lines reversed(Lines lines, bool on) {
    if(on) r::for_each(lines, &Geo::Polyline::reverse);
    return lines;
}

Lines trimEnds(Lines paths, const Cutter& cutter) {
    // Прежде то же самое делалось морфологически: путь раздувался в капсулу
    // (Miter/Butt), сжимался обратно и обрезал сам себя как открытый субъект.
    // Ни таких стыков, ни обрезки открытого пути в Geo нет, да и незачем --
    // трюк сводился к «укоротить на радиус с каждого конца».
    const double radius = cutter.diameter * 0.5;

    auto trimBothEnds = [radius, &cutter](Geo::Polyline& path) {
        if(path.perimeter() <= cutter.diameter) return false; // после обрезки не осталось бы ничего
        if(!trimFront(path, radius)) return false;
        path.reverse();
        const bool ok = trimFront(path, radius);
        path.reverse();
        return ok;
    };

    // Обрезка и выбрасывание -- разными проходами: предикату erase_if менять
    // элементы не положено, он вызывается через remove_if.
    for(Geo::Polyline& path: paths)
        if(!trimBothEnds(path)) path.clear();
    std::erase_if(paths, [](const Geo::Polyline& path) { return path.empty(); });
    return paths;
}


Lines dogBones(Lines lines, const Cutter& cutter, bool convent) {
    for(Geo::Polyline& path: lines) dogBone(path, cutter.diameter, convent);
    return lines;
}

Lines solidLines(Lines lines) {
    std::erase_if(lines, [](const Geo::Polyline& path) { return path.size() < 2; });
    return lines;
}

//------------------------------------------------------------------------------
// Линии -> проходы

Passes stack(Lines paths, const Cutter& cutter, const Job& job) {
    Passes passes;
    if(paths.empty()) return passes;
    Timer t{"stacking"};

    // Вложенность концентрических петель -- то, ради чего прежде строился
    // PolyTree с объединением по EvenOdd. Петли офсета друг друга не режут,
    // так что достаточно проверок принадлежности.
    const NestingForest forest = nestingForest(paths);

    // Направление фрезерования задаёт САМ контур. Петли приходят из точного
    // домена в каноне (Geo::Polygons::contours: внешняя граница против часовой,
    // дырки по часовой), а канон здесь и есть ПОПУТНЫЙ ход: материал по нему
    // всегда справа -- у стенки кармана он снаружи петли, у острова внутри.
    // Встречный ход -- разворот всех петель разом, и сторона фрезерования на
    // это не влияет: её роль (Params::reversedTravel) уже сыграна тем, с какой
    // стороны от детали построена сама область.
    //
    // Чётность вложенности, которую брали прежде, для этого не годится:
    // концентрические петли лежат одна в другой, и глубина растёт с каждым
    // витком офсета -- направление чередовалось бы от прохода к проходу, и
    // попутным выходил бы лишь каждый второй. Ср. order: там на каждую границу приходится один контур, и общее
    // правило Params::reversedTravel работает как есть.
    auto orient = [convent = job.convent()](Geo::Polyline& path) {
        if(convent) path.reverse();
    };

    std::function<void(std::size_t, bool)> walk = [&](std::size_t idx, bool newGroup) {
        Geo::Polyline path = paths[idx];
        orient(path);

        if(newGroup || passes.empty()) {
            passes.push_back({std::move(path)});
        } else {
            // Вложенная петля идёт тем же проходом, только если до неё не
            // дальше диаметра инструмента: иначе переезд всё равно подъёмом.
            // Мерится расстояние от вершин вложенной до КОНТУРА объемлющей:
            // у офсетных петель это ровно шаг, где бы ни стояли вершины.
            // Прежняя мерка вершина-вершина рвала заливку круглой дырки на
            // несколько проходов -- две вершины окружности после каждого
            // офсета оказываются где придётся.
            const Geo::Polyline& prev = passes.back().back();
            double best = std::numeric_limits<double>::max();
            for(const Geo::Vertex& b: path)
                best = std::min(best, closestPoint(prev, b).distance);

            if(best <= cutter.diameter)
                passes.back().emplace_back(std::move(path));
            else
                passes.push_back({std::move(path)});
        }

        for(std::size_t i{}; std::size_t child: forest.children[idx])
            walk(child, i++ != 0);
    };

    for(std::size_t root: forest.roots)
        walk(root, true);

    // Изнутри наружу: обход строился от объемлющих петель к вложенным, а
    // снимать материал начинают с внутренних.
    //
    // Начало каждой следующей петли -- в ближайшей к концу предыдущей ТОЧКЕ
    // контура (замкнутая петля кончается там, где началась). Переезд между
    // витками тогда ровно шаг офсета, по нерасчищенному ещё телу кармана,
    // и скрипт ведёт его подачей, не поднимая фрезу. Крутить надо именно в
    // порядке фрезерования: сдвиг, сделанный при обходе от объемлющей к
    // вложенной, для обратного хода бесполезен -- он ставил начало
    // ВЛОЖЕННОЙ, а ехать предстоит от неё к объемлющей.
    for(Geo::Polylines& group: passes) {
        r::reverse(group);
        for(std::size_t i = 1; i < group.size(); ++i)
            rotateToClosest(group[i], group[i - 1].front());
    }

    sortByProximity(passes, job.start());
    return passes;
}


// Через emplace_back, а не список инициализации: тот всегда копирует.
Passes each(Lines lines) {
    Passes passes;
    passes.reserve(lines.size());
    for(Geo::Polyline& path: lines) {
        Lines group;
        group.emplace_back(std::move(path));
        passes.emplace_back(std::move(group));
    }
    return passes;
}

Region swept(Lines lines, const Cutter& cutter) {
    return sweptAlong(std::move(lines), cutter.diameter, cutter.shift);
}

//------------------------------------------------------------------------------
// Вставки

Region unite(Region region, const Region& other) { return std::move(region |= other); }
Region subtract(Region region, const Region& other) { return std::move(region -= other); }
Region intersect(Region region, const Region& other) { return std::move(region &= other); }

Region tap(Region value, const Job& job, std::string_view point) {
    if(Taps* taps = job.taps()) taps->tap(point, value);
    return value;
}

Lines tap(Lines value, const Job& job, std::string_view point) {
    if(Taps* taps = job.taps()) taps->tap(point, value);
    return value;
}

Passes tap(Passes value, const Job& job, std::string_view point) {
    if(Taps* taps = job.taps()) taps->tap(point, value);
    return value;
}

} // namespace Steps::Fn

//------------------------------------------------------------------------------
// Чистовой

Finish Finish::take(Job& job, const Tool& tool, double depth) {
    Finish finish;
    job.dropParam(Params::FinishFrom);
    if(!job.params().finishing() || tool.type() == Tool::Laser || job.side() == On) return finish;
    finish.diameter = tool.getDiameter(depth);
    // Больше четверти диаметра чистовой не снимает, меньше допуска -- нечего.
    finish.allowance = std::clamp(job.params().allowance(), 10.0 * Geo::exitWeldTolerance, finish.diameter * 0.25);
    job.setParam(Params::Allowance, finish.allowance);
    return finish;
}

Region Finish::leave(const Job& job, const Region& source) {
    walls = source;
    return Geo::Inflate(walls, (job.side() == Outer ? +2.0 : -2.0) * allowance);
}

Lines Finish::wallContours(const Job& job) const {
    Lines contours = Geo::Inflate(walls, (job.side() == Outer ? +1.0 : -1.0) * diameter).contours();
    if(job.reversedTravel()) r::for_each(contours, &Geo::Polyline::reverse);
    return contours;
}

Region Finish::apply(Job& job, Passes& passes, Lines contours, const Region& swept,
    const std::function<bool(QPointF)>& canLeadAt) const {
    auto canLead = [&canLeadAt](QPointF point) { return !canLeadAt || canLeadAt(point); };
    const double allowance_ = allowance;
    std::erase_if(contours, [](const Geo::Polyline& contour) { return contour.size() < 2; });
    if(contours.empty()) return {};

    // Где середина фрезы может стоять, не касаясь материала. Допуск -- чтобы
    // черновой в один проход дал здесь полоску, а не линию без площади.
    const double tolerance = diameter * 0.005;
    const Geo::Polygons free = swept.empty() ? Geo::Polygons{} : Geo::Inflate(swept, 4.0 * tolerance - diameter);
    const Geo::Polylines freeEdges = free.contours();
    auto isFree = [&](QPointF point) { return Geo::encloses(freeEdges, point); };

    // Куда с припуском фреза не вошла, а без него входит: чистовой резал бы там
    // целиком и на всю глубину. Такие места сперва проходятся по-черновому. У
    // стенки до выбранного -- припуск, в прямом углу -- в полтора раза больше.
    const Geo::Polylines tight = free.empty()
        ? contours
        : Geo::clipOpen(Geo::ClipType_::Difference, contours, Geo::Inflate(free, 4.0 * allowance_));
    Geo::Polylines cut;
    for(const Geo::Polyline& path: tight)
        if(path.closed || path.perimeter() > diameter * 0.25) {
            cut.push_back(path);
            passes.push_back({path});
        }

    // Стенка по ту сторону фрезы от свободного места: у попутного хода материал
    // справа.
    const bool freeLeft = !job.convent();

    std::vector<QRectF> boxes;
    boxes.reserve(contours.size());
    for(const Geo::Polyline& contour: contours) {
        const double reach = diameter;
        boxes.push_back(contour.boundingRect().adjusted(-reach, -reach, +reach, +reach));
    }
    auto toWall = [&](QPointF point) {
        double best = std::numeric_limits<double>::max();
        for(auto&& [contour, box]: v::zip(contours, boxes))
            if(box.contains(point)) best = std::min(best, closestPoint(contour, point).distance);
        return best;
    };
    // Дуга подвода (или отвода) в свободном месте и чужих стенок не задевает.
    auto arcFits = [&](const Geo::Vertex& start, const Geo::Vertex& end, bool in) {
        const QPointF outer = in ? QPointF{start} : QPointF{end};
        if(!canLead(outer) || !isFree(outer)) return false;
        const auto arc = Geo::arcOf(start, end, start.bulge);
        if(!arc) return false;
        for(const double t: {0.0, 0.25, 0.5, 0.75}) {
            const double off = arc->radius * (1.0 - std::cos(arc->theta * (1.0 - t)));
            if(toWall(arc->pointAt(in ? t : 1.0 - t)) < off * 0.25) return false;
        }
        return true;
    };
    // Ближайшее свободное место, если до него не дальше, чем до чернового в углу.
    std::vector<QRectF> freeBoxes;
    for(const Geo::Polyline& edge: freeEdges) {
        const double reach = allowance_ * 3.0;
        freeBoxes.push_back(edge.boundingRect().adjusted(-reach, -reach, +reach, +reach));
    }
    auto step = [&](QPointF point) -> std::optional<QPointF> {
        if(isFree(point)) return {};
        ClosestPoint best;
        for(auto&& [edge, box]: v::zip(freeEdges, freeBoxes))
            if(box.contains(point))
                if(const ClosestPoint cp = closestPoint(edge, point); cp.distance < best.distance) best = cp;
        if(best.distance > allowance_ * 3.0 || !canLead(best.point)) return {};
        return best.point;
    };

    // Первыми пробуются места подальше от углов: в углу касательной нет, а на
    // коротком участке подвод не уложится.
    auto lead = [&](const Geo::Polyline& contour) -> Geo::Polyline {
        struct Candidate {
            double at{};
            double room{}; // до ближнего конца участка
            double radius{};
        };
        std::vector<Candidate> candidates;
        double at{};
        for(auto&& [from, to]: Geo::segments(contour)) {
            const double length = Geo::segmentLength(from, to);
            double radius = diameter * 0.5;
            if(const auto arc = Geo::arcOf(from, to, from.bulge); arc && (arc->theta > 0.0) == freeLeft)
                radius = std::min(radius, arc->radius * 0.5);
            for(const double part: {0.5, 0.25, 0.75, 0.125, 0.375, 0.625, 0.875})
                candidates.emplace_back(at + length * part, length * std::min(part, 1.0 - part), radius);
            at += length;
        }
        r::sort(candidates, r::greater{}, &Candidate::room);
        candidates.resize(std::min<std::size_t>(candidates.size(), 64));

        for(const Candidate& candidate: candidates) {
            Geo::LeadPath led = Geo::withLeads(contour, candidate.at, allowance_, candidate.radius, freeLeft);
            if(!led) continue;
            const Geo::Polyline& path = led.path;
            const std::size_t n = path.size();
            if(arcFits(path[0], path[1], true) && arcFits(path[n - 2], path[n - 1], false))
                return std::move(led.path);
        }
        // Дуге места нет -- короткий прямой ход от выбранного к стенке.
        for(const Candidate& candidate: candidates) {
            Geo::Polyline path = Geo::openedAt(contour, candidate.at);
            if(!canLead(path.front())) continue;
            if(const auto from = step(path.front())) {
                path.insert(path.begin(), Geo::Vertex{*from});
                path.emplace_back(*from);
                return path;
            }
        }
        return contour;
    };

    // Контуры друг от друга не зависят, а порядок групп -- порядок обхода.
    Geo::Polylines finish(contours.size());
    Geo::parallelFor(contours.size(), [&](std::size_t i) {
        const Geo::Polyline& contour = contours[i];
        if(contour.closed) {
            finish[i] = lead(contour);
            return;
        }
        // У разомкнутого пути круга нет: заход и выход -- прямо на его концах.
        Geo::Polyline path = contour;
        if(const auto from = step(path.front())) path.insert(path.begin(), Geo::Vertex{*from});
        if(const auto to = step(path.back())) path.emplace_back(*to);
        finish[i] = std::move(path);
    });

    job.setParam(Params::FinishFrom, static_cast<qsizetype>(passes.size()));
    for(const Geo::Polyline& path: finish) passes.push_back({path});
    cut.append_range(std::move(finish));
    return sweptAlong(std::move(cut), diameter, {});
}


} // namespace GCode
