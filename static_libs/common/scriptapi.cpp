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
#include "scriptapi.h"

#include "helpregistry.h"
#include "paths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJSValueIterator>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QRegularExpression>
#include <algorithm>
#include <ranges>

using namespace Qt::Literals;
namespace r = std::ranges;

namespace ScriptApi {

namespace {

// То, что есть в самом языке: только нужное в скриптах программы.
const std::map<QString, QList<Member>>& builtins() {
    static const auto types = [] {
        Kind kind;
        kind.add(u"Array"_s, {u"length number"_s, u"push() number"_s, u"pop() T"_s, u"shift() T"_s, u"unshift() number"_s, u"slice() T[]"_s, u"splice() T[]"_s, u"concat() T[]"_s, u"reverse() T[]"_s, u"join() string"_s, u"indexOf() number"_s, u"lastIndexOf() number"_s, u"includes() bool"_s, u"forEach(T) void"_s, u"map(T) R[]"_s, u"filter(T) T[]"_s, u"find(T) T"_s, u"findIndex(T) number"_s, u"some(T) bool"_s, u"every(T) bool"_s, u"sort(T) T[]"_s, u"reduce(any) any"_s});
        kind.add(u"string"_s, {u"length number"_s, u"charAt() string"_s, u"charCodeAt() number"_s, u"indexOf() number"_s, u"lastIndexOf() number"_s, u"includes() bool"_s, u"startsWith() bool"_s, u"endsWith() bool"_s, u"replace() string"_s, u"split() string[]"_s, u"substring() string"_s, u"slice() string"_s, u"toLowerCase() string"_s, u"toUpperCase() string"_s, u"trim() string"_s, u"match() string[]"_s, u"padStart() string"_s, u"padEnd() string"_s, u"repeat() string"_s});
        kind.add(u"number"_s, {u"toFixed() string"_s, u"toPrecision() string"_s, u"toString() string"_s});
        kind.add(u"Math"_s, {u"PI number"_s, u"E number"_s, u"SQRT2 number"_s, u"abs() number"_s, u"ceil() number"_s, u"floor() number"_s, u"round() number"_s, u"trunc() number"_s, u"sign() number"_s, u"min() number"_s, u"max() number"_s, u"sqrt() number"_s, u"hypot() number"_s, u"pow() number"_s, u"exp() number"_s, u"log() number"_s, u"sin() number"_s, u"cos() number"_s, u"tan() number"_s, u"asin() number"_s, u"acos() number"_s, u"atan() number"_s, u"atan2() number"_s, u"random() number"_s});
        kind.add(u"Object"_s, {u"keys() string[]"_s, u"values() any[]"_s, u"assign() any"_s});
        kind.add(u"JSON"_s, {u"stringify() string"_s, u"parse() any"_s});
        kind.add(u"console"_s, {u"log() void"_s, u"warn() void"_s, u"error() void"_s});
        static const std::map<QString, QString> parameters{
            {u"push"_s,         u"push(value, …)"_s                     },
            {u"unshift"_s,      u"unshift(value, …)"_s                  },
            {u"slice"_s,        u"slice(begin, end)"_s                  },
            {u"splice"_s,       u"splice(start, count, value, …)"_s     },
            {u"concat"_s,       u"concat(array)"_s                      },
            {u"join"_s,         u"join(separator)"_s                    },
            {u"indexOf"_s,      u"indexOf(value, from)"_s               },
            {u"lastIndexOf"_s,  u"lastIndexOf(value)"_s                 },
            {u"includes"_s,     u"includes(value)"_s                    },
            {u"forEach"_s,      u"forEach(function (value, index) …)"_s },
            {u"map"_s,          u"map(function (value, index) …)"_s     },
            {u"filter"_s,       u"filter(function (value, index) …)"_s  },
            {u"find"_s,         u"find(function (value, index) …)"_s    },
            {u"findIndex"_s,    u"findIndex(function (value, index) …)"_s},
            {u"some"_s,         u"some(function (value, index) …)"_s    },
            {u"every"_s,        u"every(function (value, index) …)"_s   },
            {u"sort"_s,         u"sort(function (a, b) …)"_s            },
            {u"reduce"_s,       u"reduce(function (sum, value) …, start)"_s},
            {u"charAt"_s,       u"charAt(index)"_s                      },
            {u"charCodeAt"_s,   u"charCodeAt(index)"_s                  },
            {u"startsWith"_s,   u"startsWith(text)"_s                   },
            {u"endsWith"_s,     u"endsWith(text)"_s                     },
            {u"replace"_s,      u"replace(what, with)"_s                },
            {u"split"_s,        u"split(separator)"_s                   },
            {u"substring"_s,    u"substring(begin, end)"_s              },
            {u"match"_s,        u"match(expression)"_s                  },
            {u"padStart"_s,     u"padStart(length, fill)"_s             },
            {u"padEnd"_s,       u"padEnd(length, fill)"_s               },
            {u"repeat"_s,       u"repeat(count)"_s                      },
            {u"toFixed"_s,      u"toFixed(digits)"_s                    },
            {u"toPrecision"_s,  u"toPrecision(digits)"_s                },
            {u"min"_s,          u"min(a, b, …)"_s                       },
            {u"max"_s,          u"max(a, b, …)"_s                       },
            {u"hypot"_s,        u"hypot(x, y)"_s                        },
            {u"pow"_s,          u"pow(x, power)"_s                      },
            {u"atan2"_s,        u"atan2(y, x)"_s                        },
            {u"keys"_s,         u"keys(object)"_s                       },
            {u"values"_s,       u"values(object)"_s                     },
            {u"assign"_s,       u"assign(target, source)"_s             },
            {u"stringify"_s,    u"stringify(value)"_s                   },
            {u"parse"_s,        u"parse(text)"_s                        },
            {u"log"_s,          u"log(value, …)"_s                      },
            {u"warn"_s,         u"warn(value, …)"_s                     },
            {u"error"_s,        u"error(value, …)"_s                    },
        };
        static const QSet<QString> none{u"pop"_s, u"shift"_s, u"reverse"_s, u"toLowerCase"_s, u"toUpperCase"_s, u"trim"_s, u"toString"_s, u"random"_s};
        for(auto& [type, list]: kind.types)
            for(Member& member: list) {
                if(!member.function) continue;
                const auto found = parameters.find(member.name);
                // У Math.log -- число, а не то, что у console.log.
                if(found != parameters.end() && !(type == u"Math" && member.name == u"log")) member.signature = found->second;
                else member.signature = member.name + (none.contains(member.name) ? u"()"_s : u"(x)"_s);
            }
        return kind.types;
    }();
    return types;
}

QList<Member> builtinGlobals() {
    return {
        {u"Math"_s, u"Math"_s}, {u"Object"_s, u"Object"_s}, {u"JSON"_s, u"JSON"_s}, {u"console"_s, u"console"_s},
        {u"parseFloat"_s, u"number"_s, true, {}, u"parseFloat(text)"_s}, {u"parseInt"_s, u"number"_s, true, {}, u"parseInt(text, base)"_s},
        {u"isNaN"_s, u"bool"_s, true, {}, u"isNaN(value)"_s}, {u"isFinite"_s, u"bool"_s, true, {}, u"isFinite(value)"_s},
        {u"String"_s, u"string"_s, true, {}, u"String(value)"_s}, {u"Number"_s, u"number"_s, true, {}, u"Number(value)"_s},
        {u"NaN"_s, u"number"_s}, {u"Infinity"_s, u"number"_s},
    };
}

const QStringList keywords{u"break"_s, u"case"_s, u"catch"_s, u"const"_s, u"continue"_s, u"default"_s, u"delete"_s, u"do"_s, u"else"_s, u"false"_s, u"finally"_s, u"for"_s, u"function"_s, u"if"_s, u"in"_s, u"instanceof"_s, u"let"_s, u"new"_s, u"null"_s, u"of"_s, u"return"_s, u"switch"_s, u"this"_s, u"throw"_s, u"true"_s, u"try"_s, u"typeof"_s, u"undefined"_s, u"var"_s, u"while"_s};

////////////////////////////////////////////////////////////////////////////////
// Пояснения из справки

struct Doc {
    QString signature;
    QString text;
    QString topic; // раздел справки
};
using Docs = std::map<QString, std::map<QString, Doc>>; // тип -> член; «» -- сам тип

std::map<QString, Docs>& docsCache() {
    static std::map<QString, Docs> cache;
    return cache;
}

// Разметка -- в простой текст.
QString plain(QString text) {
    static const QRegularExpression link{uR"(\[([^\]]*)\]\([^)]*\))"_s};
    text.replace(link, u"\\1"_s);
    text.replace(u"**"_s, QString{}).replace(u'`', QString{}).replace(u"\\|"_s, u"|"_s);
    return text.trimmed();
}

// page -- «help:модуль/страница.md».
void parseDocs(const QString& markdown, const QString& page, Docs& docs) {
    // «Tp, tp.tool: TpTool» -- члены Tp, а записанные как tp.tool.… -- TpTool.
    static const QRegularExpression marker{uR"(^\s*<!--\s*script-api:\s*(\S.*\S)\s*-->\s*$)"_s};
    static const QRegularExpression code{u"`([^`]+)`"_s};
    static const QRegularExpression name{uR"(^(?:([\w.]+)\.)?([A-Za-z_]\w*)\s*(\(.*\))?$)"_s};
    QString type, own, topic = page;
    std::map<QString, QString> prefixes;
    // Подробности функции -- раздел с её подписью: «### offset(delta)».
    std::map<QString, QString> details;
    auto described = [&](const QString& type) { docs[type].try_emplace(QString{}, Doc{.text = {}, .topic = topic}); };
    for(const QString& line: markdown.split(u'\n')) {
        if(const auto match = marker.match(line); match.hasMatch()) {
            prefixes.clear();
            for(const QString& item: match.captured(1).split(u','))
                if(const qsizetype colon = item.indexOf(u':'); colon < 0) type = item.trimmed();
                else prefixes[item.first(colon).trimmed()] = item.sliced(colon + 1).trimmed();
            described(type);
            for(const auto& [prefix, special]: prefixes) described(special);
            if(own.isEmpty()) own = type;
            continue;
        }
        if(line.startsWith(u'#')) {
            type.clear();
            const QString title = line.sliced(line.indexOf(u' ') + 1).trimmed();
            topic = line.startsWith(u"# ") ? page : page + u'#' + Help::headingAnchor(title);
            if(const auto parts = name.match(title); line.startsWith(u"### ") && parts.hasMatch() && !parts.captured(3).isEmpty()) details[parts.captured(2)] = topic;
        }
        if(type.isEmpty()) continue;
        QString head, text;
        if(line.startsWith(u'|')) {
            // Черта внутри кода столбцов не делит.
            QStringList cells{QString{}};
            bool inCode{};
            for(qsizetype i = 1; i < line.size(); ++i) {
                const QChar c = line[i];
                if(c == u'`') inCode = !inCode;
                if(c == u'|' && !inCode && line[i - 1] != u'\\') cells << QString{};
                else cells.back() += c;
            }
            if(cells.size() < 2) continue;
            head = cells[0];
            text = cells[1];
        } else if(line.startsWith(u"- ")) {
            const qsizetype dash = line.indexOf(u" — ");
            if(dash < 0) continue;
            head = line.sliced(2, dash - 2);
            text = line.sliced(dash + 3);
        } else {
            continue;
        }
        for(const auto& match: code.globalMatch(head)) {
            QString signature = match.captured(1);
            signature.remove(u'\\');
            if(const qsizetype assign = signature.indexOf(u" = "); signature.startsWith(u"var ") && assign > 0) signature = signature.sliced(assign + 3);
            const auto parts = name.match(signature);
            if(!parts.hasMatch()) continue;
            const auto special = prefixes.find(parts.captured(1));
            docs[special == prefixes.end() ? type : special->second].try_emplace(parts.captured(2), Doc{parts.captured(2) + parts.captured(3), plain(text), topic});
        }
    }
    if(const auto members = docs.find(own); members != docs.end())
        for(const auto& [name, where]: details)
            if(const auto doc = members->second.find(name); doc != members->second.end()) doc->second.topic = where;
}

const Docs& docsOf(const Kind& kind) {
    auto& cache = docsCache();
    auto& registry = Help::Registry::instance();
    const QString key = registry.language() + u'/' + kind.id;
    if(const auto found = cache.find(key); found != cache.end()) return found->second;
    Docs docs;
    for(const QString& topic: kind.pages) {
        const QString address = topic.sliced(topic.indexOf(u':') + 1);
        const auto* module = registry.module(address.section(u'/', 0, 0));
        if(!module) continue;
        if(QFile file{registry.pageFile(*module, address.section(u'/', 1))}; file.open(QFile::ReadOnly))
            parseDocs(QString::fromUtf8(file.readAll()), topic.section(u'#', 0, 0), docs);
    }
    return cache.emplace(key, std::move(docs)).first->second;
}

const Doc* findDoc(const Kind& kind, const QString& type, const QString& name) {
    const Docs& docs = docsOf(kind);
    if(const auto own = docs.find(type); own != docs.end())
        if(const auto found = own->second.find(name); found != own->second.end()) return &found->second;
    const auto parent = kind.parents.find(type);
    return parent == kind.parents.end() ? nullptr : findDoc(kind, parent->second, name);
}

using Provider = std::pair<int, std::function<void()>>;
std::vector<Provider>& providers() {
    static std::vector<Provider> list;
    return list;
}

std::vector<std::unique_ptr<Kind>>& registered() {
    static std::vector<std::unique_ptr<Kind>> kinds;
    if(!providers().empty()) {
        auto waiting = std::exchange(providers(), {});
        r::stable_sort(waiting, {}, &Provider::first);
        for(const auto& [order, provider]: waiting) provider();
    }
    return kinds;
}

QString scriptType(QMetaType type) {
    switch(type.id()) {
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Int  : return u"number"_s;
    case QMetaType::Bool : return u"bool"_s;
    case QMetaType::QString: return u"string"_s;
    case QMetaType::QStringList: return u"string[]"_s;
    case QMetaType::Void : return u"void"_s;
    default              : return u"any"_s;
    }
}

} // namespace

void Kind::add(const QString& type, const QStringList& list) {
    for(const QString& line: list) {
        Member member;
        member.name = line.section(u' ', 0, 0);
        member.type = line.section(u' ', 1);
        if(const qsizetype open = member.name.indexOf(u'('); open > 0) {
            member.function = true;
            member.argument = member.name.sliced(open + 1).chopped(1);
            member.name.truncate(open);
        }
        auto& members = types[type];
        // Уточнение к уже известному -- на его место.
        if(const auto old = r::find(members, member.name, &Member::name); old != members.end()) *old = member;
        else members << member;
    }
}

void Kind::addObject(const QString& type, const QMetaObject& object, const std::map<QString, QString>& known) {
    auto typeOf = [&known](const QString& name, QMetaType type) {
        const auto found = known.find(name);
        return found == known.end() ? scriptType(type) : found->second;
    };
    auto& members = types[type];
    for(int i = object.propertyOffset(); i < object.propertyCount(); ++i) {
        const QMetaProperty property = object.property(i);
        const QString name = QString::fromLatin1(property.name());
        members << Member{.name = name, .type = typeOf(name, property.metaType())};
    }
    for(int i = object.methodOffset(); i < object.methodCount(); ++i) {
        const QMetaMethod method = object.method(i);
        const QString name = QString::fromLatin1(method.name());
        // Умолчания moc показывает отдельными методами покороче.
        if(method.methodType() != QMetaMethod::Method || r::contains(members, name, &Member::name)) continue;
        QStringList parameters;
        for(const QByteArray& parameter: method.parameterNames()) parameters << QString::fromLatin1(parameter);
        members << Member{.name = name, .type = typeOf(name, method.returnMetaType()), .function = true, .signature = name + u'(' + parameters.join(u", "_s) + u')'};
    }
}

void Kind::addFields(const QString& type, const QJSValue& object) {
    // Ловушки на месте убранных имён (trapRemoved) -- не поля.
    auto gone = [](const QJSValue& owner, const QString& name) {
        return r::contains(removed(), name, &Removed::name) && !owner.property(u"propertyIsEnumerable"_s).callWithInstance(owner, {name}).toBool();
    };
    auto nested = [this, &type, &gone](const QString& name, const QJSValue& value) -> QString {
        QStringList fields;
        for(QJSValueIterator it{value}; it.next();)
            if(!gone(value, it.name())) fields << it.name();
        fields.sort();
        for(const auto& [known, members]: types) {
            QStringList names;
            for(const Member& member: members) names << member.name;
            names.sort();
            if(names == fields) return known;
        }
        addFields(type + u'.' + name, value);
        return type + u'.' + name;
    };
    QStringList list;
    for(QJSValueIterator it{object}; it.next();) {
        const QString name = it.name();
        if(gone(object, name)) continue;
        const QJSValue value = it.value();
        if(value.isCallable()) list << name + u"() any"_s;
        else if(value.isNumber()) list << name + u" number"_s;
        else if(value.isBool()) list << name + u" bool"_s;
        else if(value.isString()) list << name + u" string"_s;
        else if(value.isArray() || value.hasProperty(u"length"_s)) { // и список из C++
            const QJSValue first = value.property(0);
            list << name + u' ' + (first.isObject() ? nested(name, first) : first.isBool() ? u"bool"_s : first.isNumber() ? u"number"_s : u"any"_s) + u"[]"_s;
        } else if(value.isObject()) {
            list << name + u' ' + nested(name, value);
        } else list << name + u" any"_s;
    }
    add(type, list);
}

void provide(std::function<void()> provider, int order) { providers().emplace_back(order, std::move(provider)); }

Kind& add(Kind kind) { return *registered().emplace_back(std::make_unique<Kind>(std::move(kind))); }

const std::vector<std::unique_ptr<Kind>>& kinds() { return registered(); }

Kind* kind(const QString& id) {
    for(const auto& kind: registered())
        if(kind->id == id) return kind.get();
    return nullptr;
}

const Kind* kindOf(const QString& path) {
    const QString dir = QDir{Paths::scripts()}.relativeFilePath(QFileInfo{path}.path());
    const Kind* best{};
    for(const auto& kind: registered()) {
        const bool fits = kind->dir.isEmpty() ? dir == u"." : dir == kind->dir || dir.startsWith(kind->dir + u'/');
        if(fits && (!best || kind->dir.size() > best->dir.size())) best = kind.get();
    }
    return best;
}

QList<Member> members(const Kind& kind, const QString& type) {
    const bool list = type.endsWith(u"[]");
    const QString owner = list ? u"Array"_s : type;
    const auto special = kind.items.find(type);
    const QString item = list ? type.chopped(2) : special == kind.items.end() ? QString{} : special->second;
    QList<Member> members;
    if(const auto own = kind.types.find(owner); own != kind.types.end()) {
        members = own->second;
        const auto bases = kind.bases.find(owner);
        for(Member& member: members) {
            const Doc* doc = findDoc(kind, owner, member.name);
            QString signature = doc ? doc->signature : QString{};
            if(!doc && bases != kind.bases.end())
                for(const QString& base: bases->second) {
                    if(doc = findDoc(kind, base, member.name); !doc) continue;
                    // offset(delta) -> offset(region, delta)
                    signature = doc->signature;
                    const qsizetype open = signature.indexOf(u'(') + 1;
                    if(open > 0) signature.insert(open, base.toLower() + (signature.sliced(open).startsWith(u')') ? QString{} : u", "_s));
                    break;
                }
            if(!doc) continue;
            member.topic = doc->topic;
            if(member.text.isEmpty()) member.text = doc->text;
            if(member.function && signature.contains(u'(')) member.signature = signature;
        }
        // Массив со своими полями -- всё же массив.
        if(!item.isEmpty()) members << ScriptApi::members(kind, item + u"[]"_s);
    } else if(const auto language = builtins().find(owner); language != builtins().end()) {
        members = language->second;
        for(Member& member: members)
            for(QString* text: {&member.type, &member.argument}) {
                if(*text == u"T") *text = item.isEmpty() ? u"any"_s : item;
                if(*text == u"T[]") *text = type;
            }
    }
    for(Member& member: members)
        if(member.signature.isEmpty()) member.signature = member.name + (member.function ? u"()"_s : QString{});
    return members;
}

QString topicOf(const Kind& kind, const QString& type) {
    const Doc* doc = findDoc(kind, type, {});
    if(!doc) return {};
    // О самом типе -- вся его страница, а не первая таблица на ней.
    const QString page = doc->topic.section(u'#', 0, 0);
    return page.endsWith(u'/' + type.toLower() + u".md") ? page : doc->topic;
}

QStringList problems(const Kind& kind) {
    static const QStringList obvious{u"x"_s, u"y"_s, u"width"_s, u"height"_s, u"left"_s, u"right"_s, u"top"_s, u"bottom"_s};
    QStringList problems;
    const Docs& docs = docsOf(kind);
    for(const auto& [type, list]: kind.types)
        for(const QList<Member> described = members(kind, type); const Member& own: list)
            if(const auto member = r::find(described, own.name, &Member::name); member->text.isEmpty() && !obvious.contains(own.name)) problems << kind.id + u": no description of "_s + type + u'.' + own.name;
    // Страница одна на все виды скриптов: лишнее -- то, чего нет ни у одного.
    auto exists = [](const QString& type, const QString& name) {
        return r::any_of(registered(), [&](const auto& kind) {
            const auto own = kind->types.find(type);
            return own != kind->types.end() && (name.isEmpty() || r::contains(own->second, name, &Member::name));
        });
    };
    for(const auto& [type, list]: docs)
        for(const auto& [name, doc]: list)
            if(type != u"Common" && !exists(type, name)) problems << kind.id + u": the help describes "_s + type + u'.' + name + u", but there is no such thing"_s;
    return problems;
}

////////////////////////////////////////////////////////////////////////////////
// Убранное

const std::vector<Removed>& removed() {
    // Та же таблица -- в справке, help:scripting/renames.md: их сверяет gui_scriptapi.
    static const std::vector<Removed> list{
        {u"Tool"_s, u"tool"_s, u"lenght"_s, u"tool.length"_s},
        {u"Tool"_s, u"tool"_s, u"stepover"_s, u"tool.stepOver"_s},
        {u"Tool"_s, u"tool"_s, u"oneTurnCut"_s, u"tool.feedPerTurn"_s},
        {u"Properties"_s, u"properties"_s, u"clearence"_s, u"properties.clearance"_s},
        {u"Properties"_s, u"properties"_s, u"tailing"_s, u"properties.tiling"_s},
        {u"File"_s, u"file"_s, u"toolDiameter"_s, u"file.tool.diameter"_s},
        {u"File"_s, u"file"_s, u"toolLength"_s, u"file.tool.length"_s},
        {u"File"_s, u"file"_s, u"toolOneTurnCut"_s, u"file.tool.feedPerTurn"_s},
        {u"File"_s, u"file"_s, u"savePathLines"_s, u"file.pathLines(path, depth)"_s},
        {u"Bridges"_s, u"ext"_s, u"lines"_s, u"file.pathLines(path, depth)"_s},
        {u"Bridges"_s, u"ext"_s, u"reverse"_s, u"path.reversed()"_s},
        {u"Bridges"_s, u"ext"_s, u"perimeter"_s, u"path.length"_s},
        {u"Path"_s, u"path"_s, u"0"_s, u"path.points[0]"_s},
        {u"Path"_s, u"path"_s, u"perimeter"_s, u"path.length"_s},
        {u"Point"_s, u"point"_s, u"cx"_s, u"geo.arcCenter(a, b)"_s},
        {u"Point"_s, u"point"_s, u"cy"_s, u"geo.arcCenter(a, b)"_s},
        {u"Point"_s, u"point"_s, u"type"_s, u"point.bulge"_s},
        {u"Region"_s, u"region"_s, u"union"_s, u"region.unite(other)"_s},
        {u"Lines"_s, u"lines"_s, u"reverse"_s, u"lines.reversed()"_s},
        {u"Lines"_s, u"lines"_s, u"clip"_s, u"lines.subtract(region), lines.intersect(region)"_s},
        {u"Tp"_s, u"tp"_s, u"toolDiameter"_s, u"tp.tool.diameter"_s},
        {u"Tp"_s, u"tp"_s, u"convent"_s, u"tp.direction"_s},
        {u"Tp"_s, u"tp"_s, u"region"_s, u"geo.region(paths)"_s},
        {u"Tp"_s, u"tp"_s, u"lines"_s, u"geo.lines(paths)"_s},
        {u"Tp"_s, u"tp"_s, u"join"_s, u"geo.unite(regions)"_s},
        {u"Tp"_s, u"tp"_s, u"unite"_s, u"geo.unite(a, b)"_s},
        {u"Tp"_s, u"tp"_s, u"subtract"_s, u"geo.subtract(a, b)"_s},
        {u"Tp"_s, u"tp"_s, u"intersect"_s, u"geo.intersect(a, b)"_s},
        {u"Tp"_s, u"tp"_s, u"polar"_s, u"geo.polar(radius, deg)"_s},
        {u"Tp"_s, u"tp"_s, u"bulge"_s, u"geo.bulge(x1, y1, x2, y2, cx, cy, ccw)"_s},
        {u"Tp"_s, u"tp"_s, u"deg2rad"_s, u"geo.deg2rad(deg)"_s},
        {u"Tp"_s, u"tp"_s, u"rad2deg"_s, u"geo.rad2deg(rad)"_s},
        {u"Shape"_s, u"sh"_s, u"polar"_s, u"geo.polar(radius, deg)"_s},
        {u"Shape"_s, u"sh"_s, u"bulge"_s, u"geo.bulge(x1, y1, x2, y2, cx, cy, ccw)"_s},
        {u"Shape"_s, u"sh"_s, u"deg2rad"_s, u"geo.deg2rad(deg)"_s},
        {u"Shape"_s, u"sh"_s, u"rad2deg"_s, u"geo.rad2deg(rad)"_s},
        {u"Script"_s, u"var"_s, u"params"_s, u"var options"_s},
    };
    return list;
}

QString removedTopic(const QString& type, const QString& name) {
    return isRemoved(type, name) ? u"help:scripting/renames.md"_s : QString{};
}

bool isRemoved(const QString& type, const QString& name) {
    return r::any_of(removed(), [&](const Removed& item) { return item.type == type && item.name == name; });
}

void trapRemoved(QJSEngine& engine, const QJSValue& object, const QString& type) {
    const QJSValue trap = engine.evaluate(uR"js((function (object, name, text) {
        Object.defineProperty(object, name, { configurable: true, enumerable: false, get: function () { throw new Error(text); } });
    }))js"_s, Prelude);
    for(const Removed& item: removed()) {
        if(item.type != type) continue;
        const QString old = item.object + (item.name == u"0" ? u"[0]"_s : u'.' + item.name);
        const QJSValue set = trap.call({object, QJSValue{item.name}, QJSValue{QString{old + u" is gone, use "_s + item.now}}});
        if(set.isError()) qWarning().noquote() << "ScriptApi:" << old << set.toString();
    }
}

