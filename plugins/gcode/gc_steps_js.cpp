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
#include "gc_steps_js.h"
#include "jsdebugger.h"
#include "gc_steps_js_p.h"

#include "gc_steps.h"
#include "paths.h"

#include "geo/boolean.h"
#include "geo/cancel.h"
#include "geo/util.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJSValueIterator>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <limits>
#include <meta>
#include <mutex>
#include <optional>
#include <ranges>
#include <set>
#include <stop_token>
#include <thread>
#include <variant>

namespace GCode {

namespace {

// Обёртки значений, tp и всё, что удобнее сказать на самом JS. Методы-шаги
// сюда не вписаны: их имена отдаёт api.names() по объявлениям Steps::Fn.
constexpr auto prelude = uR"js((function (api) {
    "use strict";
    var slice = Array.prototype.slice;

    function Region(h) { this.h = h; }
    function Lines(h) { this.h = h; }
    function Path() { }

    api.names("region").forEach(function (name) {
        Region.prototype[name] = function () { return api.call(name, this, slice.call(arguments)); };
    });
    api.names("lines").forEach(function (name) {
        Lines.prototype[name] = function () { return api.call(name, this, slice.call(arguments)); };
    });

    var tp = { strategy: "", view: "" };
    function refresh() {
        var context = api.context();
        for (var key in context) tp[key] = context[key];
        // Профиль инструмента: диаметр на высоте от кончика (конус гравёра).
        tp.tool.diameterAt = function (depth) { return api.toolDiameter(depth); };
    }
    refresh();

    // Любой шаг и свободной функцией: tp.join([a, b]), tp.offset(region, d).
    api.names("free").forEach(function (name) {
        tp[name] = function (first) { return api.call(name, first, slice.call(arguments, 1)); };
    });

    tp.source = function () { return api.source(); };
    tp.open = function () { return api.open(); };
    tp.lines = function (data) { return data instanceof Lines ? data : api.lines(data === undefined ? [] : data); };
    tp.region = function (data) { return data instanceof Region ? data : api.region(data === undefined ? [] : data); };
    tp.cut = function (lines, depth) { api.cut(tp.lines(lines), depth); };
    tp.cutEach = function (lines, depth) { api.cutEach(tp.lines(lines), depth); };
    tp.finish = function (lines) { api.finish(tp.lines(lines)); };
    tp.passes = function () { return api.passes(); };
    tp.setPasses = function (groups, depths) { api.setPasses(groups.map(tp.lines), depths); };
    tp.area = function (region) { api.area(tp.region(region)); };
    tp.error = function (text) { throw new Error(String(text)); };
    tp.message = function (text) { api.message(String(text)); };
    tp.progress = function (value, max) { api.progress(value, max); };

    // Дуги, как в программных фигурах.
    tp.deg2rad = function (deg) { return deg * Math.PI / 180; };
    tp.rad2deg = function (rad) { return rad * 180 / Math.PI; };
    tp.polar = function (radius, deg) {
        return { x: radius * Math.cos(tp.deg2rad(deg)), y: radius * Math.sin(tp.deg2rad(deg)) };
    };
    // Прогиб дуги из (x1, y1) в (x2, y2) вокруг центра; ccw -- против часовой.
    tp.bulge = function (x1, y1, x2, y2, cx, cy, ccw) {
        var sweep = Math.atan2(y2 - cy, x2 - cx) - Math.atan2(y1 - cy, x1 - cx);
        if (ccw === undefined || ccw) { while (sweep <= 0) sweep += 2 * Math.PI; }
        else { while (sweep >= 0) sweep -= 2 * Math.PI; }
        return Math.tan(sweep / 4);
    };

    // Синонимы.
    Region.prototype.union = Region.prototype.unite;
    Lines.prototype.reverse = Lines.prototype.reversed;
    // Развернуть под направление задания: попутно или встречно.
    Lines.prototype.direction = function () { return this.reversed(tp.convent); };

    // Сырые данные: путь -- { closed, points: [{ x, y, bulge }] }.
    Region.prototype.toArray = Lines.prototype.toArray = function () { return api.toArray(this); };
    Lines.prototype.flatten = function (tolerance) { return api.flatten(this, tolerance === undefined ? 0.005 : tolerance); };
    Lines.prototype.add = function (other) { api.append(this, tp.lines(other)); return this; };
    Lines.prototype.forEach = function (fn) { this.toArray().forEach(fn); return this; };
    // Путь -> путь, список путей или null (выбросить).
    Lines.prototype.map = function (fn) {
        var out = [];
        this.toArray().forEach(function (path, index) {
            var result = fn(path, index);
            if (result === null || result === undefined) return;
            if (Array.isArray(result)) out.push.apply(out, result);
            else out.push(result);
        });
        return api.lines(out);
    };
    Lines.prototype.filter = function (fn) { return api.lines(this.toArray().filter(fn)); };
    Lines.prototype.sortBy = function (fn) {
        var keyed = this.toArray().map(function (path, index) { return { key: fn(path, index), path: path, index: index }; });
        keyed.sort(function (a, b) { return a.key < b.key ? -1 : a.key > b.key ? 1 : a.index - b.index; });
        return api.lines(keyed.map(function (item) { return item.path; }));
    };

    function measured(proto, names) {
        names.forEach(function (name) {
            Object.defineProperty(proto, name, { get: function () { return api.measure(this)[name]; } });
        });
    }
    measured(Path.prototype, ["length", "area", "bounds"]);
    measured(Lines.prototype, ["length", "bounds"]);
    measured(Region.prototype, ["area", "bounds"]);
    [Region, Lines].forEach(function (Type) {
        Object.defineProperty(Type.prototype, "count", { get: function () { return api.count(this); } });
        Object.defineProperty(Type.prototype, "empty", { get: function () { return api.count(this) === 0; } });
    });

    return { Region: Region, Lines: Lines, Path: Path, tp: tp, refresh: refresh };
}))js";

const QString kBulge = u"bulge"_s, kClosed = u"closed"_s, kH = u"h"_s, kHoles = u"holes"_s,
              kLength = u"length"_s, kOuter = u"outer"_s, kPoints = u"points"_s, kWidth = u"width"_s,
              kX = u"x"_s, kY = u"y"_s;

[[noreturn]] void fail(const QString& text) { throw std::runtime_error{text.toStdString()}; }

