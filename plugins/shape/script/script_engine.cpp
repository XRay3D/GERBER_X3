/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "script_engine.h"
#include "geo/util.h"
#include "jsdebugger.h"
#include "paths.h"
#include "scriptapi.h"
#include "scriptoptions.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSValueIterator>
#include <QSettings>
#include <QTimer>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <numbers>
#include <stop_token>
#include <thread>

using namespace Qt::Literals;

namespace ShScript {

namespace {

/// Сторож на время работы скрипта. Скрипт идёт в GUI-потоке, и бесконечный
/// цикл в нём подвесил бы программу вместе с несохранённым проектом.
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
        engine_.setInterrupted(false); // прерванный движок не выполнит больше ничего
    }

    bool expired() const { return expired_; }
    static QString message() { return u"stopped: no result in %1 s"_s.arg(limit.count()); }
};

} // namespace

//////////////////////////////////////////
/// PathBuilder

PathBuilder::PathBuilder(ShapeApi* api, size_t index)
    : QObject{api}
    , api_{api}
    , index_{index} { }

Geo::Polyline* PathBuilder::poly() const {
    if(!api_ || index_ >= api_->polylines_.size()) return nullptr;
    return &api_->polylines_[index_];
}

QJSValue PathBuilder::lineTo(double x, double y) {
    if(auto* p = poly()) p->emplace_back(QPointF{x, y});
    return api_ ? api_->engine_->newQObject(this) : QJSValue{};
}

QJSValue PathBuilder::arcTo(double x, double y, double bulge) {
    if(auto* p = poly(); p && !p->empty()) {
        p->back().bulge = bulge;
        p->emplace_back(QPointF{x, y});
    }
    return api_ ? api_->engine_->newQObject(this) : QJSValue{};
}

QJSValue PathBuilder::arcToC(double x, double y, double cx, double cy, bool ccw) {
    if(auto* p = poly(); p && !p->empty()) {
        const QPointF a{p->back()}, b{x, y};
        p->back().bulge = Geo::bulgeOf(a, b, {cx, cy}, ShapeApi::dirOf(ccw));
        p->emplace_back(b);
    }
    return api_ ? api_->engine_->newQObject(this) : QJSValue{};
}

QJSValue PathBuilder::arcToR(double x, double y, double radius, bool large) {
    if(auto* p = poly(); p && !p->empty() && !qFuzzyIsNull(radius)) {
        const QPointF a{p->back()}, b{x, y};
        const double half = Geo::distance(a, b) / 2;
        if(half > 0) {
            const double r = std::max(std::abs(radius), half);
            double theta = 2 * std::asin(std::min(1.0, half / r));
            if(large) theta = 2 * std::numbers::pi - theta;
            p->back().bulge = std::copysign(Geo::bulgeOf(theta), radius);
            p->emplace_back(b);
        }
    }
    return api_ ? api_->engine_->newQObject(this) : QJSValue{};
}

void PathBuilder::close() {
    if(auto* p = poly()) {
        // Замыкание -- прямым отрезком: если конец совпал с началом, дубль не нужен.
        if(p->size() > 1 && Geo::distance(p->back(), p->front()) < 1e-9) {
            const double b = p->back().bulge;
            p->pop_back();
            if(!qFuzzyIsNull(b)) p->back().bulge = b; // дуга, ведущая в первую точку
        }
        p->closed = true;
    }
}

void PathBuilder::end() { /* путь и так уже в результате */ }

//////////////////////////////////////////
/// ShapeApi

ShapeApi::ShapeApi(QJSEngine* engine, ScriptGeo& geo)
    : engine_{engine}
    , geo_{geo} { }

bool ShapeApi::push(Geo::Polyline&& path) {
    // Цикл без выхода за время сторожа набрал бы гигабайты.
    constexpr size_t limit = 200'000;
    if(polylines_.size() >= limit) {
        engine_->throwError(u"more than %1 paths"_s.arg(limit));
        return false;
    }
    polylines_.push_back(std::move(path));
    return true;
}

void ShapeApi::line(double x1, double y1, double x2, double y2) {
    push(Geo::Polyline{
        Geo::Vertex{x1, y1},
        Geo::Vertex{x2, y2}
    });
}

void ShapeApi::circle(double cx, double cy, double diameter) {
    if(diameter <= 0) return;
    push(Geo::circle(diameter, {cx, cy}));
}

void ShapeApi::rectangle(double cx, double cy, double width, double height, double angleDeg) {
    if(width <= 0 || height <= 0) return;
    auto rect = Geo::rectangle(width, height, {cx, cy});
    if(!qFuzzyIsNull(angleDeg)) Geo::rotate(rect, angleDeg, {cx, cy});
    push(std::move(rect));
}

