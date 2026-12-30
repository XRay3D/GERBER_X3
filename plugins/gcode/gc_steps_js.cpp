/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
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
#include "project.h"

#include "geo/boolean.h"
#include "geo/cancel.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJSValueIterator>
#include <QJsonObject>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <limits>
#include <meta>
#include <mutex>
#include <optional>
#include <ranges>
#include <set>
#include <stop_token>
#include <thread>

namespace GCode {

namespace {

// tp и шаги, которым нужен инструмент: сами Region и Lines -- из ScriptGeo. Шаги
// сюда не вписаны: их имена отдаёт api.names() по объявлениям Steps::Fn.
constexpr auto prelude = uR"js((function (api, Region, Lines) {
    "use strict";
    var slice = Array.prototype.slice;

    api.names("region").forEach(function (name) {
        Region.prototype[name] = function () { return api.call(name, this, slice.call(arguments)); };
    });
    api.names("lines").forEach(function (name) {
        Lines.prototype[name] = function () { return api.call(name, this, slice.call(arguments)); };
    });
    // Развернуть под направление задания: попутно или встречно.
    Lines.prototype.direction = function () { return this.reversed(tp.direction === "conventional"); };

    var tp = { strategy: "", view: "" };
    function refresh() {
        var context = api.context();
        for (var key in context) tp[key] = context[key];
    }
    refresh();

    // Любой шаг и свободной функцией: tp.offset(region, d), tp.fillArea(bodies).
    api.names("free").forEach(function (name) {
        tp[name] = function (first) { return api.call(name, first, slice.call(arguments, 1)); };
    });

    tp.source = function () { return api.source(); };
    tp.open = function () { return api.open(); };
    tp.cut = function (lines, depth) { api.cut(lines, depth); };
    tp.cutEach = function (lines, depth) { api.cutEach(lines, depth); };
    tp.finish = function (lines) { api.finish(lines); };
    tp.passes = function () { return api.passes(); };
    tp.setPasses = function (groups, depths) { api.setPasses(groups, depths); };
    tp.area = function (region) { api.area(region); };
    tp.error = function (text) { throw new Error(String(text)); };
    tp.message = function (text) { api.message(String(text)); };
    tp.progress = function (value, max) { api.progress(value, max); };

    return { tp: tp, refresh: refresh };
}))js";

const QString kLength = u"length"_s, kX = u"x"_s, kY = u"y"_s;

[[noreturn]] void fail(const QString& text) { throw std::runtime_error{text.toStdString()}; }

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
    std::optional<std::stop_callback<std::function<void()>>> stop_;