// Строка -- самого сценария: ошибка шага рождается внутри обёртки (prelude), и
// её собственный номер строки пользователю ничего не говорит.
QString errorText(const QJSValue& error, const QString& file) {
    int line = error.property(u"lineNumber"_s).toInt();
    for(const QString& frame: error.property(u"stack"_s).toString().split(u'\n')) { // имя@файл:строка
        const qsizetype at = frame.lastIndexOf(u'@'), colon = frame.lastIndexOf(u':');
        if(at < 0 || colon < at || frame.sliced(at + 1, colon - at - 1) == u"prelude") continue;
        line = frame.sliced(colon + 1).toInt();
        break;
    }
    return file + (line > 0 ? u':' + QString::number(line) : QString{}) + u": "_s + error.toString();
}

QString read(const QString& path) {
    QFile file{path};
    if(!file.open(QIODevice::ReadOnly | QIODevice::Text))
        fail(QFileInfo{path}.fileName() + u": "_s + file.errorString());
    return QString::fromUtf8(file.readAll());
}

// Перечисление по имени, как оно объявлено: "outer", "byBranch", "Intersection".
template <class E>
    requires std::is_enum_v<E>
E enumFromJs(const QJSValue& value, const QString& what) {
    if(value.isNumber()) return E(value.toInt());
    const QString text = value.toString();
    QStringList names;
    template for(constexpr auto e: std::define_static_array(std::meta::enumerators_of(^^E))) {
        const QLatin1StringView name{std::meta::identifier_of(e)};
        if(!text.compare(name, Qt::CaseInsensitive)) return [:e:];
        names << QString{name}.replace(0, 1, QChar{name[0]}.toLower());
    }
    fail(what + u": \""_s + text + u"\" is not one of "_s + names.join(u", "_s));
}

template <class E>
    requires std::is_enum_v<E>
QString enumToJs(E value) {
    template for(constexpr auto e: std::define_static_array(std::meta::enumerators_of(^^E)))
        if(value == [:e:]) {
            const QLatin1StringView name{std::meta::identifier_of(e)};
            return QString{name}.replace(0, 1, QChar{name[0]}.toLower());
        }
    return QString::number(int(value));
}

// Дуги хордами: стрела не больше tolerance.
Geo::Polyline flattened(const Geo::Polyline& path, double tolerance) {
    Geo::Polyline out;
    out.closed = path.closed;
    out.width = path.width;
    const std::size_t count = path.size();
    for(std::size_t i{}; i < count; ++i) {
        const Geo::Vertex& from = path[i];
        out.emplace_back(QPointF{from});
        if(!from.isArc() || (i + 1 == count && !path.closed)) continue;
        const auto arc = Geo::arcOf(from, path[(i + 1) % count], from.bulge);
        if(!arc) continue;
        const double step = 2.0 * std::acos(std::clamp(1.0 - tolerance / arc->radius, -1.0, 1.0));
        const int pieces = step > 0.0 ? std::max(1, int(std::ceil(std::abs(arc->theta) / step))) : 1;
        for(int k{1}; k < pieces; ++k) out.emplace_back(arc->pointAt(double(k) / pieces));
    }
    return out;
}

// Сценарий, который не отдаёт управление: формы читают описание в GUI-потоке.
class Watchdog final {
    static constexpr std::chrono::seconds limit{3};

    QJSEngine& engine_;
    std::atomic_bool expired_{};
    std::jthread thread_; // последним: стартует, когда остальное готово

public:
    explicit Watchdog(QJSEngine& engine)
        : engine_{engine}
        , thread_{[this](std::stop_token stop) {
            std::mutex mutex;
            std::unique_lock lock{mutex};
            do { // под отладчиком время не считается
                if(std::condition_variable_any{}.wait_for(lock, stop, limit, [&stop] { return stop.stop_requested(); }))
                    return;
            } while(JsDebugger::enabled());
            expired_ = true;
            engine_.setInterrupted(true);
        }} { }
    ~Watchdog() {
        thread_.request_stop();
        thread_.join();
    }

    bool expired() const { return expired_; }
};

} // namespace

// Движок сценария на один прогон.
class StepsEngine {
    std::deque<std::variant<Region, Lines>> values_; // за обёртками JS: wrapper.h -- место здесь
    std::optional<std::stop_callback<std::function<void()>>> stop_;

public:
    Job& job;
    Cutter cutter;
    QString file; // имя сценария -- для сообщений
    QJSEngine engine;
    StepsApi api{*this};
    QJSValue regionCtor, linesCtor, pathProto, tp, refresh;
    std::exception_ptr pending; // отмена, пойманная внутри вызова из сценария
    Cut cut;
    // Своя глубина врезок: по одной на cut.passes, NaN -- глубина из формы.
    std::vector<double> depths;
    bool ownDepths{};
    // Чистовой: припуск из формы и пути, которые отдал сценарий (tp.finish).
    Finish finish;
    Lines finishing;

    // Глубина врезки из сценария: положительная, от поверхности вниз.
    double groupDepth(const QJSValue& depth, QStringView what) {
        if(depth.isUndefined() || depth.isNull()) return std::numeric_limits<double>::quiet_NaN();
        const double value = depth.toNumber();
        if(!depth.isNumber() || !std::isfinite(value) || value <= 0.0)
            fail(file + u": "_s + what + u": the depth is a positive number of millimetres, got "_s + depth.toString());
        ownDepths = true;
        return value;
    }

    StepsEngine(Job& job, const QString& path)
        : job{job}
        , cutter{job.cutter(job.currentTool())}
        , file{QFileInfo{path}.fileName()} {
        engine.installExtensions(QJSEngine::ConsoleExtension);
        QJSEngine::setObjectOwnership(&api, QJSEngine::CppOwnership);

        QJSValue made = engine.evaluate(QString{prelude}, u"prelude"_s);
        if(made.isError()) fail(errorText(made, u"prelude"_s));
        made = made.call({engine.newQObject(&api)});
        if(made.isError()) fail(errorText(made, u"prelude"_s));
        regionCtor = made.property(u"Region"_s);
        linesCtor = made.property(u"Lines"_s);
        pathProto = made.property(u"Path"_s).property(u"prototype"_s);
        tp = made.property(u"tp"_s);
        refresh = made.property(u"refresh"_s);

        // prelude уже выполнен: отлаживают сценарий, а не его.
        JsDebugger::attach(engine);

        // С этого места сценарий может крутиться сам -- «Отмена» должна его достать.
        stop_.emplace(job.stopToken(), [this] { engine.setInterrupted(true); });

        const QJSValue loaded = engine.evaluate(read(path), path);
        check(loaded);
    }

    ~StepsEngine() { stop_.reset(); }