void ShapeApi::arc(double cx, double cy, double radius, double startDeg, double sweepDeg) {
    if(radius <= 0 || qFuzzyIsNull(sweepDeg)) return;
    push(Geo::arc({cx, cy}, radius, startDeg * std::numbers::pi / 180.0, sweepDeg * std::numbers::pi / 180.0));
}

void ShapeApi::arcBulge(double x1, double y1, double x2, double y2, double bulge) {
    push(Geo::Polyline{
        Geo::Vertex{x1, y1, bulge},
        Geo::Vertex{x2, y2}
    });
}

void ShapeApi::arcC(double x1, double y1, double x2, double y2, double cx, double cy, bool ccw) {
    push(Geo::Polyline{
        Geo::Vertex{QPointF{x1, y1}, Geo::bulgeOf({x1, y1}, {x2, y2}, {cx, cy}, dirOf(ccw))},
        Geo::Vertex{x2, y2}
    });
}

void ShapeApi::polyline(const QJSValue& pts, bool closed) {
    if(!pts.isArray()) return;
    Geo::Polyline poly;
    const int n = pts.property(u"length"_s).toInt();
    if(n <= 0) return;
    // length приходит из скрипта: резерв -- с потолком, остальное дорастёт само.
    poly.reserve(std::min<size_t>(size_t(n), 1u << 16));
    for(int i{}; i < n; ++i) {
        // Сторож прерывает только JS, а этот цикл -- нет: спрашиваем сами.
        if(engine_->isInterrupted()) return;
        const QJSValue v = pts.property(quint32(i));
        double x{}, y{}, b{};
        if(v.isArray()) {
            x = v.property(0).toNumber();
            y = v.property(1).toNumber();
            b = v.property(2).isNumber() ? v.property(2).toNumber() : 0.0;
        } else if(v.isObject()) {
            x             = v.property(u"x"_s).toNumber();
            y             = v.property(u"y"_s).toNumber();
            const auto bv = v.property(u"bulge"_s);
            b             = bv.isNumber() ? bv.toNumber() : 0.0;
        } else
            continue;
        poly.emplace_back(QPointF{x, y}, b);
    }
    if(poly.empty()) return;
    poly.closed = closed;
    push(std::move(poly));
}

QJSValue ShapeApi::begin(double x, double y) {
    if(!push({Geo::Vertex{x, y}})) return {};
    return engine_->newQObject(new PathBuilder{this, polylines_.size() - 1});
}

void ShapeApi::add(const QJSValue& what) {
    geo_.guard([&]() -> QJSValue {
        for(Geo::Polyline& path: geo_.lines(what))
            if(!push(std::move(path))) break;
        return {};
    });
}

//////////////////////////////////////////
/// Script

const ParamDef* Script::param(const QString& name) const {
    auto it = std::ranges::find(params, name, &ParamDef::name);
    return it == params.end() ? nullptr : &*it;
}

Params Script::merge(const Params& own, const Params& remembered) const {
    Params out;
    for(const auto& def: params) {
        if(auto it = own.find(def.name); it != own.end()) out.emplace(def.name, it->second);
        else if(auto it = remembered.find(def.name); it != remembered.end()) out.emplace(def.name, it->second);
        else out.emplace(def.name, def.value);
    }
    return out;
}

//////////////////////////////////////////
/// Подсказки редактора скриптов