public:
    Job& job;
    Cutter cutter;
    QString file; // имя сценария -- для сообщений
    QJSEngine engine;
    StepsApi api{*this};
    ScriptGeo geo; // Region, Lines, Path и объект geo
    QJSValue tp, refresh;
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
        , file{QFileInfo{path}.fileName()}
        , geo{engine, job.glue()} {
        engine.installExtensions(QJSEngine::ConsoleExtension);
        QJSEngine::setObjectOwnership(&api, QJSEngine::CppOwnership);

        const QJSValue made = engine.evaluate(QString{prelude}, ScriptApi::Prelude)
                                  .call({engine.newQObject(&api), geo.regionType(), geo.linesType()});
        if(made.isError()) fail(u"prelude: "_s + made.toString());
        tp = made.property(u"tp"_s);
        ScriptApi::trapRemoved(engine, tp, u"Tp"_s);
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

    // Что сценарий вернул -- либо почему не вернул.
    QJSValue check(const QJSValue& result) {
        geo.rethrow();
        if(engine.isInterrupted()) {
            Geo::checkCancelled();
            if(JsDebugger::stopped(engine)) throw Geo::Cancelled{};
            fail(file + u": interrupted"_s);
        }
        if(result.isError()) fail(ScriptApi::errorText(result, file));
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

// Шаги -- функции Steps::Fn, кроме тех, что Region и Lines умеют и без
// инструмента (ScriptGeo): они одни на все скрипты. Точки вставок шагом сценария
// не бывают.
consteval auto stepList() {
    constexpr std::string_view common[]{"unite", "subtract", "intersect", "clip", "join", "solid", "bodies", "contours", "removeSmall", "reversed", "tap"};
    std::vector<info> out;
    for(info member: members_of(^^Steps::Fn, unchecked))
        if(is_function(member) && has_identifier(member) && !std::ranges::contains(common, identifier_of(member))) out.push_back(member);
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
        return run.geo.wrap(std::forward<T>(value));
    } else if constexpr(std::same_as<V, Passes>) {
        QJSValue out = run.engine.newArray(uint(value.size()));
        for(quint32 i{}; auto&& group: value) out.setProperty(i++, run.geo.wrap(std::forward_like<T>(group)));
        return out;
    } else if constexpr(std::same_as<V, Bodies>) {
        QJSValue out = run.engine.newArray(uint(value.size()));
        for(quint32 i{}; const Geo::Polygon& body: value) out.setProperty(i++, run.geo.wrap(Region{body}));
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
            if(!run.geo.held<Item>(value.property(i))) return false;
        return true;
    };
    if constexpr(std::same_as<T, Region> || std::same_as<T, Geo::Polygon>)
        return run.geo.held<Region>(value);
    else if constexpr(std::same_as<T, Bodies>)
        return run.geo.held<Region>(value) || (listOf.template operator()<Region>() && value.property(kLength).toUInt() > 0);
    else if constexpr(std::same_as<T, Lines>)
        return run.geo.held<Lines>(value);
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
        if(!value.isObject()) fail(what + u" must be a region"_s);
        return run.geo.region(value);
    } else if constexpr(std::same_as<T, Lines>) {
        if(!value.isObject()) fail(what + u" must be lines"_s);
        return run.geo.lines(value);
    } else if constexpr(std::same_as<T, Bodies>) {
        if(const Region* region = run.geo.held<Region>(value)) return region->all();
        if(!accepts<Bodies>(run, value) && !(value.isArray() && !value.property(kLength).toUInt())) fail(what + u" must be a region or a list of regions"_s);
        Bodies bodies;
        for(quint32 i{}, count = value.property(kLength).toUInt(); i < count; ++i)
            bodies.append_range(run.geo.held<Region>(value.property(i))->all());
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
            for(const Geo::Polygon& body: *run.geo.held<Region>(self))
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
    return run_.geo.guard([&]() -> QJSValue {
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

    QJSValue toolObj = toolValue(engine, tool, run_.cutter.diameter); // на глубине обработки
    toolObj.setProperty(u"stepOver"_s, run_.cutter.stepOver);
    toolObj.setProperty(u"index"_s, int(&tool - job.tools().data()));

    QJSValue out = engine.newObject();
    out.setProperty(u"tool"_s, toolObj);
    out.setProperty(u"toolCount"_s, int(job.tools().size()));
    out.setProperty(u"laser"_s, tool.type() == Tool::Laser);
    out.setProperty(u"depth"_s, job.depth());
    out.setProperty(u"side"_s, enumToJs(job.side()));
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
    return run_.geo.guard([&] { return run_.geo.wrap(run_.job.closed()); });
}

QJSValue StepsApi::open() {
    return run_.geo.guard([&] { return run_.geo.wrap(run_.job.open()); });
}

void StepsApi::cut(const QJSValue& lines, const QJSValue& depth) {
    run_.geo.guard([&]() -> QJSValue {
        const double own = run_.groupDepth(depth, u"cut"_s);
        if(Lines group = fromJs<Lines>(run_, lines, u"cut"_s); !group.empty()) {
            run_.cut.passes.push_back(std::move(group));
            run_.depths.push_back(own);
        }
        return {};
    });
}

void StepsApi::cutEach(const QJSValue& lines, const QJSValue& depth) {
    run_.geo.guard([&]() -> QJSValue {
        const double own = run_.groupDepth(depth, u"cutEach"_s);
        run_.cut.passes.append_range(Steps::each(fromJs<Lines>(run_, lines, u"cutEach"_s)) | std::views::as_rvalue);
        run_.depths.resize(run_.cut.passes.size(), own);
        return {};
    });
}

void StepsApi::finish(const QJSValue& lines) {
    run_.geo.guard([&]() -> QJSValue {
        run_.finishing.append_range(fromJs<Lines>(run_, lines, u"finish"_s) | std::views::as_rvalue);
        return {};
    });
}

QJSValue StepsApi::passes() {
    return run_.geo.guard([&] { return toJs(run_, run_.cut.passes); });
}

void StepsApi::setPasses(const QJSValue& array, const QJSValue& depths) {
    run_.geo.guard([&]() -> QJSValue {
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
    run_.geo.guard([&]() -> QJSValue {
        run_.cut.swept = fromJs<Region>(run_, region, u"area"_s);
        return {};
    });
}

void StepsApi::message(const QString& text) { run_.job.message(text); }

void StepsApi::progress(int value, int max) {
    run_.job.setMax(max);
    run_.job.setCurrent(value);
}

// --- инструмент ------------------------------------------------------------------

QJSValue toolValue(QJSEngine& engine, const Tool& tool, double diameter) {
    // Поля обходит рефлексией Tool::write: новое появится здесь само.
    QJsonObject json;
    tool.write(json);
    json.remove(u"autoName"_s);
    for(const auto& [stored, name]: {std::pair{u"lenght"_s, u"length"_s}, {u"stepover"_s, u"stepOver"_s}, {u"oneTurnCut"_s, u"feedPerTurn"_s}})
        json[name] = json.take(stored);
    json[u"type"_s] = enumToJs(tool.type());
    json[u"diameter"_s] = diameter;

    QJSValue out = engine.toScriptValue(json.toVariantMap());
    // Объект на JS: владеет им движок.
    const QJSValue bind = engine.evaluate(u"(function (profile) { return function (depth) { return profile.diameterAt(depth); }; })"_s, ScriptApi::Prelude);
    out.setProperty(u"diameterAt"_s, bind.call({engine.newQObject(new ToolProfile{tool})}));
    ScriptApi::trapRemoved(engine, out, u"Tool"_s);
    return out;
}

// --- описание сценария ----------------------------------------------------------

bool evaluateScript(QJSEngine& engine, const QString& path, const QString& common, QString& error) {
    auto evaluate = [&](const QString& path) {
        const QString name = QFileInfo{path}.fileName();
        QFile file{path};
        if(!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            error = name + u": "_s + file.errorString();
            return false;
        }
        const QJSValue result = engine.evaluate(QString::fromUtf8(file.readAll()), path);
        if(result.isError()) error = ScriptApi::errorText(result, name);
        return !result.isError();
    };
    if(common.isEmpty()) return evaluate(path);

    QJSValue global = engine.globalObject();
    const QString options = u"options"_s;
    if(!evaluate(common)) return false;
    QJSValue shared = global.property(options);
    global.setProperty(options, QJSValue{});
    if(!evaluate(path)) return false;
    if(!shared.isArray()) return true;
    if(const QJSValue own = global.property(options); own.isArray()) shared = shared.property(u"concat"_s).callWithInstance(shared, {own});
    global.setProperty(options, shared);
    return true;
}

ScriptInfo ScriptInfo::read(const QString& path, const QString& common) {
    ScriptInfo info;
    QJSEngine engine;
    const ScriptGeo geo{engine, App::project().glue()};
    const QJSValue global = engine.globalObject();
    std::set<QString> before;
    for(QJSValueIterator it{global}; it.next();) before.insert(it.name());

    const Watchdog watchdog{engine};
    const bool done = evaluateScript(engine, path, common, info.error);
    const QString name = QFileInfo{path}.fileName();
    if(watchdog.expired()) {
        info.error = name + u": no result in 3 s"_s;
        return info;
    }
    if(!done) return info;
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
    const ScriptGeo geo{engine, App::project().glue()};
    JsDebugger::attach(engine);
    const Watchdog watchdog{engine};
    QJSValue result = engine.evaluate(QString::fromUtf8(file.readAll()), path);
    if(!result.isError()) {
        const QJSValue adjust = engine.globalObject().property(u"adjust"_s);
        if(!adjust.isCallable()) return {};
        // Глубины здесь ещё нет: диаметр -- из базы, а не на глубине, как у tp.tool.
        result = adjust.call({engine.toScriptValue(optionValues(options, values)), toolValue(engine, tool, tool.diameter())});
    }
    if(watchdog.expired()) {
        error = name + u": no result in 3 s"_s;
        return {};
    }
    if(result.isError()) {
        error = ScriptApi::errorText(result, name);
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

    ScriptGeo::describe(kind);
    for(const auto& [type, group]: {std::pair{u"Region"_s, u"region"_s}, {u"Lines"_s, u"lines"_s}, {u"Tp"_s, u"free"_s}})
        for(const QString& name: steps[group]) kind.add(type, {name + u"() "_s + results[type].at(name)});
    kind.add(u"Lines"_s, {u"direction() Lines"_s});

    describeTool(kind);
    // У tp номер инструмента в задании; adjust() зовут без него и без глубины.
    kind.types[u"TpTool"_s] = kind.types[u"Tool"_s];
    kind.add(u"TpTool"_s, {u"index number"_s});
    kind.parents[u"TpTool"_s] = u"Tool"_s;
    // То, что отдаёт StepsApi::context(), и функции prelude.
    kind.add(u"Tp"_s, {u"toolCount number"_s, u"laser bool"_s, u"depth number"_s, u"side string"_s, u"direction string"_s, u"materialLeft bool"_s, u"start Position"_s, u"allowance number"_s, u"weld number"_s, u"glue number"_s, u"tool TpTool"_s, u"strategy string"_s, u"view string"_s, u"source() Region"_s, u"open() Lines"_s, u"cut() void"_s, u"cutEach() void"_s, u"finish() void"_s, u"passes() Lines[]"_s, u"setPasses() void"_s, u"area() void"_s, u"error() void"_s, u"message() void"_s, u"progress() void"_s});
    kind.bases[u"Tp"_s] = {u"Region"_s, u"Lines"_s};
}

void describeTool(ScriptApi::Kind& kind) {
    QJSEngine engine;
    kind.addFields(u"Tool"_s, toolValue(engine, Tool{}, 1.0));
    kind.add(u"Tool"_s, {u"diameterAt() number"_s});
}

} // namespace GCode

#include "moc_gc_steps_js_p.cpp"