    void setTool(const Tool& tool) {
        if(cutter.tool == &tool) return;
        cutter = job.cutter(tool);
        check(refresh.call());
    }

    // --- значения за обёртками ---

    QJSValue wrap(Region value) {
        values_.emplace_back(std::move(value));
        return regionCtor.callAsConstructor({int(values_.size() - 1)});
    }
    QJSValue wrap(Lines value) {
        values_.emplace_back(std::move(value));
        return linesCtor.callAsConstructor({int(values_.size() - 1)});
    }

    template <class T>
    T* held(const QJSValue& wrapper) {
        if(!wrapper.isObject()) return nullptr;
        const QJSValue h = wrapper.property(kH);
        if(!h.isNumber()) return nullptr;
        const int index = h.toInt();
        if(index < 0 || index >= int(values_.size())) return nullptr;
        return std::get_if<T>(&values_[index]);
    }

    // --- сырые данные ---

    QJSValue pathToJs(const Geo::Polyline& path) {
        QJSValue points = engine.newArray(uint(path.size()));
        for(quint32 i{}; const Geo::Vertex& vertex: path) {
            QJSValue point = engine.newObject();
            point.setProperty(kX, vertex.x());
            point.setProperty(kY, vertex.y());
            point.setProperty(kBulge, vertex.bulge);
            points.setProperty(i++, point);
        }
        QJSValue out = engine.newObject();
        out.setPrototype(pathProto);
        out.setProperty(kClosed, path.closed);
        out.setProperty(kPoints, points);
        if(path.width != 0.0) out.setProperty(kWidth, path.width);
        return out;
    }

    // Путь -- { closed, points } либо просто список точек; точка -- { x, y, bulge }
    // либо [x, y, bulge].
    Geo::Polyline pathFromJs(const QJSValue& value) {
        const QJSValue points = value.isArray() ? value : value.property(kPoints);
        if(!points.isArray()) fail(u"a path is { closed, points: [{ x, y, bulge }] }"_s);
        Geo::Polyline path;
        const quint32 count = points.property(kLength).toUInt();
        path.reserve(count);
        for(quint32 i{}; i < count; ++i) {
            const QJSValue point = points.property(i);
            const bool list = point.isArray();
            const double x = (list ? point.property(0) : point.property(kX)).toNumber();
            const double y = (list ? point.property(1) : point.property(kY)).toNumber();
            const QJSValue b = list ? point.property(2) : point.property(kBulge);
            const double bulge = b.isUndefined() ? 0.0 : b.toNumber();
            if(!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(bulge))
                fail(u"point %1 of a path is not a finite { x, y, bulge }"_s.arg(i));
            path.emplace_back(x, y, bulge);
        }
        if(!value.isArray()) {
            path.closed = value.property(kClosed).toBool();
            if(const QJSValue width = value.property(kWidth); width.isNumber()) path.width = width.toNumber();
        }
        return path;
    }

    QJSValue toArray(const QJSValue& wrapper) {
        if(const Lines* lines = held<Lines>(wrapper)) {
            QJSValue out = engine.newArray(uint(lines->size()));
            for(quint32 i{}; const Geo::Polyline& path: *lines) out.setProperty(i++, pathToJs(path));
            return out;
        }
        if(const Region* region = held<Region>(wrapper)) {
            QJSValue out = engine.newArray(uint(region->size()));
            for(quint32 i{}; const Geo::Polygon& body: *region) {
                QJSValue holes = engine.newArray(uint(body.holes().size()));
                for(quint32 k{}; const Geo::Polyline& hole: body.holes()) holes.setProperty(k++, pathToJs(hole));
                QJSValue item = engine.newObject();
                item.setProperty(kOuter, pathToJs(body.outer()));
                item.setProperty(kHoles, holes);
                out.setProperty(i++, item);
            }
            return out;
        }
        fail(u"toArray: not a region and not lines"_s);
    }

    // Линии из массива путей; вложенные Lines и массивы разворачиваются.
    void collect(const QJSValue& data, Lines& out) {
        if(const Lines* lines = held<Lines>(data)) {
            out.append_range(*lines);
        } else if(data.isArray() && !data.property(0).isNumber() && !data.property(0).isArray() && !data.property(0).hasProperty(kX)) {
            const quint32 count = data.property(kLength).toUInt();
            for(quint32 i{}; i < count; ++i)
                if(const QJSValue item = data.property(i); !item.isNull() && !item.isUndefined()) collect(item, out);
        } else if(Geo::Polyline path = pathFromJs(data); path.size() >= 2) {
            out.push_back(std::move(path));
        }
    }

    Lines linesFromJs(const QJSValue& data) {
        Lines out;
        collect(data, out);
        return out;
    }

    // Регион из сырых контуров -- тем же путём, что выделенное: склейка и
    // вложенность по чётности. Элемент -- { outer, holes }, путь или регион.
    Region regionFromJs(const QJSValue& data) {
        if(const Region* region = held<Region>(data)) return *region;
        Region whole;
        Lines contours;
        const quint32 count = data.isArray() ? data.property(kLength).toUInt() : 0;
        for(quint32 i{}; i < count; ++i) {
            const QJSValue item = data.property(i);
            if(const Region* region = held<Region>(item)) {
                whole |= *region;
            } else if(item.hasProperty(kOuter)) {
                collect(item.property(kOuter), contours);
                collect(item.property(kHoles), contours);
            } else if(!item.isNull() && !item.isUndefined()) {
                collect(item, contours);
            }
        }
        if(contours.empty()) return whole;
        for(Geo::Polyline& contour: contours) contour.closed = true;
        Region made = Geo::normalize(std::move(contours), job.glue()).region;
        return whole.empty() ? made : std::move(whole |= made);
    }

    // --- вызовы ---

    // Тело вызова из сценария. Исключению C++ сквозь движок нельзя: отмена
    // запоминается и летит дальше после возврата из сценария, остальное
    // становится ошибкой JS -- со строкой сценария, и поймать её он вправе.
    template <class F>
    QJSValue guard(F&& body) {
        if(pending) return {};
        try {
            return body();
        } catch(const Geo::Cancelled&) {
            pending = std::current_exception();
            engine.throwError(u"cancelled"_s);
        } catch(const std::exception& e) {
            engine.throwError(QString::fromUtf8(e.what()));
        }
        return {};
    }

