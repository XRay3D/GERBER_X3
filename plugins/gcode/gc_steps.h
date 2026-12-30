/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

// Шаги расчёта путей -- общие для всех обработок.
//
// Шаг -- обычная функция: вход аргументом, результат значением, вход цел
// (const&; по значению берётся то, что шаг переставляет, -- его отдают через
// std::move). Обработка -- короткая цепочка таких шагов, и ничего, кроме них и
// задания (gc_job.h), ей не нужно: тот же набор привязан к сценариям
// (gc_steps_js), и цепочку можно переписать на JS строка в строку.
//
// Запись конвейером: x | f(a, b) -- то же, что f(x, a, b). Своей логики у неё
// нет, это одна обёртка на все шаги (Step ниже).
//
//     const Region pocket = body | offset(cutter, -cutter.diameter);
//     Lines rows = pocket | zigzag(cutter.stepOver, angle);
//     cut.passes.push_back(std::move(rows) | merge(tolerance) | nearest(job.start()));

#include "gc_job.h"

#include "geo/boolean.h"

#include <concepts>
#include <functional>
#include <tuple>
#include <utility>

namespace GCode::Steps {

// Порядок обхода контуров профиля.
enum class Order : int {
    ByDepth,  // по глубине вложенности, внутри уровня -- от ближайшего к ближайшему
    ByBranch, // ветка за веткой: контур и всё, что в нём
};

// Обход детали по внешнему контуру (см. Fn::outline).
struct Outline {
    Lines loops;    // сам обход, материал внутри петель
    Region swept;   // заметённая полоса
    Region keepOut; // куда после него незачем вести центр той же фрезы
};

namespace Fn {

// --- регион -> регион ---------------------------------------------------------

// Где может идти середина инструмента. delta -- ПОЛНАЯ ширина (контур уезжает
// на её половину), знак -- наружу или внутрь. У лазера с вытянутым пятном --
// с учётом его длины и поворота.
GGCORE_EXPORT Region offset(const Region& region, const Cutter& cutter, double delta);
// Штрих вокруг линий: площади у них нет, раздуваются только наружу.
GGCORE_EXPORT Region offset(const Lines& lines, const Cutter& cutter, double delta);
// То же круглым диском, чьим бы пятно ни было.
GGCORE_EXPORT Region offset(const Region& region, double delta);
GGCORE_EXPORT Region offset(const Lines& lines, double delta);

// Силуэт: тела без дырок. Остров в дырке сливается со своим носителем.
GGCORE_EXPORT Region solid(const Region& region);
// Тела региона по одному.
GGCORE_EXPORT Bodies bodies(const Region& region);
// Вырезы: что осталось от габаритной рамки с полем margin после вычитания
// региона. Поле между рамкой и деталью вырезом не считается; frame -- оставить и его.
GGCORE_EXPORT Bodies cutouts(const Region& region, double margin = 1.0, bool frame = false);
// Обратно в регион -- одним слиянием.
GGCORE_EXPORT Region join(const Bodies& bodies);
// Без мелочи, ради которой инструмент не опускают: и площадь меньше круга
// радиусом minFeature, и периметр короче четырёх minFeature.
GGCORE_EXPORT Region removeSmall(Region region, double minFeature);

// Что выбирает карман: изнутри -- сами тела, снаружи -- всё, что ими не занято:
// поле до рамки с отступом в диаметр widest (самой широкой фрезы), а у
// единственного тела -- только его дырки.
GGCORE_EXPORT Bodies pocketBodies(const Region& region, SideOfMilling side, const Cutter& widest);
// Область для середины фрезы: тела, врезанные на радиус, минус forbidden, без
// мелочи (minFeature == 0 -- не отсеивать).
GGCORE_EXPORT Region fillArea(const Bodies& bodies, const Cutter& cutter, const Region& forbidden = {}, double minFeature = 0.0);
// Обход детали снаружи ровно на радиус от её силуэта.
GGCORE_EXPORT Outline outline(const Region& region, const Cutter& cutter);
// Булевы над регионами: объединение, разность, пересечение.
GGCORE_EXPORT Region unite(Region region, const Region& other);
GGCORE_EXPORT Region subtract(Region region, const Region& other);
GGCORE_EXPORT Region intersect(Region region, const Region& other);

// --- регион -> линии ----------------------------------------------------------

GGCORE_EXPORT Lines contours(const Region& region);
// Концентрические петли: петля i -- офсет region на base + 2*step*i. Шаг внутрь
// (step < 0) кончается сам, наружу -- только по limit.
GGCORE_EXPORT Lines loops(const Region& region, double step, int limit = 0, double base = 0.0);
// Витки внутрь тела от его стенки, первый -- на радиус от неё.
GGCORE_EXPORT Lines innerLoops(const Geo::Polygon& body, const Cutter& cutter, int limit = 0);
// Змейка с шагом step под углом angle (по часовой), с проходом вдоль стенок.
GGCORE_EXPORT Lines zigzag(const Region& region, double step, double angle = 0.0);

// --- линии -> линии -----------------------------------------------------------

// Линии, разрезанные регионом: Difference -- что вне его, Intersection -- внутри.
GGCORE_EXPORT Lines clip(const Lines& lines, const Region& region, Geo::ClipType_ type = Geo::ClipType_::Difference);
// Порядок обхода контуров профиля -- изнутри наружу -- и направление по
// стороне и ходу задания. Контуры на выходе замкнуты.
GGCORE_EXPORT Lines order(Lines contours, const Job& job, Order mode = Order::ByDepth);
// От ближайшего к ближайшему, начиная от from.
GGCORE_EXPORT Lines nearest(Lines lines, QPointF from);
GGCORE_EXPORT Passes nearest(Passes passes, QPointF from);
// Склейка линий, чьи концы не дальше glue; loops -- замыкать сошедшиеся.
GGCORE_EXPORT Lines merge(Lines lines, double glue, bool loops = false);
// Разворот всех линий (on == false -- как есть).
GGCORE_EXPORT Lines reversed(Lines lines, bool on = true);
// Открытые линии короче на радиус с каждого конца; что короче диаметра -- прочь.
GGCORE_EXPORT Lines trimEnds(Lines lines, const Cutter& cutter);
// «Собачьи кости» во внутренних прямых углах: нырок по биссектрисе.
GGCORE_EXPORT Lines dogBones(Lines lines, const Cutter& cutter, bool convent);
GGCORE_EXPORT Lines dogBones(Lines lines, const Cutter& cutter, const Job& job); // по ходу задания
// Без линий короче двух вершин.
GGCORE_EXPORT Lines solidLines(Lines lines);

// --- линии -> проходы ---------------------------------------------------------

// Замкнутые петли по врезкам: вложенные, отстоящие не дальше диаметра, идут
// одной цепочкой изнутри наружу; направление -- по ходу задания.
GGCORE_EXPORT Passes stack(Lines loops, const Cutter& cutter, const Job& job);
// Каждая линия -- своя врезка.
GGCORE_EXPORT Passes each(Lines lines);
// Полоса, снятая вдоль линий: замкнутая петля -- как путь, середина остаётся.
GGCORE_EXPORT Region swept(Lines lines, const Cutter& cutter);

// --- вставки ------------------------------------------------------------------

// Именованная точка цепочки: если сценарий вставок задания объявил функцию
// с этим именем, значение проходит через неё. Иначе -- как есть.
GGCORE_EXPORT Region tap(Region value, const Job& job, std::string_view point);
GGCORE_EXPORT Lines tap(Lines value, const Job& job, std::string_view point);
GGCORE_EXPORT Passes tap(Passes value, const Job& job, std::string_view point);

} // namespace Fn

// Аргументы шага без первого; первый приходит слева от «|».
template <class F, class... Args>
struct Closure {
    F fn;
    std::tuple<Args...> args;