QString errorText(const QJSValue& error, const QString& file) {
    int line = error.property(u"lineNumber"_s).toInt();
    QString name = file;
    for(const QString& frame: error.property(u"stack"_s).toString().split(u'\n')) { // имя@файл:строка
        const qsizetype at = frame.lastIndexOf(u'@'), colon = frame.lastIndexOf(u':');
        if(at < 0 || colon < at) continue;
        QString source = frame.sliced(at + 1, colon - at - 1);
        if(source.startsWith(u"file:")) source.remove(0, 5); // так движок пишет имя у замыканий
        if(source == Prelude) continue;
        line = frame.sliced(colon + 1).toInt();
        if(!source.isEmpty()) name = QFileInfo{source}.fileName(); // бывает и common_gcode.js
        break;
    }
    return name + (line > 0 ? u':' + QString::number(line) : QString{}) + u": "_s + error.toString();
}

////////////////////////////////////////////////////////////////////////////////
// Разбор текста

namespace {

struct Token {
    enum Type {
        Name,
        Number,
        String,
        Regexp,
        Mark, // знаки: по одному, кроме => ... && || ++ -- и сравнений
    };
    Type type;
    int begin, end;
    int pair{-1};  // у скобок -- номер парной
    bool newLine{}; // первый в своей строке
};

struct Function {
    QString name;
    QStringList parameters;
    int first{};       // лексема, с которой начинается
    int begin{}, end{}; // тело: лексемы [begin, end)
    bool block{};      // тело в фигурных скобках
};

struct Variable {
    QString name;
    int at{};           // лексема имени
    int begin{}, end{}; // начальное значение
    bool each{};        // for(... of ...): значение -- массив
    int function{-1};   // чья; -1 -- глобальная
};

} // namespace