    // Что сценарий вернул -- либо почему не вернул.
    QJSValue check(const QJSValue& result) {
        if(pending) std::rethrow_exception(std::exchange(pending, {}));
        if(engine.isInterrupted()) {
            Geo::checkCancelled();
            if(JsDebugger::stopped(engine)) throw Geo::Cancelled{};
            fail(file + u": interrupted"_s);
        }
        if(result.isError()) fail(errorText(result, file));
        return result;
    }

    QJSValue invoke(const QJSValue& function, const QJSValueList& args) { return check(function.call(args)); }

    // Значения параметров сценария: объявленные им умолчания плюс заданное.
    QJSValue params(const QVariantMap& values) {
        const auto options = readOptions(engine.globalObject().property(u"options"_s), file);
        return engine.toScriptValue(optionValues(options, values));
    }
};

namespace {

using std::meta::info;

constexpr auto unchecked = std::meta::access_context::unchecked();

// Шаги -- функции Steps::Fn. Точки вставок шагом сценария не бывают.
consteval auto stepList() {
    std::vector<info> out;
    for(info member: members_of(^^Steps::Fn, unchecked))
        if(is_function(member) && has_identifier(member) && identifier_of(member) != "tap") out.push_back(member);
    return std::define_static_array(out);
}

template <info F, std::size_t I>
using Param = std::remove_cvref_t<typename [:type_of(parameters_of(F)[I]):]>;

// Инструмент и задание сценарий не пишет: их подставляет привязка.
consteval bool isContext(info parameter) {
    const info type = remove_cvref(type_of(parameter));
    return is_same_type(type, ^^Cutter) || is_same_type(type, ^^Job);
}

consteval std::size_t required(info function) {
    std::size_t count{};
    for(info parameter: parameters_of(function))
        if(!has_default_argument(parameter)) ++count;
    return count;
}

// Сколько аргументов сценария уходит на параметры [1, upTo).
consteval std::size_t jsArgs(info function, std::size_t upTo) {
    std::size_t count{};
    for(std::size_t i{1}; i < upTo; ++i)
        if(!isContext(parameters_of(function)[i])) ++count;
    return count;
}

template <info F>
QString stepName() {
    static constexpr const char* name = std::define_static_string(identifier_of(F));
    return QString::fromLatin1(name);
}

template <class T>
QJSValue toJs(StepsEngine& run, T&& value) {
    using V = std::remove_cvref_t<T>;
    if constexpr(std::same_as<V, Region> || std::same_as<V, Lines>) {
        return run.wrap(std::forward<T>(value));
    } else if constexpr(std::same_as<V, Passes>) {
        QJSValue out = run.engine.newArray(uint(value.size()));
        for(quint32 i{}; auto&& group: value) out.setProperty(i++, run.wrap(std::forward_like<T>(group)));
        return out;
    } else if constexpr(std::same_as<V, Bodies>) {
        QJSValue out = run.engine.newArray(uint(value.size()));
        for(quint32 i{}; const Geo::Polygon& body: value) out.setProperty(i++, run.wrap(Region{body}));
        return out;
    } else if constexpr(std::same_as<V, bool>) {
        return QJSValue{value};
    } else if constexpr(std::is_arithmetic_v<V>) {
        return QJSValue{double(value)};
    } else if constexpr(std::is_enum_v<V>) {
        return QJSValue{enumToJs(value)};
    } else if constexpr(std::same_as<V, QPointF>) {
        QJSValue out = run.engine.newObject();
        out.setProperty(kX, value.x());
        out.setProperty(kY, value.y());
        return out;
    } else {
        // Составной результат шага (Outline) -- объектом с теми же полями.
        static_assert(std::is_aggregate_v<V>, "результату шага нет перевода в JS");
        QJSValue out = run.engine.newObject();
        template for(constexpr info member: std::define_static_array(nonstatic_data_members_of(^^V, unchecked)))
            out.setProperty(QString{QLatin1StringView{identifier_of(member)}}, toJs(run, std::forward_like<T>(value.[:member:])));
        return out;
    }
}

// Годится ли значение сценария первым аргументом шага: по нему выбирается
// перегрузка (offset региона или линий).
template <class T>
bool accepts(StepsEngine& run, const QJSValue& value) {
    auto listOf = [&]<class Item>() {
        if(!value.isArray()) return false;
        const quint32 count = value.property(kLength).toUInt();
        for(quint32 i{}; i < count; ++i)
            if(!run.held<Item>(value.property(i))) return false;
        return true;
    };
    if constexpr(std::same_as<T, Region> || std::same_as<T, Geo::Polygon>)
        return run.held<Region>(value);
    else if constexpr(std::same_as<T, Bodies>)
        return run.held<Region>(value) || (listOf.template operator()<Region>() && value.property(kLength).toUInt() > 0);
    else if constexpr(std::same_as<T, Lines>)
        return run.held<Lines>(value);
    else if constexpr(std::same_as<T, Passes>)
        return listOf.template operator()<Lines>();
    else
        return false;
}

template <class T>
T fromJs(StepsEngine& run, const QJSValue& value, const QString& what) {
    if constexpr(std::same_as<T, bool>) {
        return value.toBool();
    } else if constexpr(std::is_arithmetic_v<T>) {
        if(!value.isNumber() || !std::isfinite(value.toNumber())) fail(what + u" must be a number"_s);
        return T(value.toNumber());
    } else if constexpr(std::is_enum_v<T>) {
        return enumFromJs<T>(value, what);
    } else if constexpr(std::same_as<T, QPointF>) {
        const bool list = value.isArray();
        const QJSValue x = list ? value.property(0) : value.property(kX), y = list ? value.property(1) : value.property(kY);
        if(!x.isNumber() || !y.isNumber()) fail(what + u" must be a point { x, y }"_s);
        return QPointF{x.toNumber(), y.toNumber()};
    } else if constexpr(std::same_as<T, Region>) {
        if(const Region* region = run.held<Region>(value)) return *region;
        if(value.isArray()) return run.regionFromJs(value);
        fail(what + u" must be a region"_s);
    } else if constexpr(std::same_as<T, Lines>) {
        if(const Lines* lines = run.held<Lines>(value)) return *lines;
        if(value.isArray()) return run.linesFromJs(value);
        fail(what + u" must be lines"_s);
    } else if constexpr(std::same_as<T, Bodies>) {
        if(const Region* region = run.held<Region>(value)) return region->all();
        if(!accepts<Bodies>(run, value) && !(value.isArray() && !value.property(kLength).toUInt())) fail(what + u" must be a region or a list of regions"_s);
        Bodies bodies;
        for(quint32 i{}, count = value.property(kLength).toUInt(); i < count; ++i)
            bodies.append_range(run.held<Region>(value.property(i))->all());
        return bodies;
    } else if constexpr(std::same_as<T, Passes>) {
        if(!value.isArray()) fail(what + u" must be a list of lines"_s);
        Passes passes;
        for(quint32 i{}, count = value.property(kLength).toUInt(); i < count; ++i)
            passes.push_back(fromJs<Lines>(run, value.property(i), what));
        return passes;
    } else {
        static_assert(false, "параметру шага нет перевода из JS");
    }
}

// Аргумент N шага: инструмент и задание -- из прогона, прочее -- из сценария.
template <info F, std::size_t N>
decltype(auto) argument(StepsEngine& run, const QJSValueList& args) {
    using T = Param<F, N>;
    if constexpr(std::same_as<T, Cutter>) {
        return (std::as_const(run.cutter));
    } else if constexpr(std::same_as<T, Job>) {
        return (std::as_const(run.job));
    } else {
        constexpr std::size_t at = jsArgs(F, N);
        return fromJs<T>(run, args[at], u"%1: argument %2"_s.arg(stepName<F>()).arg(at + 1));
    }
}

// Вызов с первыми K параметрами; остальные -- умолчания самого шага.
template <info F, std::size_t K>
QJSValue callStep(StepsEngine& run, const QJSValue& self, const QJSValueList& args) {
    return [&]<std::size_t... I>(std::index_sequence<I...>) -> QJSValue {
        using Self = Param<F, 0>;
        if constexpr(std::same_as<Self, Geo::Polygon>) {
            // Шаг над одним телом -- по всем телам региона.
            Lines out;
            for(const Geo::Polygon& body: *run.held<Region>(self))
                out.append_range([:F:](body, argument<F, I + 1>(run, args)...));
            return toJs(run, std::move(out));
        } else {
            return toJs(run, [:F:](fromJs<Self>(run, self, stepName<F>()), argument<F, I + 1>(run, args)...));
        }
    }(std::make_index_sequence<K - 1>{});
}

template <info F>
std::optional<QJSValue> tryStep(StepsEngine& run, const QJSValue& self, const QJSValueList& args) {
    if(!accepts<Param<F, 0>>(run, self)) return {};
    constexpr std::size_t total = parameters_of(F).size();
    // Сначала с наибольшим числом явных параметров.
    template for(constexpr std::size_t back: std::define_static_array(std::views::iota(std::size_t{}, total - required(F) + 1))) {
        constexpr std::size_t count = total - back;
        if(std::size_t(args.size()) == jsArgs(F, count)) return callStep<F, count>(run, self, args);
    }
    return {};
}

} // namespace