namespace {

std::vector<ScriptRegistry*>& registries() {
    static std::vector<ScriptRegistry*> list;
    return list;
}

const bool described = (ScriptApi::provide([] {
    ScriptApi::Kind kind;
    kind.id = u"shapes"_s;
    kind.title = [] { return QCoreApplication::translate("ShScript::ScriptRegistry", "Shapes"); };
    kind.dir = u"shapes"_s;
    kind.topic = u"help:scripting/shapes.md"_s;
    kind.pages = {u"help:scripting/shape.md"_s, u"help:scripting/builder.md"_s, u"help:scripting/geo.md"_s, u"help:scripting/region.md"_s, u"help:scripting/lines.md"_s, u"help:scripting/path.md"_s, u"help:scripting/option.md"_s};
    kind.sample = uR"js(// Shown in the "Script" list of the shape under the name of this file.

var options = [
    { name: "width", type: "number", min: 0.1, max: 1000, step: 1, decimals: 2, default: 20,
      label: { en: "Width, mm", ru: "Ширина, мм" } },
    { name: "height", type: "number", min: 0.1, max: 1000, step: 1, decimals: 2, default: 10,
      label: { en: "Height, mm", ru: "Высота, мм" } },
];

function build(p, sh) {
    sh.rectangle(0, 0, p.width, p.height);
}
)js"_s;
    ScriptGeo::describe(kind);
    kind.addObject(u"Shape"_s, ShapeApi::staticMetaObject, {
        {u"begin"_s, u"Builder"_s}
    });
    kind.addObject(u"Builder"_s, PathBuilder::staticMetaObject, {
        {u"lineTo"_s, u"Builder"_s},
        {u"arcTo"_s,  u"Builder"_s},
        {u"arcToC"_s, u"Builder"_s},
        {u"arcToR"_s, u"Builder"_s}
    });
    kind.entries[u"build"_s] = {u"Params"_s, u"Shape"_s};
    kind.add(u"Option"_s, {u"name string"_s, u"type string"_s, u"default any"_s, u"min number"_s, u"max number"_s, u"step number"_s, u"decimals number"_s, u"label string"_s, u"tip string"_s, u"group string"_s, u"options any[]"_s});
    kind.literals[u"options"_s] = u"Option[]"_s;
    kind.names = {
        {u"p"_s,  u"Params"_s},
        {u"sh"_s, u"Shape"_s }
    };
    kind.run = [] {
        for(auto* registry: registries()) registry->reloadAll();
    };
    kind.check = [](const QString& path) {
        ScriptRegistry registry;
        registry.setDebuggable(false);
        const auto* script = registry.get(QFileInfo{path}.fileName());
        return script->error.isEmpty() ? QString{} : script->name + u": "_s + script->error;
    };
    ScriptApi::add(std::move(kind));
}, 0), true);

} // namespace

//////////////////////////////////////////
/// ScriptRegistry

ScriptRegistry::ScriptRegistry(QObject* parent)
    : QObject{parent}
    , dirPath_{dirPath()} {
    registries().push_back(this);
    QDir{}.mkpath(dirPath_);
    watcher_.addPath(dirPath_);

    connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, [this] {
        // Редакторы часто пишут через rename: файл выпадает из watcher'а --
        // возвращаем его и перечитываем.
        for(auto& [name, script]: scripts_)
            if(QFile::exists(script->path) && !watcher_.files().contains(script->path)) {
                watchFile(script->path);
                reload(name);
            }
        emit scriptsChanged();
    });
    connect(&watcher_, &QFileSystemWatcher::fileChanged, this, [this](const QString& path) {
        // Небольшая задержка: запись файла редко атомарна.
        QTimer::singleShot(150, this, [this, path] {
            for(auto& [name, script]: scripts_)
                if(script->path == path) {
                    if(QFile::exists(path)) watchFile(path);
                    reload(name);
                    break;
                }
        });
    });
}

ScriptRegistry::~ScriptRegistry() { std::erase(registries(), this); }

void ScriptRegistry::reloadAll() {
    QStringList names;
    for(const auto& [name, script]: scripts_) names << name;
    for(const QString& name: names) reload(name);
}

QString ScriptRegistry::dirPath() {
    return Paths::scripts() + u"/shapes"_s;
}

void ScriptRegistry::ensureDefaultScripts() {
    Paths::extractScripts(u":/shape/scripts"_s, dirPath_);
}

QStringList ScriptRegistry::scripts() const {
    return QDir{dirPath_}.entryList({u"*.js"_s}, QDir::Files | QDir::Readable, QDir::Name);
}

void ScriptRegistry::watchFile(const QString& path) {
    if(!watcher_.files().contains(path)) watcher_.addPath(path);
}

void ScriptRegistry::load(Script& script) {
    script.geo.reset();
    script.engine = std::make_unique<QJSEngine>();
    script.engine->installExtensions(QJSEngine::ConsoleExtension);
    script.geo = std::make_unique<ScriptGeo>(*script.engine, App::project().glue());
    if(debuggable_) JsDebugger::attach(*script.engine);
    script.debugged = JsDebugger::enabled();
    script.buildFn = {};
    script.params.clear();
    script.error.clear();
    script.hung.reset();

    QFile f{script.path};
    if(!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        script.error = u"cannot open "_s + script.path;
        return;
    }
    // До конца функции: чтение params ниже тоже может выполнять код скрипта.
    const Watchdog watchdog{*script.engine};
    auto result = script.engine->evaluate(QString::fromUtf8(f.readAll()), script.path);
    if(result.isError()) {
        script.error = watchdog.expired() ? Watchdog::message() : ScriptApi::errorText(result, script.name);
        return;
    }
    auto global    = script.engine->globalObject();
    script.buildFn = global.property(u"build"_s);
    if(!script.buildFn.isCallable()) {
        script.error = u"no build(p, sh) function"_s;
        return;
    }
    if(!global.hasProperty(u"options"_s) && global.property(u"params"_s).isObject()) { // скрипт до версии 1.0.2
        script.error = script.name + u": var params is gone, use var options"_s;
        return;
    }
    for(const ScriptApi::Option& option: ScriptApi::readOptions(global.property(u"options"_s), script.name)) {
        // В проекте параметры фигуры -- числа: выбор из списка и текст сохранить нечем.
        if(option.type != ScriptApi::Option::Number && option.type != ScriptApi::Option::Bool) {
            script.error = script.name + u": option \"%1\": a shape takes only \"number\" and \"bool\""_s.arg(option.name);
            return;
        }
        const bool flag = option.type == ScriptApi::Option::Bool;
        script.params.push_back({
            .name = option.name,
            .description = option.label,
            .value = option.byDefault.toDouble(),
            .min = flag ? 0.0 : option.min,
            .max = flag ? 1.0 : option.max,
            .step = flag ? 1.0 : option.step,
            .decimals = flag ? 0 : option.decimals,
            .flag = flag,
            .tip = option.tip,
        });
    }
    script.kept = script.geo->mark();
    if(watchdog.expired()) script.error = Watchdog::message();
}