struct Script::Impl {
    const Kind& kind;
    QString text;
    std::vector<Token> tokens;
    std::vector<std::pair<int, int>> silent; // комментарии и строки: подсказывать нечего
    std::vector<Function> functions;
    std::vector<Variable> variables;
    mutable std::map<QString, QList<Member>> local; // типы объектов, описанных в самом скрипте
    QList<Member> commonFunctions;
    mutable int depth{};

    Impl(const Kind& kind, const QString& text, const QString& common)
        : kind{kind}
        , text{text} {
        tokenize();
        findFunctions();
        findVariables();
        if(!common.isEmpty()) readCommon(common);
        readOptions();
    }

    QStringView view(const Token& token) const { return QStringView{text}.sliced(token.begin, token.end - token.begin); }
    QStringView at(int token) const { return token < 0 || token >= int(tokens.size()) ? QStringView{} : view(tokens[token]); }
    bool isName(int token) const { return token >= 0 && token < int(tokens.size()) && tokens[token].type == Token::Name && !keywords.contains(at(token)); }

    void tokenize() {
        const int size = int(text.size());
        auto namePart = [](QChar c) { return c.isLetterOrNumber() || c == u'_' || c == u'$'; };
        bool newLine = true;
        std::vector<int> open;
        for(int i{}; i < size;) {
            const QChar c = text[i];
            const QChar next = i + 1 < size ? text[i + 1] : QChar{};
            if(c == u'\n') newLine = true;
            if(c.isSpace()) {
                ++i;
                continue;
            }
            int end = i + 1;
            if(c == u'/' && next == u'/') {
                while(end < size && text[end] != u'\n') ++end;
                silent.emplace_back(i, end + 1); // и в конце строки -- ещё комментарий
                i = end;
                continue;
            }
            if(c == u'/' && next == u'*') {
                const qsizetype close = text.indexOf(u"*/", i + 2);
                end = close < 0 ? size : int(close) + 2;
                silent.emplace_back(i, end);
                i = end;
                continue;
            }
            Token token{Token::Mark, i, end};
            token.newLine = std::exchange(newLine, false);
            const bool afterValue = !tokens.empty() && [&] {
                const QStringView last = view(tokens.back());
                if(tokens.back().type == Token::Mark) return last == u")" || last == u"]" || last == u"}";
                return tokens.back().type != Token::Name || !(last == u"return" || last == u"typeof" || last == u"case" || last == u"in" || last == u"of");
            }();
            if(namePart(c) && !c.isDigit()) {
                token.type = Token::Name;
                while(end < size && namePart(text[end])) ++end;
            } else if(c.isDigit() || (c == u'.' && next.isDigit())) {
                token.type = Token::Number;
                while(end < size && (namePart(text[end]) || text[end] == u'.' || ((text[end] == u'-' || text[end] == u'+') && text[end - 1].toLower() == u'e'))) ++end;
            } else if(c == u'"' || c == u'\'' || c == u'`') {
                token.type = Token::String;
                for(; end < size && text[end] != c && (c == u'`' || text[end] != u'\n'); ++end)
                    if(text[end] == u'\\') ++end;
                end = std::min(end + 1, size);
                silent.emplace_back(i, end);
            } else if(c == u'/' && !afterValue) {
                token.type = Token::Regexp;
                for(bool set{}; end < size && text[end] != u'\n' && (set || text[end] != u'/'); ++end) {
                    if(text[end] == u'\\') ++end;
                    else if(text[end] == u'[') set = true;
                    else if(text[end] == u']') set = false;
                }
                end = std::min(end + 1, size);
                while(end < size && text[end].isLetter()) ++end;
                silent.emplace_back(i, end);
            } else {
                static const QStringList marks{u"==="_s, u"!=="_s, u"..."_s, u"=>"_s, u"=="_s, u"!="_s, u"<="_s, u">="_s, u"&&"_s, u"||"_s, u"++"_s, u"--"_s, u"+="_s, u"-="_s, u"*="_s, u"/="_s};
                for(const QString& mark: marks)
                    if(QStringView{text}.sliced(i).startsWith(mark)) {
                        end = i + int(mark.size());
                        break;
                    }
            }
            token.end = end;
            const int number = int(tokens.size());
            tokens.push_back(token);
            if(c == u'(' || c == u'[' || c == u'{') {
                if(token.type == Token::Mark) open.push_back(number);
            } else if((c == u')' || c == u']' || c == u'}') && token.type == Token::Mark && !open.empty()) {
                // Недописанное: незакрытые внутренние скобки пропускаем до своей.
                const QChar mate = c == u')' ? u'(' : c == u']' ? u'[' : u'{';
                int level = int(open.size()) - 1;
                while(level >= 0 && text[tokens[open[level]].begin] != mate) --level;
                if(level >= 0) {
                    tokens[open[level]].pair = number;
                    tokens[number].pair = open[level];
                    open.resize(level);
                }
            }
            i = end;
        }
        for(int number: open) tokens[number].pair = int(tokens.size()); // до конца текста
    }