QJSValue StepsApi::call(const QString& step, const QJSValue& self, const QJSValue& argv) {
    return run_.guard([&]() -> QJSValue {
        QJSValueList args;
        for(quint32 i{}, count = argv.property(kLength).toUInt(); i < count; ++i) args << argv.property(i);
        bool known{};
        template for(constexpr info function: stepList()) {
            if(step == QLatin1StringView{identifier_of(function)}) {
                known = true;
                if(auto result = tryStep<function>(run_, self, args)) return *result;
            }
        }
        fail(known ? QString{step + u": wrong arguments"_s} : QString{u"no such step: "_s + step});
    });
}

QJSValue StepsApi::names(const QString& kind) const {
    QStringList names;
    template for(constexpr info function: stepList()) {
        using Self = Param<function, 0>;
        constexpr bool region = std::same_as<Self, Region> || std::same_as<Self, Bodies> || std::same_as<Self, Geo::Polygon>;
        constexpr bool lines = std::same_as<Self, Lines>;
        if(const QString name = stepName<function>();
            !names.contains(name) && (kind == u"free" || (kind == u"region" && region) || (kind == u"lines" && lines)))
            names << name;
    }
    return run_.engine.toScriptValue(names);
}

QJSValue StepsApi::context() const {
    const Job& job = run_.job;
    const Tool& tool = *run_.cutter.tool;
    QJSEngine& engine = run_.engine;

    QJSValue toolObj = engine.newObject();
    toolObj.setProperty(u"name"_s, tool.name());
    toolObj.setProperty(u"type"_s, enumToJs(tool.type()));
    toolObj.setProperty(u"diameter"_s, run_.cutter.diameter); // на глубине обработки
    toolObj.setProperty(u"stepOver"_s, run_.cutter.stepOver);
    toolObj.setProperty(u"angle"_s, tool.angle());
    toolObj.setProperty(u"passDepth"_s, tool.passDepth());
    toolObj.setProperty(u"length"_s, tool.lenght());
    toolObj.setProperty(u"index"_s, int(&tool - job.tools().data()));

    QJSValue out = engine.newObject();
    out.setProperty(u"tool"_s, toolObj);
    out.setProperty(u"toolDiameter"_s, run_.cutter.diameter);
    out.setProperty(u"toolCount"_s, int(job.tools().size()));
    out.setProperty(u"laser"_s, tool.type() == Tool::Laser);
    out.setProperty(u"depth"_s, job.depth());
    out.setProperty(u"side"_s, enumToJs(job.side()));
    out.setProperty(u"convent"_s, job.convent());
    out.setProperty(u"direction"_s, job.convent() ? u"conventional"_s : u"climb"_s);
    // С какой стороны от хода деталь у контуров после order(): он разворачивает
    // их по стороне и направлению, и остаётся одно направление.
    out.setProperty(u"materialLeft"_s, job.convent());
    out.setProperty(u"start"_s, toJs(run_, job.start()));
    out.setProperty(u"allowance"_s, run_.finish.allowance); // ноль -- чистового нет
    out.setProperty(u"weld"_s, Geo::exitWeldTolerance);
    out.setProperty(u"glue"_s, job.glue());
    return out;
}

QJSValue StepsApi::source() {
    return run_.guard([&] { return run_.wrap(run_.job.closed()); });
}

QJSValue StepsApi::open() {
    return run_.guard([&] { return run_.wrap(run_.job.open()); });
}

QJSValue StepsApi::lines(const QJSValue& array) {
    return run_.guard([&] { return run_.wrap(run_.linesFromJs(array)); });
}

QJSValue StepsApi::region(const QJSValue& array) {
    return run_.guard([&] { return run_.wrap(run_.regionFromJs(array)); });
}

QJSValue StepsApi::toArray(const QJSValue& handle) {
    return run_.guard([&] { return run_.toArray(handle); });
}

