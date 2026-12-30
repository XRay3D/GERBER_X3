/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
// Подсказки редактора скриптов: что программа даёт обработкам, вставкам, постам
// и скриптам генерации. Фигуры описывает их плагин.
#include "gc_file.h"
#include "gc_generator.h"
#include "gc_jsproxy.h"
#include "gc_plugin.h"
#include "gc_post.h"
#include "gc_steps_js.h"

#include "app.h"
#include "scriptapi.h"
#include "scriptgeo.h"

#include <QFileInfo>
#include <QJSEngine>

namespace GCode {

namespace {

// Справка об объектах сценариев и вставок -- одна.
const QStringList StepPages{u"help:scripting/tp.md"_s, u"help:scripting/geo.md"_s, u"help:scripting/region.md"_s, u"help:scripting/lines.md"_s, u"help:scripting/path.md"_s, u"help:scripting/tool.md"_s, u"help:scripting/option.md"_s};

QString tr(const char* text) { return QCoreApplication::translate("GCode::ScriptEditor", text); }

// Скрипт читается, и нужная функция в нём есть.
QString checkFor(const QString& path, const QString& function) {
    const ScriptInfo info = function == u"generate" ? Generator::read(path) : ScriptInfo::read(path);
    if(!info.ok()) return info.error;
    if(function.isEmpty() || info.functions.contains(function)) return {};
    return QFileInfo{path}.fileName() + u": "_s + tr("there is no function %1()").arg(function);
}

void regenerate() {
    App::gcSettings().post().recheck();
    regenerateGCodeFiles();
}

// Инструмент -- как он лежит в базе; свойства проекта -- форма «Параметры G-кода».
void addProject(ScriptApi::Kind& kind) {
    describeTool(kind);
    kind.add(u"Position"_s, {u"x number"_s, u"y number"_s});
    kind.add(u"Rect"_s, {u"x number"_s, u"y number"_s, u"width number"_s, u"height number"_s});
    QJSEngine engine;
    kind.addFields(u"Properties"_s, GcFileProxy::propertiesValue(engine));
}

// Список options: дерево параметров, см. gc_options.h.
void addOptions(ScriptApi::Kind& kind) {
    kind.add(u"Option"_s, {u"name string"_s, u"type string"_s, u"default any"_s, u"values any[]"_s, u"min number"_s, u"max number"_s, u"step number"_s, u"decimals number"_s, u"label string"_s, u"tip string"_s, u"group string"_s, u"options any[]"_s});
    kind.literals[u"options"_s] = u"Option[]"_s;
}

void registerToolpaths() {
    ScriptApi::Kind kind;
    kind.id = u"toolpaths"_s;
    kind.title = [] { return tr("Toolpath scripts"); };
    kind.dir = u"toolpaths"_s;
    kind.topic = u"help:scripting/toolpaths.md"_s;
    kind.pages = StepPages;
    kind.sample = uR"js(// Shown in the list of the "Scripted" form under the name of this file.

var uses = ["direction"];

var options = [
    { name: "passes", type: "number", min: 1, max: 20, decimals: 0, default: 1,
      label: { en: "Passes", ru: "Проходы" } },
];

function build(p, tp) {
    var source = tp.source();
    var d = tp.tool.diameter;
    for (var i = 0; i < p.passes; ++i)
        tp.cutEach(source.offset(d + 2 * tp.tool.stepOver * i).contours().order());
    tp.strategy = "profile";
}
)js"_s;
    describeSteps(kind);
    addOptions(kind);
    kind.entries[u"build"_s] = {u"Params"_s, u"Tp"_s};
    kind.entries[u"adjust"_s] = {u"Params"_s, u"Tool"_s};
    kind.names = {
        {u"p"_s,    u"Params"_s},
        {u"tp"_s,   u"Tp"_s    },
        {u"path"_s, u"Path"_s  }
    };
    kind.check = [](const QString& path) { return checkFor(path, u"build"_s); };
    ScriptApi::add(std::move(kind));
}

void registerHooks() {
    ScriptApi::Kind kind;
    kind.id = u"hooks"_s;
    kind.title = [] { return tr("Hook scripts"); };
    kind.dir = u"hooks"_s;
    kind.topic = u"help:scripting/hooks.md"_s;
    kind.pages = StepPages;
    kind.sample = uR"js(// The name of the file is the name of the operation: profile.js, pocketoffset.js...
// Points and what they get are described in the help.

var options = [
    { name: "minLength", type: "number", min: 0, max: 100, step: 0.1, decimals: 2, default: 1,
      label: { en: "Paths from, mm", ru: "Пути от, мм" } },
];

function passes(groups, p, tp) {
    return groups.map(function (lines) {
        return lines.filter(function (path) { return path.length >= p.minLength; });
    });
}
)js"_s;
    // Вставка -- по имени обработки.
    kind.fileNames = [] {
        QStringList names;
        for(const auto& [type, plugin]: App::gCodePlugins()) {
            const QString name = plugin->gcName().toLower();
            if(name != u"toolpath" && name != u"threading") names << name;
        }
        names.sort();
        return names;
    };
    describeSteps(kind);
    addOptions(kind);
    for(const auto& point: {u"source"_s, u"area"_s}) kind.entries[point] = {u"Region"_s, u"Params"_s, u"Tp"_s};
    for(const auto& point: {u"contours"_s, u"open"_s, u"corners"_s, u"loops"_s, u"rows"_s, u"walls"_s, u"spokes"_s, u"skeleton"_s})
        kind.entries[point] = {u"Lines"_s, u"Params"_s, u"Tp"_s};
    kind.entries[u"passes"_s] = {u"Lines[]"_s, u"Params"_s, u"Tp"_s};
    kind.names = {
        {u"p"_s,    u"Params"_s},
        {u"tp"_s,   u"Tp"_s    },
        {u"path"_s, u"Path"_s  }
    };
    kind.check = [](const QString& path) { return checkFor(path, {}); };
    ScriptApi::add(std::move(kind));
}

