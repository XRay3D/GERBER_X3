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

// Расчёт путей -- цепочка шагов (gc_steps.h), а здесь то, чем шаги обмениваются
// и что они знают помимо своих аргументов.
//
// Между шагами ходят ТОЛЬКО значения: замкнутое -- Region, линии -- Lines,
// готовые врезки -- Passes. Шаг получает вход аргументом и отдаёт результат;
// полей, которые один шаг заполнил, а другой молча прочёл, нет. Всё остальное,
// что шагу нужно, -- задание (Job): выделенное, параметры формы, сторона и
// направление, откуда считать ближайшее, прогресс.

#include "ggcore_export.h"

#include "gc_types.h"

#include "geo/polygon.h"
#include "geo/polyline.h"

#include <QPointF>
#include <QString>

#include <stop_token>
#include <string_view>
#include <vector>

namespace GCode {

using Region = Geo::Polygons;               // замкнутое: точный домен, вложенность своя
using Lines = Geo::Polylines;               // петли и открытые линии, дуги -- прогибом
using Passes = std::vector<Geo::Polylines>; // группа -- одна врезка; это и есть Params::toolPathss
using Bodies = std::vector<Geo::Polygon>;   // регион, разобранный на тела с отверстиями

// Инструмент на глубине обработки.
struct Cutter {
    const Tool* tool{};
    double diameter{}; // на этой глубине: у V-фрезы он от неё зависит
    double stepOver{};
    QPointF shift;     // вытянутость пятна лазера; у фрезы ноль

    double radius() const { return diameter * 0.5; }
};

// Что цепочка отдаёт: пути по врезкам и то, что ими заметено.
struct Cut {
    Passes passes;
    Region swept;

    bool empty() const { return passes.empty(); }
};

// Вставки сценария в именованных точках цепочки (см. Steps::tap). Сам движок --
// в gc_steps_js; расчёту без вставок он не нужен, и указателя тогда нет.
class Taps {
public:
    virtual ~Taps() = default;
    virtual void tap(std::string_view point, Region& value) = 0;
    virtual void tap(std::string_view point, Lines& value) = 0;
    virtual void tap(std::string_view point, Passes& value) = 0;
};

class Creator;

class GGCORE_EXPORT Job {
public:
    // Выделенное уже приведено к канону (Geo::normalize): замкнутое собрано в
    // регион, обрывки склеены.
    Job(Creator& shell, Params&& params, Region&& closed, Lines&& open);

    const Region& closed() const { return closed_; }
    const Lines& open() const { return open_; }
    // Мосты профиля, спицы термобарьеров -- что форма передала помимо контуров.
    const std::vector<Lines>& support() const { return params_.supportCurvess; }
    // Медь, которую нельзя задеть. Забирается: в УП ей делать нечего.
    Bodies takeKeepOut() { return std::exchange(params_.keepOut, {}); }
    const QTransform& keepOutTransform() const { return params_.keepOutTransform; }

    // Параметры формы. Шаг может и дописать своё (припуск чистового, с какой
    // группы он начинается): в УП уходят они же.
    const Params& params() const { return params_; }
    void setParam(const QString& key, Variant value) { params_.params[key] = std::move(value); }
    void dropParam(const QString& key) { params_.params.erase(key); }
    bool has(const QString& key) const { return params_.params.contains(key); }
    // Значение параметра; нет ключа -- ноль, ложь.
    Variant value(const QString& key) const {
        const auto it = params_.params.find(key);
        return it == params_.params.end() ? Variant{qsizetype{}} : it->second;
    }

    const std::vector<Tool>& tools() const { return params_.tools; }
    double depth() const { return params_.getDepth(); }
    SideOfMilling side() const { return params_.side(); }
    bool convent() const { return params_.convent(); }
    bool reversedTravel() const { return params_.reversedTravel(); }
    bool mirrored() const { return params_.mirrored(); }

    Cutter cutter(const Tool& tool, double depth) const;
    Cutter cutter(const Tool& tool) const { return cutter(tool, depth()); }
    // Фреза, которой цепочка считает сейчас: та, для которой последним спросили
    // cutter(). Нужна вставкам -- в точке цепочки инструмент не назван.
    const Tool& currentTool() const { return current_ ? *current_ : params_.tools.front(); }

    // Откуда считать «ближайшее»: туда инструмент приходит перед программой.
    QPointF start() const;
    // Клей проекта: ближе этого концы считаются одной точкой.
    double glue() const;

    void setMax(int max) const;
    void setCurrent(int current = 0) const;
    void incCurrent() const;
    void message(const QString& text) const;
    // Отмена прогона: сценарию, который считает сам, а не шагами Geo.
    std::stop_token stopToken() const;

    // Параметры готовой УП: то, что пришло из формы, плюс пути. Во втором виде
    // на месте исходного замкнутого -- выбранная область (карман на сцене).
    Params result(Passes&& passes) const;
    Params result(Passes&& passes, Region&& area) const;
    Params result(Cut&& cut) const { return result(std::move(cut.passes), std::move(cut.swept)); }

    Taps* taps() const { return taps_; }
    void setTaps(Taps* taps) { taps_ = taps; }
    // Точка «source»: выделенное замкнутое до расчёта. Вторая общая точка,
    // «passes» -- готовые врезки, -- стоит в result().
    void tapSource();

private:
    Creator& shell_;
    Params params_;
    Region closed_;
    Lines open_;
    Taps* taps_{};
    mutable const Tool* current_{};
};

} // namespace GCode