QJSValue StepsApi::flatten(const QJSValue& handle, double tolerance) {
    return run_.guard([&]() -> QJSValue {
        const Lines* lines = run_.held<Lines>(handle);
        if(!lines) fail(u"flatten: not lines"_s);
        if(!(tolerance > 0.0)) fail(u"flatten: tolerance must be positive"_s);
        Lines out;
        out.reserve(lines->size());
        for(const Geo::Polyline& path: *lines) out.push_back(flattened(path, tolerance));
        return run_.wrap(std::move(out));
    });
}

void StepsApi::append(const QJSValue& to, const QJSValue& from) {
    run_.guard([&]() -> QJSValue {
        Lines* target = run_.held<Lines>(to);
        if(!target) fail(u"add: not lines"_s);
        // Копия прежде вставки: добавлять можно и самого себя.
        Lines tail = fromJs<Lines>(run_, from, u"add"_s);
        target->append_range(tail | std::views::as_rvalue);
        return {};
    });
}

int StepsApi::count(const QJSValue& handle) {
    if(const Lines* lines = run_.held<Lines>(handle)) return int(lines->size());
    if(const Region* region = run_.held<Region>(handle)) return int(region->size());
    return 0;
}

QJSValue StepsApi::measure(const QJSValue& value) {
    return run_.guard([&]() -> QJSValue {
        QJSValue out = run_.engine.newObject();
        QRectF bounds;
        if(const Region* region = run_.held<Region>(value)) {
            out.setProperty(u"area"_s, region->area());
            bounds = region->boundingRect();
        } else if(const Lines* lines = run_.held<Lines>(value)) {
            double length{};
            for(const Geo::Polyline& path: *lines) {
                length += path.perimeter();
                bounds |= path.boundingRect();
            }
            out.setProperty(kLength, length);
        } else {
            const Geo::Polyline path = run_.pathFromJs(value);
            out.setProperty(kLength, path.perimeter());
            out.setProperty(u"area"_s, path.closed && path.size() >= 2 ? path.area() : 0.0);
            bounds = path.boundingRect();
        }
        QJSValue rect = run_.engine.newObject();
        rect.setProperty(u"left"_s, bounds.left());
        rect.setProperty(u"right"_s, bounds.right());
        rect.setProperty(u"top"_s, bounds.top());
        rect.setProperty(u"bottom"_s, bounds.bottom());
        rect.setProperty(kWidth, bounds.width());
        rect.setProperty(u"height"_s, bounds.height());
        out.setProperty(u"bounds"_s, rect);
        return out;
    });
}

void StepsApi::cut(const QJSValue& lines, const QJSValue& depth) {
    run_.guard([&]() -> QJSValue {
        const double own = run_.groupDepth(depth, u"cut"_s);
        if(Lines group = fromJs<Lines>(run_, lines, u"cut"_s); !group.empty()) {
            run_.cut.passes.push_back(std::move(group));
            run_.depths.push_back(own);
        }
        return {};
    });
}

void StepsApi::cutEach(const QJSValue& lines, const QJSValue& depth) {
    run_.guard([&]() -> QJSValue {
        const double own = run_.groupDepth(depth, u"cutEach"_s);
        run_.cut.passes.append_range(Steps::each(fromJs<Lines>(run_, lines, u"cutEach"_s)) | std::views::as_rvalue);
        run_.depths.resize(run_.cut.passes.size(), own);
        return {};
    });
}

void StepsApi::finish(const QJSValue& lines) {
    run_.guard([&]() -> QJSValue {
        run_.finishing.append_range(fromJs<Lines>(run_, lines, u"finish"_s) | std::views::as_rvalue);
        return {};
    });
}

double StepsApi::toolDiameter(double depth) const { return run_.cutter.tool->getDiameter(depth); }

QJSValue StepsApi::passes() {
    return run_.guard([&] { return toJs(run_, run_.cut.passes); });
}

void StepsApi::setPasses(const QJSValue& array, const QJSValue& depths) {
    run_.guard([&]() -> QJSValue {
        Passes passes = fromJs<Passes>(run_, array, u"setPasses"_s);
        // Глубины идут по группам: без списка все группы -- на глубине из формы.
        std::vector<double> own(passes.size(), std::numeric_limits<double>::quiet_NaN());
        run_.ownDepths = false;
        if(depths.isArray()) {
            if(depths.property(u"length"_s).toUInt() != passes.size())
                fail(run_.file + u": setPasses: as many depths as groups are expected"_s);
            for(size_t i{}; i < own.size(); ++i)
                own[i] = run_.groupDepth(depths.property(quint32(i)), u"setPasses"_s);
        }
        size_t kept{};
        for(size_t i{}; i < passes.size(); ++i)
            if(!passes[i].empty()) {
                if(kept != i) passes[kept] = std::move(passes[i]);
                own[kept++] = own[i];
            }
        passes.resize(kept), own.resize(kept);
        run_.cut.passes = std::move(passes);
        run_.depths = std::move(own);
        return {};
    });
}

void StepsApi::area(const QJSValue& region) {
    run_.guard([&]() -> QJSValue {
        run_.cut.swept = fromJs<Region>(run_, region, u"area"_s);
        return {};
    });
}

void StepsApi::message(const QString& text) { run_.job.message(text); }

void StepsApi::progress(int value, int max) {
    run_.job.setMax(max);
    run_.job.setCurrent(value);
}

// --- описание сценария ----------------------------------------------------------

ScriptInfo ScriptInfo::read(const QString& path) {
    ScriptInfo info;
    QFile file{path};
    if(!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        info.error = QFileInfo{path}.fileName() + u": "_s + file.errorString();
        return info;
    }
    QJSEngine engine;
    QJSValue global = engine.globalObject();
    std::set<QString> before;
    for(QJSValueIterator it{global}; it.next();) before.insert(it.name());

    const Watchdog watchdog{engine};
    const QJSValue result = engine.evaluate(QString::fromUtf8(file.readAll()), path);
    const QString name = QFileInfo{path}.fileName();
    if(watchdog.expired()) {
        info.error = name + u": no result in 3 s"_s;
        return info;
    }
    if(result.isError()) {
        info.error = errorText(result, name);
        return info;
    }
    for(QJSValueIterator it{global}; it.next();)
        if(!before.contains(it.name()) && it.value().isCallable()) info.functions << it.name();
    info.functions.sort();
    info.options = readOptions(global.property(u"options"_s), name);
    if(const QJSValue uses = global.property(u"uses"_s); uses.isArray()) info.uses = engine.fromScriptValue<QStringList>(uses);
    if(watchdog.expired()) info.error = name + u": no result in 3 s"_s;
    return info;
}