void registerPosts() {
    ScriptApi::Kind kind;
    kind.id = u"posts"_s;
    kind.title = [] { return tr("Postprocessors"); };
    kind.dir = u"posts"_s;
    kind.topic = u"help:scripting/postprocessor.md"_s;
    kind.pages = {u"help:scripting/post.md"_s, u"help:scripting/ctx.md"_s, u"help:scripting/option.md"_s, u"help:scripting/tool.md"_s, u"help:scripting/properties.md"_s};
    kind.sample = uR"js(var post = {
    name: "My machine",
    description: "",
    extension: "nc",
    comment: ";",
    arcs: "ij",

    format: {
        milling: { linear: "G?X?Y?Z?F?S?", arc: "G?X?Y?I+J+Z?F?S?" },
        laser:   { linear: "G?X?Y?F?S?",   arc: "G?X?Y?I+J+F?S?" },
    },

    header:     function(ctx) { return ["G21 G17 G90", ctx.laser ? "" : "M3 S" + ctx.spindleSpeed]; },
    footer:     ["M5", "M30"],
    spindleOn:  function(ctx) { return "M3 S" + ctx.spindleSpeed; },
    spindleOff: "M5",
    laserOn:    function(ctx, dynamic) { return dynamic ? "M4" : "M3"; },
    laserOff:   "M5",
};
)js"_s;
    addProject(kind);
    kind.add(u"Ctx"_s, {u"laser bool"_s, u"name string"_s, u"programName string"_s, u"spindleSpeed number"_s, u"feedRate number"_s, u"plungeRate number"_s, u"tool Tool"_s, u"properties Properties"_s, u"options Params"_s});
    kind.add(u"Holes"_s, {u"points Hole[]"_s, u"depths string[]"_s, u"retract string"_s, u"peck string"_s, u"feed string"_s, u"fullRetract bool"_s});
    kind.add(u"Hole"_s, {u"x string"_s, u"y string"_s});
    kind.add(u"Post"_s, {u"name string"_s, u"description string"_s, u"extension string"_s, u"comment string"_s, u"arcs string"_s, u"arcTolerance number"_s, u"format any"_s, u"lineNumbers any"_s, u"header() string[]"_s, u"footer() string[]"_s, u"spindleOn() string"_s, u"spindleOff() string"_s, u"laserOn() string"_s, u"laserOff() string"_s, u"options any[]"_s, u"helix string"_s, u"drill() string[]"_s});
    kind.literals[u"post"_s] = u"Post"_s;
    addOptions(kind);
    for(const auto& field: {u"header"_s, u"footer"_s, u"spindleOn"_s, u"spindleOff"_s, u"laserOff"_s, u"helix"_s}) kind.entries[field] = {u"Ctx"_s};
    kind.entries[u"laserOn"_s] = {u"Ctx"_s, u"bool"_s};
    kind.entries[u"drill"_s] = {u"Ctx"_s, u"Holes"_s};
    kind.names = {
        {u"ctx"_s,   u"Ctx"_s  },
        {u"holes"_s, u"Holes"_s}
    };
    kind.check = [](const QString& path) {
        Post post;
        post.load(QFileInfo{path}.completeBaseName());
        return post.error();
    };
    kind.saved = regenerate;
    kind.run = regenerate;
    ScriptApi::add(std::move(kind));
}