    void findFunctions() {
        const int count = int(tokens.size());
        auto parameters = [&](int open, int close) {
            QStringList names;
            for(int i = open + 1; i < close && i < count; ++i) {
                if(isName(i) && (i == open + 1 || at(i - 1) == u"," || at(i - 1) == u"...")) names << at(i).toString();
                if(tokens[i].pair > i) i = tokens[i].pair;
            }
            return names;
        };
        auto body = [&](Function& function, int at) { // тело начинается с этой лексемы
            if(at < count && this->at(at) == u"{" && tokens[at].pair > at) {
                function.begin = at + 1;
                function.end = tokens[at].pair;
                function.block = true;
                return true;
            }
            return false;
        };
        for(int i{}; i < count; ++i) {
            Function function{.name = {}, .parameters = {}, .first = i};
            if(at(i) == u"function" && tokens[i].type == Token::Name) {
                int open = i + 1;
                if(isName(open)) function.name = at(open++).toString();
                else if(at(i - 1) == u":" || at(i - 1) == u"=") function.name = at(i - 2).toString(); // header: function(ctx)
                if(at(open) != u"(" || tokens[open].pair < 0) continue;
                function.parameters = parameters(open, tokens[open].pair);
                if(body(function, tokens[open].pair + 1)) functions.push_back(function);
            } else if(at(i) == u"=>") {
                if(at(i - 1) == u")" && tokens[i - 1].pair >= 0) {
                    function.first = tokens[i - 1].pair;
                    function.parameters = parameters(function.first, i - 1);
                } else if(isName(i - 1)) {
                    function.first = i - 1;
                    function.parameters = {at(i - 1).toString()};
                } else continue;
                if(at(function.first - 1) == u"=" || at(function.first - 1) == u":") function.name = at(function.first - 2).toString();
                if(!body(function, i + 1)) {
                    function.begin = i + 1;
                    function.end = expressionEnd(i + 1);
                }
                functions.push_back(function);
            } else if(isName(i) && at(i + 1) == u"(" && (at(i - 1) == u"{" || at(i - 1) == u",") && tokens[i + 1].pair > 0 && tokens[i + 1].pair < count) {
                // header(ctx) { ... } внутри объекта
                function.name = at(i).toString();
                function.parameters = parameters(i + 1, tokens[i + 1].pair);
                if(at(tokens[i + 1].pair + 1) == u"{" && body(function, tokens[i + 1].pair + 1)) functions.push_back(function);
            }
        }
    }

