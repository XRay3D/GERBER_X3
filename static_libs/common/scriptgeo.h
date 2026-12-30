/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include "geo/cancel.h"
#include "geo/polygon.h"

#include <QJSEngine>
#include <QJSValue>
#include <QObject>
#include <exception>
#include <map>
#include <variant>

namespace ScriptApi {
struct Kind;
}

// Геометрия в скриптах -- одна на все их виды: генерацию УП, сценарии, вставки и
// фигуры. В движок ставится объект geo и три типа:
//   Region -- область: тела с отверстиями, булевы операции, офсет;
//   Lines  -- линии: замкнутые и открытые пути;
//   Path   -- один путь: { closed, points: [{ x, y, bulge }] }.
//
// Region и Lines -- обёртки: сами данные лежат здесь, в точном виде, и в скрипт
// не копируются, пока он не попросит их сырыми (toArray). Обёртка держит номер.
// Path -- обычный объект JS, его точки правят прямо в скрипте.
//
// Сценарии и вставки добавляют к Region и Lines шаги, которым нужен инструмент
// (gc_steps_js), -- через regionType() и linesType().
class GGCORE_EXPORT ScriptGeo final : public QObject {
    Q_OBJECT

public:
    using Region = Geo::Polygons;
    using Lines = Geo::Polylines;

    // glue -- на сколько могут не сходиться концы контура, собранного из кусков.
    ScriptGeo(QJSEngine& engine, double glue);
    ~ScriptGeo() override;

    QJSValue regionType() const { return regionCtor_; }
    QJSValue linesType() const { return linesCtor_; }

    // --- значения за обёртками ---

    QJSValue wrap(Region value);
    QJSValue wrap(Lines value);
    template <class T>
    T* held(const QJSValue& wrapper) {
        const auto found = values_.find(handle(wrapper));
        return found == values_.end() ? nullptr : std::get_if<T>(&found->second);
    }
    // Фигуру один и тот же движок строит много раз: созданное с отметки больше не
    // нужно. Номера не повторяются, и старая обёртка просто перестаёт быть значением.
    int mark() const { return next_; }
    void rewind(int mark) { values_.erase(values_.lower_bound(mark), values_.end()); }

    // --- сырые данные; негодное -- std::runtime_error ---

    QJSValue toJs(const Geo::Polyline& path);
    QJSValue toArray(const QJSValue& wrapper);
    // Путь -- { closed, points } либо просто список точек; точка -- { x, y, bulge }
    // либо [x, y, bulge]. closed -- для пути, который о себе этого не сказал.
    Geo::Polyline path(const QJSValue& value, bool closed = false) const;
    // Линии, пути, регион (его граница) и массивы всего этого.
    Lines lines(const QJSValue& value);
    // Область из контуров -- тем же путём, что выделенное: склейка и вложенность
    // по чётности. Элемент -- { outer, holes }, путь, линии или регион.
    Region region(const QJSValue& value);

    // Тело вызова из скрипта. Исключению C++ сквозь движок нельзя: отмена
    // запоминается и летит дальше после возврата из скрипта (rethrow), остальное
    // становится ошибкой JS -- со строкой скрипта, и поймать её он вправе.
    template <class F>
    QJSValue guard(F&& body) {
        if(pending_) return {};
        try {
            return body();
        } catch(const Geo::Cancelled&) {
            pending_ = std::current_exception();
            engine_.throwError(QStringLiteral("cancelled"));
        } catch(const std::exception& e) {
            engine_.throwError(QString::fromUtf8(e.what()));
        }
        return {};
    }
    void rethrow() {
        if(pending_) std::rethrow_exception(std::exchange(pending_, {}));
    }

    // Подсказкам редактора: типы Region, Lines, Path, Geo... и объект geo.
    static void describe(ScriptApi::Kind& kind);

    // --- для обёрток на JS ---

    // unite | subtract | intersect | exclude; self -- undefined у функций geo.
    Q_INVOKABLE QJSValue combine(const QString& operation, const QJSValue& self, const QJSValue& operands);
    // Линии, разрезанные областью: что внутри её или снаружи.
    Q_INVOKABLE QJSValue trim(const QJSValue& lines, const QJSValue& operands, bool inside);
    Q_INVOKABLE QJSValue offset(const QJSValue& value, double delta);
    Q_INVOKABLE QJSValue solid(const QJSValue& region);
    Q_INVOKABLE QJSValue removeSmall(const QJSValue& region, double size);
    Q_INVOKABLE QJSValue bodies(const QJSValue& region);
    Q_INVOKABLE QJSValue contours(const QJSValue& region);
    Q_INVOKABLE bool contains(const QJSValue& region, double x, double y);
    Q_INVOKABLE QJSValue raw(const QJSValue& value); // toArray()
    Q_INVOKABLE int count(const QJSValue& value);
    Q_INVOKABLE QJSValue measure(const QJSValue& value);
    Q_INVOKABLE QJSValue reversed(const QJSValue& value);
    Q_INVOKABLE QJSValue flatten(const QJSValue& lines, double tolerance);
    Q_INVOKABLE void append(const QJSValue& to, const QJSValue& from);

    Q_INVOKABLE QJSValue makeRegion(const QJSValue& value);
    Q_INVOKABLE QJSValue makeLines(const QJSValue& value);
    Q_INVOKABLE QJSValue makePath(const QJSValue& points, bool closed);
    Q_INVOKABLE QJSValue circle(double cx, double cy, double diameter);
    Q_INVOKABLE QJSValue rectangle(double cx, double cy, double width, double height, double angle);
    Q_INVOKABLE QJSValue arc(double cx, double cy, double radius, double start, double sweep);
    Q_INVOKABLE double bulge(double x1, double y1, double x2, double y2, double cx, double cy, bool ccw) const;
    Q_INVOKABLE QJSValue arcCenter(const QJSValue& from, const QJSValue& to);

private:
    static int handle(const QJSValue& wrapper);
    Region& regionOf(const QJSValue& wrapper, const char* what);
    void collect(const QJSValue& value, Lines& out, bool area);
    // Каждый операнд -- своя область: в массиве они складываются, а не вычитаются
    // друг из друга, как контуры одного чертежа.
    void operands(const QJSValue& value, std::vector<Region>& out);

    QJSEngine& engine_;
    const double glue_;
    std::map<int, std::variant<Region, Lines>> values_;
    int next_{};
    QJSValue regionCtor_, linesCtor_, pathProto_, pointProto_;
    std::exception_ptr pending_;
};