QVariantMap adjustOptions(const QString& path, const std::vector<Option>& options,
    const QVariantMap& values, const Tool& tool, QString& error) {
    QFile file{path};
    if(!file.open(QIODevice::ReadOnly | QIODevice::Text)) return {};
    const QString name = QFileInfo{path}.fileName();

    QJSEngine engine;
    JsDebugger::attach(engine);
    const Watchdog watchdog{engine};
    QJSValue result = engine.evaluate(QString::fromUtf8(file.readAll()), path);
    if(!result.isError()) {
        const QJSValue adjust = engine.globalObject().property(u"adjust"_s);
        if(!adjust.isCallable()) return {};
        // Глубины здесь ещё нет: диаметр -- из базы, а не на глубине, как у tp.tool.
        QJSValue toolObj = engine.newObject();
        toolObj.setProperty(u"name"_s, tool.name());
        toolObj.setProperty(u"type"_s, enumToJs(tool.type()));
        toolObj.setProperty(u"diameter"_s, tool.diameter());
        toolObj.setProperty(u"stepOver"_s, tool.stepover());
        toolObj.setProperty(u"angle"_s, tool.angle());
        toolObj.setProperty(u"passDepth"_s, tool.passDepth());
        toolObj.setProperty(u"length"_s, tool.lenght());
        result = adjust.call({engine.toScriptValue(optionValues(options, values)), toolObj});
    }
    if(watchdog.expired()) {
        error = name + u": no result in 3 s"_s;
        return {};
    }
    if(result.isError()) {
        error = errorText(result, name);
        return {};
    }

    QVariantMap out;
    if(!result.isObject()) return out;
    for(const Option& option: options) {
        const QJSValue value = result.property(option.name);
        if(value.isUndefined()) continue;
        // Число вне пределов -- к ближайшему пределу: угол фрезы не обязан в них попасть.
        QVariant given = value.toVariant();
        if(option.type == Option::Number && value.isNumber()) given = std::clamp(value.toNumber(), option.min, option.max);
        if(const auto accepted = option.accept(given)) out[option.name] = *accepted;
    }
    return out;
}

QString toolpathsDir() { return Paths::scripts() + u"/toolpaths"_s; }
QString hooksDir() { return Paths::scripts() + u"/hooks"_s; }

void storeOptions(Params& params, const QString& prefix, const QVariantMap& values) {
    const QString start = prefix + u'.';
    std::erase_if(params.params, [&start](const auto& item) { return item.first.startsWith(start); });
    for(auto it = values.begin(); it != values.end(); ++it) {
        const QVariant& value = it.value();
        Variant& out = params.params[start + it.key()];
        if(value.typeId() == QMetaType::Bool)
            out = qsizetype(value.toBool());
        else if(value.typeId() == QMetaType::QString)
            out = value.toString();
        else
            out = value.toDouble();
    }
}

QVariantMap loadOptions(const Params& params, const QString& prefix) {
    const QString start = prefix + u'.';
    QVariantMap values;
    for(const auto& [key, value]: params.params) {
        if(!key.startsWith(start)) continue;
        const QString name = key.sliced(start.size());
        if(value.isString())
            values[name] = value.toString();
        else if(std::holds_alternative<double>(static_cast<const V&>(value)))
            values[name] = value.toDouble();
        else
            values[name] = qlonglong(value.toInt());
    }
    return values;
}

// --- программная обработка ------------------------------------------------------

Built runBuild(Job& job, const Tool& tool, const QString& path, const QVariantMap& values) {
    StepsEngine run{job, path};
    run.finish = Finish::take(job, tool, job.depth());
    run.setTool(tool);
    run.check(run.refresh.call()); // припуск -- в tp.allowance
    const QJSValue build = run.engine.globalObject().property(u"build"_s);
    if(!build.isCallable()) fail(run.file + u": no build(p, tp) function"_s);
    run.invoke(build, {run.params(values), run.tp});

    // Чистовой -- после всех врезок сценария, на глубину из формы.
    if(run.finish && !run.finishing.empty()) {
        Lines rough = run.cut.passes | std::views::join | std::ranges::to<Lines>();
        const Region cleared = rough.empty() ? Region{} : Steps::swept(std::move(rough), run.cutter);
        const Region walls = run.finish.apply(job, run.cut.passes, std::move(run.finishing), cleared);
        if(!run.cut.swept.empty()) run.cut.swept |= walls;
        run.depths.resize(run.cut.passes.size(), std::numeric_limits<double>::quiet_NaN());
    }

    Built out;
    out.cut = std::move(run.cut);
    if(run.ownDepths) {
        out.depths = std::move(run.depths);
        std::ranges::replace_if(out.depths, [](double depth) { return std::isnan(depth); }, job.depth());
    }
    out.strategy = run.tp.property(u"strategy"_s).toString();
    const QJSValue view = run.tp.property(u"view"_s);
    out.view = view.isArray() ? run.engine.fromScriptValue<QStringList>(view).join(u' ') : view.toString();
    return out;
}

// --- вставки --------------------------------------------------------------------

struct ScriptTaps::Impl {
    Job& job;
    QString path;
    QVariantMap values;
    std::unique_ptr<StepsEngine> run;
    QJSValue p;

    template <class T>
    void apply(std::string_view point, T& value) {
        if(!run) {
            run = std::make_unique<StepsEngine>(job, path);
            p = run->params(values);
        }
        const QJSValue function = run->engine.globalObject().property(QString{QLatin1StringView{point}});
        if(!function.isCallable()) return;
        run->setTool(job.currentTool());
        const QJSValue in = toJs(*run, std::move(value));
        QJSValue out = run->invoke(function, {in, p, run->tp});
        // Ничего не вернула -- значит, правила на месте (lines.add) либо не трогала.
        if(out.isUndefined() || out.isNull()) out = in;
        value = fromJs<T>(*run, out, run->file + u": "_s + QLatin1StringView{point} + u"() result"_s);
    }
};

std::unique_ptr<ScriptTaps> ScriptTaps::create(Job& job) {
    const Variant name = job.value(Key);
    if(!name.isString() || name.toString().isEmpty()) return {};
    const QString file = name.toString();
    const QString path = hooksDir() + u'/' + file;
    if(QFileInfo{file}.fileName() != file || !QFile::exists(path)) fail(u"hook script %1 is not found in %2"_s.arg(file, hooksDir()));
    return std::make_unique<ScriptTaps>(job, path, loadOptions(job.params(), Key));
}