    // Где кончается выражение, начатое этой лексемой.
    int expressionEnd(int i) const {
        const int count = int(tokens.size());
        const int first = i;
        for(; i < count; ++i) {
            const QStringView word = at(i);
            if(word == u"," || word == u";" || word == u")" || word == u"]" || word == u"}") break;
            if(tokens[i].newLine && i > first && tokens[i].type == Token::Name) {
                // Новая строка со слова после законченного значения -- новое предложение.
                const Token& last = tokens[i - 1];
                const QStringView mark = view(last);
                if(last.type != Token::Mark || mark == u")" || mark == u"]" || mark == u"}") break;
            }
            if(tokens[i].pair > i) i = tokens[i].pair;
        }
        return std::min(i, count);
    }

    // Функция, внутри которой лексема; самая внутренняя.
    // place -- это место перед лексемой: перед закрывающей скобкой ещё внутри.
    int functionAt(int token, bool place = false) const {
        int best = -1;
        for(int i{}; i < int(functions.size()); ++i)
            if(functions[i].begin <= token && token < functions[i].end + place && (best < 0 || functions[i].begin >= functions[best].begin)) best = i;
        return best;
    }
    int outer(int function) const { return functionAt(functions[function].first); }

    void findVariables() {
        for(int i{}; i < int(tokens.size()); ++i) {
            const QStringView word = at(i);
            if(tokens[i].type != Token::Name || !(word == u"var" || word == u"let" || word == u"const")) continue;
            for(int name = i + 1; isName(name);) {
                Variable variable{.name = at(name).toString(), .at = name};
                variable.function = functionAt(name);
                int next = name + 1;
                if(at(next) == u"=") {
                    variable.begin = next + 1;
                    next = variable.end = expressionEnd(next + 1);
                } else if(at(next) == u"of") {
                    variable.begin = next + 1;
                    next = variable.end = expressionEnd(next + 1);
                    variable.each = true;
                }
                variables.push_back(variable);
                if(at(next) != u",") break;
                name = next + 1;
            }
        }
    }

    // Функции общего файла: имя, параметры и строки комментария над ними.
    void readCommon(const QString& common) {
        static const QRegularExpression declaration{uR"(^((?://.*\n)*)function\s+(\w+)\s*\(([^)]*)\))"_s, QRegularExpression::MultilineOption};
        for(const auto& match: declaration.globalMatch(common)) {
            QStringList comment = match.captured(1).split(u'\n', Qt::SkipEmptyParts);
            for(QString& line: comment) line = line.sliced(2).trimmed();
            comment.removeIf([](const QString& line) { return line.startsWith(u"---"); });
            commonFunctions << Member{.name = match.captured(2), .type = u"any"_s, .function = true, .signature = match.captured(2) + u'(' + match.captured(3) + u')', .text = comment.join(u' ')};
            // Пояснение на языке справки лучше комментария в файле.
            if(const Doc* doc = findDoc(kind, u"Common"_s, match.captured(2))) commonFunctions.back().text = doc->text, commonFunctions.back().topic = doc->topic;
        }
    }