void registerGenerate() {
    ScriptApi::Kind kind;
    kind.id = u"generate"_s;
    kind.title = [] { return tr("G-code generation"); };
    kind.topic = u"help:scripting/generate.md"_s;
    kind.pages = {u"help:scripting/file.md"_s, u"help:scripting/bridges.md"_s, u"help:scripting/common.md"_s, u"help:scripting/tool.md"_s, u"help:scripting/properties.md"_s,
        u"help:scripting/geo.md"_s, u"help:scripting/region.md"_s, u"help:scripting/lines.md"_s, u"help:scripting/path.md"_s, u"help:scripting/option.md"_s};
    kind.common = u"common_gcode.js"_s;
    kind.sample = uR"js(// Set this file for an operation in the settings of G-code.
// Functions of common_gcode.js are available here.

// Shown in the settings of the operation under the path to this file.
var options = [
    { name: "from", type: "number", min: 0, max: 100, step: 0.1, decimals: 2, default: 0,
      label: { en: "Paths from, mm", ru: "Пути от, мм" } },
];

function generate(file) {
    if (file.laser) return forEachTile(file, laserTile);
    forEachTile(file, function (file, pathss) {
        var kept = pathss.map(function (paths) {
            return paths.filter(function (path) { return path.length >= file.options.from; });
        });
        millingProfileTile(file, kept, file.getDepths());
    });
}
)js"_s;
    ScriptGeo::describe(kind);
    addProject(kind);
    kind.addObject(u"File"_s, GcFileProxy::staticMetaObject, {
        {u"tool"_s,            u"Tool"_s      },
        {u"properties"_s,      u"Properties"_s},
        {u"getToolPaths"_s,    u"Path[][]"_s  },
        {u"param"_s,           u"any"_s       },
        {u"getDepths"_s,       u"number[]"_s  },
        {u"getDepthsTo"_s,     u"number[]"_s  },
        {u"getFinishDepths"_s, u"number[]"_s  },
        {u"pathLines"_s,       u"string[]"_s  }
    });
    kind.add(u"File"_s, {u"options Params"_s});
    kind.add(u"Path"_s, {u"idle bool"_s});
    addOptions(kind);
    kind.entries[u"generate"_s] = {u"File"_s};
    kind.names = {
        {u"file"_s,   u"File"_s    },
        {u"pathss"_s, u"Path[][]"_s},
        {u"paths"_s,  u"Path[]"_s  },
        {u"path"_s,   u"Path"_s    }
    };
    kind.check = [](const QString& path) { return checkFor(path, path.endsWith(u"/common_gcode.js") ? QString{} : u"generate"_s); };
    kind.saved = regenerate;
    kind.run = regenerate;
    ScriptApi::add(std::move(kind));
}

const bool registered = (ScriptApi::provide([] {
    registerToolpaths();
    registerPosts();
    registerHooks();
    registerGenerate();
}, 0), true);

} // namespace

} // namespace GCode