ScriptTaps::ScriptTaps(Job& job, QString path, QVariantMap values)
    : impl_{new Impl{job, std::move(path), std::move(values), {}, {}}} { }

ScriptTaps::~ScriptTaps() = default;

void ScriptTaps::tap(std::string_view point, Region& value) { impl_->apply(point, value); }
void ScriptTaps::tap(std::string_view point, Lines& value) { impl_->apply(point, value); }
void ScriptTaps::tap(std::string_view point, Passes& value) { impl_->apply(point, value); }

namespace {

// Тип результата шага -- именем, под которым его знает сценарий.
template <class T>
QString scriptType(ScriptApi::Kind& kind) {
    if constexpr(std::same_as<T, Region>) return u"Region"_s;
    else if constexpr(std::same_as<T, Lines>) return u"Lines"_s;
    else if constexpr(std::same_as<T, Bodies>) return u"Region[]"_s;
    else if constexpr(std::same_as<T, Passes>) return u"Lines[]"_s;
    else if constexpr(std::is_arithmetic_v<T>) return u"number"_s;
    else {
        const QString name = QString::fromLatin1(std::define_static_string(identifier_of(^^T)));
        template for(constexpr info member: std::define_static_array(nonstatic_data_members_of(^^T, unchecked)))
            kind.add(name, {QString::fromLatin1(std::define_static_string(identifier_of(member))) + u' ' + scriptType<typename [:type_of(member):]>(kind)});
        return name;
    }
}

} // namespace

void describeSteps(ScriptApi::Kind& kind) {
    // Имена методов -- у самих обёрток: prelude поднимается с пустым заданием.
    std::map<QString, QStringList> steps;
    std::map<QString, std::map<QString, QString>> results;
    template for(constexpr info function: stepList()) {
        using Self = Param<function, 0>;
        const QString name = stepName<function>();
        const QString result = scriptType<std::remove_cvref_t<typename [:return_type_of(function):]>>(kind);
        auto note = [&](const QString& group, const QString& type) {
            if(!steps[group].contains(name)) steps[group] << name;
            results[type].try_emplace(name, result);
        };
        note(u"free"_s, u"Tp"_s);
        // join() нужна массиву регионов, а не региону.
        if constexpr(std::same_as<Self, Region> || std::same_as<Self, Bodies> || std::same_as<Self, Geo::Polygon>)
            if(name != u"join") note(u"region"_s, u"Region"_s);
        if constexpr(std::same_as<Self, Lines>) note(u"lines"_s, u"Lines"_s);
    }

    QJSEngine engine;
    QJSValue groups = engine.newObject();
    for(const auto& [group, names]: steps) groups.setProperty(group, engine.toScriptValue(names));
    const QJSValue stub = engine.evaluate(u"(function (names) { return { names: function (group) { return names[group]; }, context: function () { return { tool: {} }; } }; })"_s).call({groups});
    const QJSValue made = engine.evaluate(QString{prelude}, u"prelude"_s).call({stub});
    const QJSValue names = engine.evaluate(u"(function (object) { return Object.getOwnPropertyNames(object); })"_s);

    // Что возвращает остальное. Свойства подписаны без скобок.
    static const std::map<QString, QStringList> known{
        {u"Region"_s, {u"toArray() Body[]"_s, u"count number"_s, u"empty bool"_s, u"area number"_s, u"bounds Bounds"_s, u"union() Region"_s}},
        {u"Lines"_s, {u"toArray() Path[]"_s, u"flatten() Lines"_s, u"add() Lines"_s, u"forEach(Path) Lines"_s, u"map(Path) Lines"_s, u"filter(Path) Lines"_s, u"sortBy(Path) Lines"_s, u"reverse() Lines"_s, u"direction() Lines"_s, u"count number"_s, u"empty bool"_s, u"length number"_s, u"bounds Bounds"_s}},
        {u"Path"_s, {u"closed bool"_s, u"points Point[]"_s, u"length number"_s, u"area number"_s, u"bounds Bounds"_s}},
        {u"Tp"_s, {u"source() Region"_s, u"open() Lines"_s, u"lines() Lines"_s, u"region() Region"_s, u"passes() Lines[]"_s, u"polar() Point"_s, u"bulge() number"_s, u"deg2rad() number"_s, u"rad2deg() number"_s, u"strategy string"_s, u"view string"_s, u"tool TpTool"_s}},
    };
    for(const auto& [type, object]: {std::pair{u"Region"_s, made.property(u"Region"_s).property(u"prototype"_s)}, std::pair{u"Lines"_s, made.property(u"Lines"_s).property(u"prototype"_s)}, std::pair{u"Path"_s, made.property(u"Path"_s).property(u"prototype"_s)}, std::pair{u"Tp"_s, made.property(u"tp"_s)}}) {
        const QStringList all = engine.fromScriptValue<QStringList>(names.call({object}));
        for(const QString& name: all) {
            if(name == u"constructor") continue;
            const auto step = results[type].find(name);
            kind.add(type, {name + u"() "_s + (step == results[type].end() ? u"void"_s : step->second)});
        }
        kind.add(type, known.at(type));
    }
    // То, что отдаёт StepsApi::context().
    kind.add(u"Tp"_s, {u"toolDiameter number"_s, u"toolCount number"_s, u"laser bool"_s, u"depth number"_s, u"side string"_s, u"convent bool"_s, u"direction string"_s, u"materialLeft bool"_s, u"start Point"_s, u"allowance number"_s, u"weld number"_s, u"glue number"_s});
    kind.add(u"TpTool"_s, {u"name string"_s, u"type string"_s, u"diameter number"_s, u"stepOver number"_s, u"angle number"_s, u"passDepth number"_s, u"length number"_s, u"index number"_s, u"diameterAt() number"_s});
    // Инструмент adjust(): глубины там ещё нет.
    kind.add(u"Tool"_s, {u"name string"_s, u"type string"_s, u"diameter number"_s, u"stepOver number"_s, u"angle number"_s, u"passDepth number"_s, u"length number"_s});
    kind.add(u"Point"_s, {u"x number"_s, u"y number"_s, u"bulge number"_s});
    kind.add(u"Bounds"_s, {u"left number"_s, u"right number"_s, u"top number"_s, u"bottom number"_s, u"width number"_s, u"height number"_s});
    kind.add(u"Body"_s, {u"outer Path"_s, u"holes Path[]"_s});
    kind.bases[u"Tp"_s] = {u"Region"_s, u"Lines"_s};
}

} // namespace GCode

#include "moc_gc_steps_js_p.cpp"