    QString stringAt(int token) const {
        const QStringView word = at(token);
        return word.size() < 2 ? QString{} : word.sliced(1).chopped(1).toString();
    }

    // Свои параметры скрипта: список options. Становятся членами типа Params.
    void readOptions() {
        const QString language = Help::Registry::instance().language();
        // Подпись: строка или { en: "…", ru: "…" }.
        auto label = [&](int from, int to, const QString& field) -> QString {
            for(int i = from; i + 2 < to; ++i) {
                if(at(i) == u"{" && i > from && tokens[i].pair > i && at(i - 1) != u":") i = tokens[i].pair;
                if(at(i) != field || at(i + 1) != u":") continue;
                if(tokens[i + 2].type == Token::String) return stringAt(i + 2);
                if(at(i + 2) != u"{") return {};
                QString any;
                for(int k = i + 3; k < tokens[i + 2].pair && k + 2 < int(tokens.size()); ++k)
                    if(at(k + 1) == u":" && tokens[k + 2].type == Token::String) {
                        if(at(k) == language) return stringAt(k + 2);
                        if(any.isEmpty()) any = stringAt(k + 2);
                    }
                return any;
            }
            return {};
        };
        QList<Member> options;
        for(int i{}; i + 2 < int(tokens.size()); ++i) {
            if(!(at(i + 1) == u"=" || at(i + 1) == u":")) continue;
            const int open = i + 2, close = std::min(tokens[open].pair, int(tokens.size()));
            if(at(i) == u"options" && at(open) == u"[") {
                for(int k = open + 1; k + 2 < close; ++k) {
                    if(at(k) != u"name" || at(k + 1) != u":" || tokens[k + 2].type != Token::String) continue;
                    int from = k; // свои фигурные скобки описания
                    while(from > open && !(at(from) == u"{" && tokens[from].pair > k)) --from;
                    const int to = std::min(tokens[from].pair, close);
                    Member option{.name = stringAt(k + 2), .type = u"bool"_s};
                    const QString type = label(from, to, u"type"_s);
                    if(type == u"number") option.type = u"number"_s;
                    if(type == u"choice" || type == u"text") option.type = u"string"_s;
                    option.text = label(from, to, u"label"_s);
                    if(const QString tip = label(from, to, u"tip"_s); !tip.isEmpty()) option.text += u". "_s + tip;
                    if(!r::contains(options, option.name, &Member::name)) options << option;
                }
            }
        }
        for(Member& option: options) option.signature = option.name;
        local[u"Params"_s] = options;
    }

    QList<Member> membersOf(const QString& type) const {
        if(const auto own = local.find(type); own != local.end()) return own->second;
        return members(kind, type);
    }
    std::optional<Member> memberOf(const QString& type, QStringView name) const {
        const auto list = membersOf(type);
        const auto found = r::find_if(list, [name](const Member& member) { return member.name == name; });
        return found == list.end() ? std::nullopt : std::optional{*found};
    }

    ////////////////////////////////////////////////////////////////////////////
    // Типы. Неизвестное -- пустая строка.

    struct Deeper { // рекурсия в недописанном тексте может и не кончиться
        int& depth;
        explicit Deeper(int& depth)
            : depth{++depth} { }
        ~Deeper() { --depth; }
        explicit operator bool() const { return depth < 24; }
    };

    static QString known(const QString& type) { return type == u"any" || type == u"void" ? QString{} : type; }

    QString itemOf(const QString& type) const {
        if(type.endsWith(u"[]")) return known(type.chopped(2));
        if(const auto special = kind.items.find(type); special != kind.items.end()) return special->second;
        return type == u"string" ? type : QString{};
    }

    // Скобка, внутри которой стоит эта лексема; -1 -- никакая.
    int enclosing(int token) const {
        for(int i = token - 1; i >= 0; --i) {
            const QStringView word = at(i);
            if(tokens[i].type != Token::Mark) continue;
            if((word == u")" || word == u"]" || word == u"}") && tokens[i].pair >= 0) i = tokens[i].pair;
            else if(word == u"(" || word == u"[" || word == u"{") return i;
        }
        return -1;
    }

    // Что описывает объект в этих фигурных скобках: Kind::literals.
    QString literalType(int open) const {
        if(open < 1 || at(open) != u"{") return {};
        auto named = [this](int bracket) -> QString { // options = [   options: [
            if(bracket < 2 || !(at(bracket - 1) == u"=" || at(bracket - 1) == u":")) return {};
            const auto found = kind.literals.find(at(bracket - 2).toString());
            return found == kind.literals.end() ? QString{} : found->second;
        };
        const QString own = named(open), outer = named(enclosing(open));
        if(!own.isEmpty() && !own.endsWith(u']')) return own;
        if(at(enclosing(open)) == u"[" && outer.endsWith(u"[]")) return outer.chopped(2);
        return {};
    }

    QString typeOf(int begin, int end) const {
        const Deeper deeper{depth};
        if(!deeper || begin >= end) return {};
        int i = begin;
        QString type = primary(i, end);
        type = postfix(type, i, end);
        if(i >= end) return type;
        const QStringView mark = at(i);
        if(mark == u"?") return choice(i, end);
        if(mark == u"||" || mark == u"&&") {
            const QString right = typeOf(i + 1, end);
            return mark == u"||" && !type.isEmpty() ? type : right;
        }
        if(mark == u"=") return typeOf(i + 1, end);
        // Знак сравнения дальше делает всё условие логическим, а ? -- выбором.
        for(int k = i; k < end; ++k) {
            const QStringView word = at(k);
            if(word == u"?") return choice(k, end);
            if(word == u"&&" || word == u"||" || word == u"==" || word == u"===" || word == u"!=" || word == u"!==" || word == u"<" || word == u">" || word == u"<=" || word == u">=") {
                for(int q = k; q < end; ++q) {
                    if(at(q) == u"?") return choice(q, end);
                    if(tokens[q].pair > q) q = tokens[q].pair;
                }
                return u"bool"_s;
            }
            if(tokens[k].pair > k) k = tokens[k].pair;
        }
        if(mark == u"+") {
            if(type == u"string") return type;
            for(int k = i; k < end; ++k) {
                if(tokens[k].type == Token::String) return u"string"_s;
                if(tokens[k].pair > k) k = tokens[k].pair;
            }
            return u"number"_s;
        }
        if(mark == u"-" || mark == u"*" || mark == u"/" || mark == u"%") return u"number"_s;
        return type;
    }

    // условие ? a : b -- тип того, что известно.
    QString choice(int question, int end) const {
        int colon = question + 1;
        for(; colon < end && at(colon) != u":"; ++colon)
            if(tokens[colon].pair > colon) colon = tokens[colon].pair;
        const QString first = typeOf(question + 1, colon);
        return first.isEmpty() ? typeOf(colon + 1, end) : first;
    }

    int functionStarting(int token) const {
        for(int i{}; i < int(functions.size()); ++i)
            if(functions[i].first == token) return i;
        return -1;
    }