Script* ScriptRegistry::get(const QString& name) {
    if(name.isEmpty()) return nullptr;
    auto it = scripts_.find(name);
    if(it == scripts_.end()) {
        auto script  = std::make_unique<Script>();
        script->name = name;
        script->path = dirPath_ + u'/' + name;
        load(*script);
        watchFile(script->path);
        it = scripts_.emplace(name, std::move(script)).first;
    }
    return it->second.get();
}

void ScriptRegistry::reload(const QString& name) {
    auto it = scripts_.find(name);
    if(it == scripts_.end()) return;
    if(JsDebugger::holdsGui()) { // этот движок, может быть, и стоит
        QTimer::singleShot(300, this, [this, name] { reload(name); });
        return;
    }
    load(*it->second);
    emit scriptReloaded(name);
}

Params ScriptRegistry::lastParams(const QString& scriptName) {
    if(auto it = remembered_.find(scriptName); it != remembered_.end()) return it->second;
    Params params;
    QSettings settings;
    settings.beginGroup(u"Shapes/Script/"_s + scriptName);
    for(const auto& key: settings.childKeys()) {
        bool ok{};
        const double v = settings.value(key).toDouble(&ok);
        if(ok) params.emplace(key, v);
    }
    settings.endGroup();
    return remembered_.emplace(scriptName, std::move(params)).first->second;
}

void ScriptRegistry::rememberParams(const QString& scriptName, const Params& params) {
    if(scriptName.isEmpty()) return;
    auto& stored = remembered_[scriptName];
    QSettings settings;
    settings.beginGroup(u"Shapes/Script/"_s + scriptName);
    for(const auto& [name, value]: params) {
        stored[name] = value;
        settings.setValue(name, value);
    }
    settings.endGroup();
}

Geo::Polylines ScriptRegistry::run(Script& script, const Params& params, QString* error) {
    if(script.debugged != JsDebugger::enabled() && !JsDebugger::holdsGui()) load(script);
    if(!script.ok()) {
        if(error) *error = script.error;
        return {};
    }
    // Фигура перестраивается на каждое движение мыши: второй раз ждать то, что
    // уже не завершилось, незачем.
    if(script.hung == params) {
        if(error) *error = Watchdog::message();
        return {};
    }
    auto& engine = *script.engine;
    // То, что построил прошлый вызов, больше не нужно.
    script.geo->rewind(script.kept);
    ShapeApi api{&engine, *script.geo};
    QJSEngine::setObjectOwnership(&api, QJSEngine::CppOwnership);
    auto apiVal = engine.newQObject(&api);
    ScriptApi::trapRemoved(engine, apiVal, u"Shape"_s);
    auto p      = engine.newObject();
    for(const auto& [name, value]: params) {
        const ParamDef* def = script.param(name);
        p.setProperty(name, def && def->flag ? QJSValue{value != 0.0} : QJSValue{value});
    }

    const Watchdog watchdog{engine};
    auto result = script.buildFn.call({p, apiVal});
    if(watchdog.expired()) {
        script.hung = params;
        if(error) *error = Watchdog::message();
        return {};
    }
    if(result.isError()) {
        if(error) *error = ScriptApi::errorText(result, script.name);
        return {};
    }
    if(error) error->clear();
    auto polylines = api.take();
    // Пустые/одноточечные пути сцене не нужны.
    std::erase_if(polylines, [](const Geo::Polyline& p) { return p.size() < 2; });
    return polylines;
}

} // namespace ShScript

#include "moc_script_engine.cpp"