    template <class X>
    friend decltype(auto) operator|(X&& x, Closure&& self) {
        return std::apply(
            [&](auto&&... arg) -> decltype(auto) { return self.fn(std::forward<X>(x), std::forward<decltype(arg)>(arg)...); },
            std::move(self.args));
    }
};

// Шаг в обоих видах: f(x, a, b) зовёт функцию, f(a, b) -- ждёт x слева.
template <class F>
struct Step {
    F fn;

    template <class... Args>
    constexpr decltype(auto) operator()(Args&&... args) const {
        if constexpr(std::invocable<const F&, Args...>)
            return fn(std::forward<Args>(args)...);
        else
            return Closure<F, Args...>{fn, {std::forward<Args>(args)...}};
    }
};

#define GC_STEP(name)                                                                                \
    inline constexpr Step name {                                                                     \
        [](auto&&... arg) -> decltype(Fn::name(std::forward<decltype(arg)>(arg)...)) {               \
            return Fn::name(std::forward<decltype(arg)>(arg)...);                                    \
        }                                                                                            \
    }

GC_STEP(offset);
GC_STEP(solid);
GC_STEP(bodies);
GC_STEP(cutouts);
GC_STEP(join);
GC_STEP(removeSmall);
GC_STEP(pocketBodies);
GC_STEP(fillArea);
GC_STEP(outline);
GC_STEP(unite);
GC_STEP(subtract);
GC_STEP(intersect);
GC_STEP(contours);
GC_STEP(loops);
GC_STEP(innerLoops);
GC_STEP(zigzag);
GC_STEP(clip);
GC_STEP(order);
GC_STEP(nearest);
GC_STEP(merge);
GC_STEP(reversed);
GC_STEP(trimEnds);
GC_STEP(dogBones);
GC_STEP(solidLines);
GC_STEP(stack);
GC_STEP(each);
GC_STEP(swept);
GC_STEP(tap);

#undef GC_STEP

} // namespace GCode::Steps

namespace GCode {

// Чистовой проход по стенкам, общий для всех обработок. Порядок в цепочке:
//   1. take  -- нужен ли он вообще, и какой припуск;
//   2. leave -- отодвинуть стенки: черновые шаги считают как обычно и сами
//      оставляют припуск (профилю незачем, он идёт одной линией и отступает сам);
//   3. apply -- когда черновое готово.
struct GGCORE_EXPORT Finish {
    double allowance{}; // припуск; ноль -- чистового нет
    double diameter{};  // фреза чистового
    Region walls;       // стенки до leave

    explicit operator bool() const { return allowance > 0.0; }

    // tool -- та фреза, что пойдёт чистовой. Припуск уходит в параметры УП.
    static Finish take(Job& job, const Tool& tool, double depth);
    // Запоминает стенки и возвращает их отодвинутыми на припуск.
    Region leave(const Job& job, const Region& source);
    // Обход исходных стенок серединой фрезы, в направлении, которое просит задание.
    Lines wallContours(const Job& job) const;
    // Дописывает в passes черновой там, куда с припуском фреза не вошла, и
    // чистовой с подводами. contours -- куда ведёт чистовой, обход уже нужный;
    // swept -- что к этому времени выбрано; canLead -- можно ли здесь подвести
    // фрезу (над мостиком нельзя). Возвращает заметённое этими путями.
    Region apply(Job& job, Passes& passes, Lines contours, const Region& swept,
        const std::function<bool(QPointF)>& canLead = {}) const;
};

} // namespace GCode