    QString primary(int& i, int end) const {
        const Token& token = tokens[i];
        const QStringView word = at(i);
        if(functionStarting(i) >= 0) {
            const Function& function = functions[functionStarting(i)];
            i = function.block ? function.end + 1 : function.end;
            return u"function"_s;
        }
        switch(token.type) {
        case Token::Number: return ++i, u"number"_s;
        case Token::String: return ++i, u"string"_s;
        case Token::Regexp: return ++i, QString{};
        case Token::Mark:
            if(word == u"!") return i = end, u"bool"_s;
            if(word == u"-" || word == u"+" || word == u"++" || word == u"--") return ++i, primary(i, end), u"number"_s;
            if(token.pair > i) {
                const int close = std::min(token.pair, end), open = i;
                i = close + 1;
                if(word == u"(") return typeOf(open + 1, close);
                if(word == u"[") {
                    const QString item = open + 1 < close ? typeOf(open + 1, expressionEnd(open + 1)) : QString{};
                    return (item.isEmpty() ? u"any"_s : item) + u"[]"_s;
                }
                if(word == u"{") return objectType(open, close);
            }
            return ++i, QString{};
        case Token::Name: break;
        }
        if(word == u"new") {
            ++i;
            const QString name = at(i++).toString();
            if(at(i) == u"(" && tokens[i].pair > i) i = tokens[i].pair + 1;
            return name == u"Array" ? u"any[]"_s : name;
        }
        if(word == u"true" || word == u"false") return ++i, u"bool"_s;
        if(word == u"typeof") return i = end, u"string"_s;
        if(keywords.contains(word)) return ++i, QString{};
        const int name = i++;
        if(at(i) == u"(" && i < end) { // вызов свободной функции
            const int close = std::min(tokens[i].pair, end);
            i = close + 1;
            for(int f{}; f < int(functions.size()); ++f)
                if(functions[f].name == word && functions[f].block) return returnType(f);
            for(const Member& member: globalMembers())
                if(member.name == word) return known(member.type);
            return {};
        }
        return nameType(name);
    }

    QString postfix(QString type, int& i, int end) const {
        while(i < end) {
            const QStringView mark = at(i);
            if(mark == u"." && i + 1 < end) {
                const auto member = type.isEmpty() ? std::nullopt : memberOf(type, at(i + 1));
                i += 2;
                type = member ? known(member->type) : QString{};
                if(i < end && at(i) == u"(") {
                    const int open = i;
                    i = std::min(tokens[i].pair, end) + 1;
                    if(type == u"R[]") { // map(): элемент -- то, что вернула функция
                        const int function = functionStarting(open + 1);
                        const QString item = function < 0 ? QString{} : returnType(function);
                        type = (item.isEmpty() ? u"any"_s : item) + u"[]"_s;
                    }
                }
            } else if(mark == u"[" && tokens[i].pair > i) {
                type = itemOf(type);
                i = std::min(tokens[i].pair, end) + 1;
            } else {
                break;
            }
        }
        return type;
    }

    // { x: 1, y: f() } -- тип с этими полями.
    QString objectType(int open, int close) const {
        const QString name = u'{' + QString::number(open);
        if(local.contains(name)) return name;
        local[name] = {}; // заранее: объект может ссылаться на себя
        QList<Member> fields;
        for(int i = open + 1; i < close; ++i) {
            const bool key = tokens[i].type == Token::Name || tokens[i].type == Token::String;
            if(!key) continue;
            const QString field = tokens[i].type == Token::String ? stringAt(i) : at(i).toString();
            if(at(i + 1) == u":") {
                const int end = std::min(expressionEnd(i + 2), close);
                const QString type = typeOf(i + 2, end);
                fields << Member{.name = field, .type = type.isEmpty() ? u"any"_s : type, .function = type == u"function", .signature = field};
                i = end;
            } else if(at(i + 1) == u"," || i + 1 == close) {
                const QString type = nameType(i);
                fields << Member{.name = field, .type = type.isEmpty() ? u"any"_s : type, .signature = field};
                ++i;
            } else break;
        }
        local[name] = fields;
        return name;
    }

    QString returnType(int number) const {
        const Deeper deeper{depth};
        if(!deeper) return {};
        const Function& function = functions[number];
        if(!function.block) return typeOf(function.begin, function.end);
        for(int i = function.begin; i < function.end; ++i) {
            if(at(i) != u"return" || functionAt(i) != number || i + 1 >= function.end || at(i + 1) == u";") continue;
            if(const QString type = typeOf(i + 1, std::min(expressionEnd(i + 1), function.end)); !type.isEmpty()) return type;
        }
        return {};
    }

    // Тип имени, стоящего этой лексемой.
    QString nameType(int token) const {
        const Deeper deeper{depth};
        if(!deeper) return {};
        const QStringView name = at(token);
        for(int function = functionAt(token);; function = outer(function)) {
            for(const Variable& variable: variables) {
                if(variable.function != function || variable.name != name) continue;
                if(variable.begin && token >= variable.begin && token < variable.end) continue; // само в своём значении
                if(!variable.begin) return assignedType(variable);
                const QString type = typeOf(variable.begin, variable.end);
                if(variable.each) return itemOf(type);
                // var out = []; out.push({...}) -- массив из того, что в него кладут.
                if(type == u"any[]") return pushedType(variable);
                return type.isEmpty() ? assignedType(variable) : type;
            }
            if(function < 0) break;
            if(const qsizetype index = functions[function].parameters.indexOf(name); index >= 0) return parameterType(function, int(index));
        }
        for(const Member& member: globalMembers())
            if(member.name == name && !member.function) return known(member.type);
        return {};
    }

    QString assignedType(const Variable& variable) const {
        for(int i = variable.at + 1; i + 2 < int(tokens.size()); ++i)
            if(at(i) == variable.name && at(i + 1) == u"=" && at(i - 1) != u"." && functionAt(i) == variable.function)
                if(const QString type = typeOf(i + 2, expressionEnd(i + 2)); !type.isEmpty()) return type;
        return {};
    }

    QString pushedType(const Variable& variable) const {
        for(int i = variable.at + 1; i + 4 < int(tokens.size()); ++i)
            if(at(i) == variable.name && at(i + 1) == u"." && at(i + 2) == u"push" && at(i + 3) == u"(" && at(i - 1) != u".")
                if(const QString type = typeOf(i + 4, expressionEnd(i + 4)); !type.isEmpty()) return type + u"[]"_s;
        return u"any[]"_s;
    }

    QString parameterType(int number, int index) const {
        const Function& function = functions[number];
        // Функция, которую зовёт программа.
        if(const auto entry = kind.entries.find(function.name); entry != kind.entries.end() && index < entry->second.size() && (outer(number) < 0))
            return entry->second[index];
        // Функция -- аргумент вызова: lines.map(function (path) ...).
        const int open = function.first - 1;
        if(at(open) == u"(" && isName(open - 1) && at(open - 2) == u".") {
            const auto callee = memberOf(ownerType(open - 2), at(open - 1));
            if(callee && !callee->argument.isEmpty() && (index == 0 || callee->name == u"sort")) return known(callee->argument);
            if(callee && index == 1) return u"number"_s;
        }
        // Своя функция: по тому, что ей передают.
        if(!function.name.isEmpty() && function.block)
            for(int i{}; i + 1 < int(tokens.size()); ++i) {
                if(at(i) != function.name || at(i + 1) != u"(" || at(i - 1) == u"function" || at(i - 1) == u"." || tokens[i + 1].pair < 0) continue;
                int argument = i + 2;
                for(int skip = index; skip > 0 && argument < tokens[i + 1].pair; --skip) argument = expressionEnd(argument) + 1;
                if(argument >= std::min(tokens[i + 1].pair, int(tokens.size()))) continue;
                if(const QString type = typeOf(argument, expressionEnd(argument)); !type.isEmpty()) return type;
            }
        if(const auto name = kind.names.find(function.parameters[index]); name != kind.names.end()) return name->second;
        return {};
    }

    // Тип того, что стоит слева от точки: цепочка вызовов назад до её начала.
    QString ownerType(int dot) const {
        int i = dot - 1;
        while(i >= 0) {
            const QStringView word = at(i);
            if((word == u")" || word == u"]" || word == u"}") && tokens[i].pair >= 0) {
                const int open = tokens[i].pair;
                i = open;
                if(word == u"}") {
                    // function (…) {…}.call -- не разбираем
                    break;
                }
                if(at(i - 1) == u"." ) { --i; continue; }
                if(isName(i - 1) || at(i - 1) == u")" || at(i - 1) == u"]") { --i; continue; }
                break;
            }
            if(at(i - 1) == u".") {
                i -= 2;
                continue;
            }
            if(at(i - 1) == u"new") --i;
            break;
        }
        i = std::max(i, 0);
        return typeOf(i, dot);
    }

    QList<Member> globalMembers() const {
        QList<Member> list = kind.globals;
        list << commonFunctions << builtinGlobals();
        return list;
    }

    // Последняя лексема, которая начинается до position.
    int tokenBefore(int position) const {
        const auto after = r::lower_bound(tokens, position, {}, &Token::begin);
        return int(after - tokens.begin()) - 1;
    }
    bool isSilent(int position) const {
        return r::any_of(silent, [position](const auto& range) { return range.first < position && position < range.second; });
    }

    static bool less(const Member& a, const Member& b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; }
};

Script::Script(const Kind& kind, const QString& text, const QString& common)
    : impl_{std::make_unique<Impl>(kind, text, common)} { }
Script::~Script() = default;

Completions Script::complete(int position) const {
    const Impl& s = *impl_;
    Completions out{.start = position};
    if(s.isSilent(position)) return out;
    int last = s.tokenBefore(position);
    if(last >= 0 && s.tokens[last].type == Token::Number && s.tokens[last].end >= position) return out; // 12.
    if(last >= 0 && s.tokens[last].type == Token::Name && s.tokens[last].end >= position) {
        out.start = s.tokens[last].begin;
        --last;
    }
    if(s.at(last) == u"." && last > 0) {
        out.member = true;
        out.items = s.membersOf(s.ownerType(last));
        r::sort(out.items, Impl::less);
        return out;
    }
    // Поля описания -- те, которых в нём ещё нет.
    if(const QStringView word = s.at(last); word == u"{" || word == u",")
        if(const int open = s.enclosing(last + 1); !s.literalType(open).isEmpty()) {
            out.key = true;
            const int close = std::min(s.tokens[open].pair, int(s.tokens.size()));
            QStringList used;
            for(int i = open + 1; i < close; ++i) {
                if(s.at(i + 1) == u":" && s.tokens[i].begin != out.start) used << s.at(i).toString();
                if(s.tokens[i].pair > i) i = s.tokens[i].pair;
            }
            for(const Member& member: s.membersOf(s.literalType(open)))
                if(!used.contains(member.name)) out.items << member;
            return out;
        }
    // Имя новой функции или переменной придумывает человек.
    if(const QStringView word = s.at(last); word == u"var" || word == u"let" || word == u"const" || word == u"function") return out;

    // Ближнее закрывает дальнее.
    auto add = [&out](const Member& member) {
        if(!r::contains(out.items, member.name, &Member::name)) out.items << member;
    };
    for(int function = s.functionAt(last + 1, true);; function = s.outer(function)) {
        for(const Variable& variable: s.variables)
            if(variable.function == function && s.tokens[variable.at].begin != out.start) add({.name = variable.name, .type = s.nameType(variable.at), .signature = variable.name});
        if(function < 0) break;
        for(int i{}; const QString& parameter: s.functions[function].parameters) add({.name = parameter, .type = s.parameterType(function, i++), .signature = parameter});
    }
    for(int i{}; const Function& function: s.functions) {
        const int number = i++;
        if(!function.name.isEmpty() && s.at(function.first) == u"function" && s.at(function.first + 1) == function.name && s.outer(number) < 0)
            add({.name = function.name, .type = s.returnType(number), .function = true, .signature = function.name + u'(' + function.parameters.join(u", "_s) + u')'});
    }
    for(const Member& member: s.globalMembers()) add(member);
    r::sort(out.items, Impl::less);
    for(const QString& keyword: keywords) out.items << Member{.name = keyword, .type = u"keyword"_s, .signature = keyword};
    return out;
}

std::optional<Hint> Script::hint(int position) const {
    const Impl& s = *impl_;
    if(s.isSilent(position) && !(s.tokenBefore(position) >= 0 && s.tokens[s.tokenBefore(position)].type == Token::String)) return {};
    int argument{};
    for(int i = s.tokenBefore(position); i >= 0; --i) {
        const QStringView word = s.at(i);
        if(s.tokens[i].type != Token::Mark) continue;
        if((word == u")" || word == u"]" || word == u"}") && s.tokens[i].end <= position) {
            if(s.tokens[i].pair < 0) return {};
            i = s.tokens[i].pair;
        } else if(word == u",") {
            ++argument;
        } else if(word == u"{" || word == u";") {
            return {};
        } else if(word == u"[") {
            argument = 0;
        } else if(word == u"(") {
            auto callee = at(s.tokens[std::max(i - 1, 0)].begin);
            if(!callee || !callee->function) return {};
            return Hint{*callee, argument};
        }
    }
    return {};
}

std::optional<Member> Script::at(int position) const {
    const Impl& s = *impl_;
    int token = s.tokenBefore(position + 1);
    if(token > 0 && s.tokens[token].type != Token::Name && s.tokens[token].begin == position) --token; // сразу за именем
    if(token < 0 || s.tokens[token].type != Token::Name || s.tokens[token].end < position) return {};
    if(s.at(token - 1) == u".") return s.memberOf(s.ownerType(token - 1), s.at(token));
    const QString name = s.at(token).toString();
    for(int i{}; i < int(s.functions.size()); ++i)
        if(const Function& function = s.functions[i]; function.name == name && function.block && s.at(token + 1) == u"(")
            return Member{.name = name, .type = s.returnType(i), .function = true, .signature = name + u'(' + function.parameters.join(u", "_s) + u')'};
    if(const QString type = s.nameType(token); !type.isEmpty()) return Member{.name = name, .type = type, .signature = name};
    for(const Member& member: s.globalMembers())
        if(member.name == name) return member;
    return {};
}

QString Script::topic(int position) const {
    const Impl& s = *impl_;
    int token = s.tokenBefore(position + 1);
    if(token > 0 && s.tokens[token].type != Token::Name && s.tokens[token].begin == position) --token;
    if(token < 0 || s.tokens[token].type != Token::Name || s.tokens[token].end < position) return {};
    const QString name = s.at(token).toString();
    QString type;
    if(s.at(token - 1) == u".") {
        type = s.ownerType(token - 1);
        const QString page = removedTopic(type, name);
        if(!page.isEmpty()) return page;
    } else if(s.at(token + 1) == u":") { // поле описания
        type = s.literalType(s.enclosing(token));
    } else if(s.at(token + 1) == u"=" && isRemoved(u"Script"_s, name)) {
        return removedTopic(u"Script"_s, name);
    } else if(const auto literal = s.kind.literals.find(name); literal != s.kind.literals.end()) {
        type = literal->second;
    }
    if(const auto member = type.isEmpty() ? std::nullopt : s.memberOf(type, name); member && !member->topic.isEmpty()) return member->topic;
    if(type.isEmpty())
        if(const auto variable = at(position)) {
            if(!variable->topic.isEmpty()) return variable->topic;
            type = variable->type;
        }
    while(type.endsWith(u"[]")) type.chop(2);
    return topicOf(s.kind, type);
}

QSet<QString> Script::apiNames(const Kind& kind) {
    QSet<QString> names;
    for(const auto& [name, type]: kind.names) names << name;
    for(const Member& member: kind.globals) names << member.name;
    for(const auto& [name, types]: kind.entries) names << name;
    return names;
}

std::optional<SyntaxError> syntaxError(const QString& text) {
    // Функция объявляется, но не зовётся: текст только разбирается.
    QJSEngine engine;
    const QJSValue result = engine.evaluate(u"(function(){"_s + text + u"\n})"_s, u"script"_s);
    if(!result.isError()) return {};
    const int lines = int(text.count(u'\n'));
    QString message = result.property(u"message"_s).toString();
    return SyntaxError{std::clamp(result.property(u"lineNumber"_s).toInt() - 1, 0, lines), message};
}

} // namespace ScriptApi
