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
#include "scriptgeo.h"

#include "scriptapi.h"

#include "geo/boolean.h"
#include "geo/util.h"

#include <QJSValueIterator>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>
#include <span>
#include <stdexcept>

using namespace Qt::Literals;

namespace {

// Обёртки и всё, что удобнее сказать на самом JS. Имя файла у этого текста --
// ScriptApi::Prelude: строки отсюда в сообщения об ошибках не попадают.
constexpr auto prelude = uR"js((function (api) {
    "use strict";
    var slice = Array.prototype.slice;

    function Region(h) { this.h = h; }
    function Lines(h) { this.h = h; }
    function Path() { }
    function Point() { }
    var geo = {};

    // Булевы операции: у области -- методами, у geo -- функциями от списка.
    ["unite", "subtract", "intersect", "exclude"].forEach(function (name) {
        Region.prototype[name] = function () { return api.combine(name, this, slice.call(arguments)); };
        geo[name] = function () { return api.combine(name, undefined, slice.call(arguments)); };
    });
    Lines.prototype.subtract = function () { return api.trim(this, slice.call(arguments), false); };
    Lines.prototype.intersect = function () { return api.trim(this, slice.call(arguments), true); };

    Region.prototype.offset = Lines.prototype.offset = function (delta) { return api.offset(this, delta); };
    Region.prototype.solid = function () { return api.solid(this); };
    Region.prototype.removeSmall = function (size) { return api.removeSmall(this, size); };
    Region.prototype.bodies = function () { return api.bodies(this); };
    Region.prototype.contours = function () { return api.contours(this); };
    Region.prototype.contains = function (x, y) {
        return typeof x === "object" ? api.contains(this, x.x, x.y) : api.contains(this, x, y);
    };

    Lines.prototype.reversed = function (on) { return on === undefined || on ? api.reversed(this) : this; };
    Lines.prototype.flatten = function (tolerance) { return api.flatten(this, tolerance === undefined ? 0.005 : tolerance); };
    Lines.prototype.add = function (other) { api.append(this, other); return this; };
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
        return api.makeLines(out);
    };
    Lines.prototype.filter = function (fn) { return api.makeLines(this.toArray().filter(fn)); };
    Lines.prototype.sortBy = function (fn) {
        var keyed = this.toArray().map(function (path, index) { return { key: fn(path, index), path: path, index: index }; });
        keyed.sort(function (a, b) { return a.key < b.key ? -1 : a.key > b.key ? 1 : a.index - b.index; });
        return api.makeLines(keyed.map(function (item) { return item.path; }));
    };
    Region.prototype.toArray = Lines.prototype.toArray = function () { return api.raw(this); };

    Path.prototype.reversed = function () { return api.reversed(this); };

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

    // Построить.
    geo.region = function (data) { return data instanceof Region ? data : api.makeRegion(data === undefined ? [] : data); };
    geo.lines = function (data) { return data instanceof Lines ? data : api.makeLines(data === undefined ? [] : data); };
    geo.path = function (points, closed) { return api.makePath(points, closed === undefined ? true : closed); };
    geo.circle = function (cx, cy, diameter) { return api.circle(cx, cy, diameter); };
    geo.rectangle = function (cx, cy, width, height, angle) { return api.rectangle(cx, cy, width, height, angle || 0); };
    geo.arc = function (cx, cy, radius, start, sweep) { return api.arc(cx, cy, radius, start, sweep); };

    // Дуги и углы.
    geo.deg2rad = function (deg) { return deg * Math.PI / 180; };
    geo.rad2deg = function (rad) { return rad * 180 / Math.PI; };
    geo.polar = function (radius, deg) {
        var a = geo.deg2rad(deg);
        return { x: radius * Math.cos(a), y: radius * Math.sin(a) };
    };
    geo.bulge = function (x1, y1, x2, y2, cx, cy, ccw) { return api.bulge(x1, y1, x2, y2, cx, cy, ccw === undefined || !!ccw); };
    geo.arcCenter = function (a, b) { return api.arcCenter(a, b); };

    return { Region: Region, Lines: Lines, Path: Path, Point: Point, geo: geo };
}))js";

const QString kX = u"x"_s, kY = u"y"_s, kBulge = u"bulge"_s, kClosed = u"closed"_s, kPoints = u"points"_s,
              kLength = u"length"_s, kWidth = u"width"_s, kOuter = u"outer"_s, kHoles = u"holes"_s, kH = u"h"_s;

[[noreturn]] void fail(const QString& text) { throw std::runtime_error{text.toStdString()}; }

double finite(double value, const char* what) {
    if(!std::isfinite(value)) fail(u"%1 must be a number"_s.arg(QLatin1StringView{what}));
    return value;
}

// Массив путей, а не список точек одного пути.
bool isList(const QJSValue& value) {
    if(!value.isArray()) return false;
    const QJSValue first = value.property(0);
    return !first.isNumber() && !first.hasProperty(kX) && !(first.isArray() && first.property(0).isNumber());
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

Geo::Polygons joined(const std::vector<Geo::Polygons>& regions) {
    if(regions.size() == 1) return regions.front();
    std::vector<Geo::Polygon> bodies;
    for(const Geo::Polygons& region: regions) bodies.append_range(region.all());
    return bodies.empty() ? Geo::Polygons{} : Geo::Polygons{std::span<const Geo::Polygon>{bodies}};
}

} // namespace

ScriptGeo::ScriptGeo(QJSEngine& engine, double glue)
    : engine_{engine}
    , glue_{glue} {
    QJSEngine::setObjectOwnership(this, QJSEngine::CppOwnership);
    const QJSValue made = engine.evaluate(QString{prelude}, ScriptApi::Prelude).call({engine.newQObject(this)});
    if(made.isError()) fail(u"geo: "_s + made.toString());
    regionCtor_ = made.property(u"Region"_s);
    linesCtor_ = made.property(u"Lines"_s);
    pathProto_ = made.property(u"Path"_s).property(u"prototype"_s);
    pointProto_ = made.property(u"Point"_s).property(u"prototype"_s);
    ScriptApi::trapRemoved(engine, regionCtor_.property(u"prototype"_s), u"Region"_s);
    ScriptApi::trapRemoved(engine, linesCtor_.property(u"prototype"_s), u"Lines"_s);
    ScriptApi::trapRemoved(engine, pathProto_, u"Path"_s);
    ScriptApi::trapRemoved(engine, pointProto_, u"Point"_s);
    engine.globalObject().setProperty(u"geo"_s, made.property(u"geo"_s));
}

ScriptGeo::~ScriptGeo() = default;

int ScriptGeo::handle(const QJSValue& wrapper) {
    if(!wrapper.isObject()) return -1;
    const QJSValue h = wrapper.property(kH);
    return h.isNumber() ? h.toInt() : -1;
}

QJSValue ScriptGeo::wrap(Region value) {
    values_.emplace(next_, std::move(value));
    return regionCtor_.callAsConstructor({next_++});
}

QJSValue ScriptGeo::wrap(Lines value) {
    values_.emplace(next_, std::move(value));
    return linesCtor_.callAsConstructor({next_++});
}

QJSValue ScriptGeo::toJs(const Geo::Polyline& path) {
    QJSValue points = engine_.newArray(uint(path.size()));
    for(quint32 i{}; const Geo::Vertex& vertex: path) {
        QJSValue point = engine_.newObject();
        point.setPrototype(pointProto_);
        point.setProperty(kX, vertex.x());
        point.setProperty(kY, vertex.y());
        point.setProperty(kBulge, vertex.bulge);
        points.setProperty(i++, point);
    }
    QJSValue out = engine_.newObject();
    out.setPrototype(pathProto_);
    out.setProperty(kClosed, path.closed);
    out.setProperty(kPoints, points);
    if(path.width != 0.0) out.setProperty(kWidth, path.width);
    return out;
}

Geo::Polyline ScriptGeo::path(const QJSValue& value, bool closed) const {
    const QJSValue points = value.isArray() ? value : value.property(kPoints);
    if(!points.isArray()) fail(u"a path is { closed, points: [{ x, y, bulge }] }"_s);
    Geo::Polyline path;
    path.closed = closed;
    const quint32 count = points.property(kLength).toUInt();
    path.reserve(std::min(count, 1u << 16)); // длина приходит из скрипта: остальное дорастёт само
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
        if(const QJSValue own = value.property(kClosed); !own.isUndefined()) path.closed = own.toBool();
        if(const QJSValue width = value.property(kWidth); width.isNumber()) path.width = width.toNumber();
    }
    return path;
}

void ScriptGeo::collect(const QJSValue& value, Lines& out, bool area) {
    const std::size_t from = out.size();
    if(value.isUndefined() || value.isNull()) return;
    if(const Lines* lines = held<Lines>(value)) {
        out.append_range(*lines);
    } else if(const Region* region = held<Region>(value)) {
        out.append_range(region->contours());
    } else if(isList(value)) {
        const quint32 count = value.property(kLength).toUInt();
        for(quint32 i{}; i < count; ++i) collect(value.property(i), out, area);
        return;
    } else if(value.isObject() && !value.isArray() && value.hasProperty(kOuter)) {
        collect(value.property(kOuter), out, area);
        collect(value.property(kHoles), out, area);
        return;
    } else if(Geo::Polyline path = this->path(value, area); path.size() >= 2) {
        out.push_back(std::move(path));
    }
    if(area && std::ranges::any_of(out | std::views::drop(from), [](const Geo::Polyline& path) { return !path.closed; }))
        fail(u"an open path has no area: close it (closed = true) or merge the lines"_s);
}

ScriptGeo::Lines ScriptGeo::lines(const QJSValue& value) {
    if(const Lines* lines = held<Lines>(value)) return *lines;
    if(!value.isObject()) fail(u"lines, a path or a list of paths is expected"_s);
    Lines out;
    collect(value, out, false);
    return out;
}

ScriptGeo::Region ScriptGeo::region(const QJSValue& value) {
    if(const Region* region = held<Region>(value)) return *region;
    if(!value.isObject()) fail(u"a region, a path or a list of paths is expected"_s);
    Region whole;
    Lines contours;
    if(isList(value)) { // готовые области складываются, контуры собираются вместе
        const quint32 count = value.property(kLength).toUInt();
        for(quint32 i{}; i < count; ++i)
            if(const QJSValue item = value.property(i); const Region* region = held<Region>(item)) whole |= *region;
            else collect(item, contours, true);
    } else {
        collect(value, contours, true);
    }
    if(contours.empty()) return whole;
    Region made = Geo::normalize(std::move(contours), glue_).region;
    return whole.empty() ? made : std::move(whole |= made);
}

void ScriptGeo::operands(const QJSValue& value, std::vector<Region>& out) {
    if(isList(value)) {
        const quint32 count = value.property(kLength).toUInt();
        for(quint32 i{}; i < count; ++i) operands(value.property(i), out);
    } else {
        out.push_back(region(value));
    }
}

ScriptGeo::Region& ScriptGeo::regionOf(const QJSValue& wrapper, const char* what) {
    Region* region = held<Region>(wrapper);
    if(!region) fail(u"%1: not a region"_s.arg(QLatin1StringView{what}));
    return *region;
}

QJSValue ScriptGeo::toArray(const QJSValue& wrapper) {
    if(const Lines* lines = held<Lines>(wrapper)) {
        QJSValue out = engine_.newArray(uint(lines->size()));
        for(quint32 i{}; const Geo::Polyline& path: *lines) out.setProperty(i++, toJs(path));
        return out;
    }
    if(const Region* region = held<Region>(wrapper)) {
        QJSValue out = engine_.newArray(uint(region->size()));
        for(quint32 i{}; const Geo::Polygon& body: *region) {
            QJSValue holes = engine_.newArray(uint(body.holes().size()));
            for(quint32 k{}; const Geo::Polyline& hole: body.holes()) holes.setProperty(k++, toJs(hole));
            QJSValue item = engine_.newObject();
            item.setProperty(kOuter, toJs(body.outer()));
            item.setProperty(kHoles, holes);
            out.setProperty(i++, item);
        }
        return out;
    }
    fail(u"toArray: not a region and not lines"_s);
}

// --- вызовы из скрипта ------------------------------------------------------------

QJSValue ScriptGeo::combine(const QString& operation, const QJSValue& self, const QJSValue& operands) {
    return guard([&]() -> QJSValue {
        std::vector<Region> others;
        Region first;
        bool given = !self.isUndefined();
        if(given) first = regionOf(self, qPrintable(operation));
        const quint32 count = operands.property(kLength).toUInt();
        for(quint32 i{}; i < count; ++i) {
            std::vector<Region> list;
            this->operands(operands.property(i), list);
            // geo.subtract(a, b, …): из первого -- остальные.
            if(!given && operation == u"subtract") first = joined(list), given = true;
            // Список -- одним телом: складывать и вычитать можно и по частям сразу.
            else if(operation == u"unite" || operation == u"subtract") others.append_range(list | std::views::as_rvalue);
            else others.push_back(joined(list));
        }
        if(others.empty()) return wrap(std::move(first));

        if(operation == u"unite") {
            if(self.isUndefined()) return wrap(joined(others));
            if(others.size() == 1) return wrap(std::move(first |= others.front()));
            others.insert(others.begin(), std::move(first));
            return wrap(joined(others));
        }
        if(operation == u"subtract") return wrap(std::move(first -= joined(others)));
        // Пересечение и исключение -- по очереди: без первого он и есть первый операнд.
        auto rest = others.begin();
        if(!given) first = std::move(*rest++);
        for(; rest != others.end(); ++rest)
            if(operation == u"intersect") first &= *rest;
            else first ^= *rest;
        return wrap(std::move(first));
    });
}

QJSValue ScriptGeo::trim(const QJSValue& value, const QJSValue& operands, bool inside) {
    return guard([&]() -> QJSValue {
        const Lines* lines = held<Lines>(value);
        if(!lines) fail(u"not lines"_s);
        std::vector<Region> regions;
        this->operands(operands, regions);
        if(regions.empty()) return wrap(Lines{*lines});
        if(!inside) return wrap(Geo::clipOpen(Geo::ClipType_::Difference, *lines, joined(regions)));
        Region common = std::move(regions.front());
        for(const Region& region: regions | std::views::drop(1)) common &= region;
        return wrap(Geo::clipOpen(Geo::ClipType_::Intersection, *lines, common));
    });
}

QJSValue ScriptGeo::offset(const QJSValue& value, double delta) {
    return guard([&]() -> QJSValue {
        finite(delta, "offset: the width");
        if(const Lines* lines = held<Lines>(value)) return wrap(Geo::Inflate(*lines, delta));
        return wrap(Geo::Inflate(regionOf(value, "offset"), delta));
    });
}

QJSValue ScriptGeo::solid(const QJSValue& region) {
    return guard([&] { return wrap(Geo::silhouette(regionOf(region, "solid"))); });
}

QJSValue ScriptGeo::removeSmall(const QJSValue& region, double size) {
    return guard([&] { return wrap(Geo::withoutSmall(regionOf(region, "removeSmall"), finite(size, "removeSmall: the size"))); });
}

QJSValue ScriptGeo::bodies(const QJSValue& region) {
    return guard([&] {
        const auto all = regionOf(region, "bodies").all(); // копия: wrap() дополняет values_
        QJSValue out = engine_.newArray(uint(all.size()));
        for(quint32 i{}; const Geo::Polygon& body: all) out.setProperty(i++, wrap(Region{body}));
        return out;
    });
}

QJSValue ScriptGeo::contours(const QJSValue& region) {
    return guard([&] { return wrap(regionOf(region, "contours").contours()); });
}

bool ScriptGeo::contains(const QJSValue& region, double x, double y) {
    return guard([&] { return QJSValue{regionOf(region, "contains").contains({finite(x, "contains: x"), finite(y, "contains: y")})}; }).toBool();
}

QJSValue ScriptGeo::raw(const QJSValue& value) {
    return guard([&] { return toArray(value); });
}

int ScriptGeo::count(const QJSValue& value) {
    if(const Lines* lines = held<Lines>(value)) return int(lines->size());
    if(const Region* region = held<Region>(value)) return int(region->size());
    return 0;
}

QJSValue ScriptGeo::measure(const QJSValue& value) {
    return guard([&]() -> QJSValue {
        QJSValue out = engine_.newObject();
        QRectF bounds;
        if(const Region* region = held<Region>(value)) {
            out.setProperty(u"area"_s, region->area());
            bounds = region->boundingRect();
        } else if(const Lines* lines = held<Lines>(value)) {
            double length{};
            for(const Geo::Polyline& path: *lines) {
                length += path.perimeter();
                bounds |= path.boundingRect();
            }
            out.setProperty(kLength, length);
        } else {
            const Geo::Polyline path = this->path(value);
            out.setProperty(kLength, path.perimeter());
            out.setProperty(u"area"_s, path.closed && path.size() >= 2 ? path.signedArea() : 0.0);
            bounds = path.boundingRect();
        }
        QJSValue rect = engine_.newObject();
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

QJSValue ScriptGeo::reversed(const QJSValue& value) {
    return guard([&]() -> QJSValue {
        if(const Lines* lines = held<Lines>(value)) {
            Lines out = *lines;
            std::ranges::for_each(out, &Geo::Polyline::reverse);
            return wrap(std::move(out));
        }
        QJSValue out = toJs(path(value).reversed());
        // Пометки программы и самого скрипта (холостой ход) остаются при пути.
        for(QJSValueIterator it{value}; it.next();)
            if(!out.hasOwnProperty(it.name())) out.setProperty(it.name(), it.value());
        return out;
    });
}

QJSValue ScriptGeo::flatten(const QJSValue& value, double tolerance) {
    return guard([&]() -> QJSValue {
        const Lines* lines = held<Lines>(value);
        if(!lines) fail(u"flatten: not lines"_s);
        if(!(tolerance > 0.0)) fail(u"flatten: tolerance must be positive"_s);
        Lines out;
        out.reserve(lines->size());
        for(const Geo::Polyline& path: *lines) out.push_back(flattened(path, tolerance));
        return wrap(std::move(out));
    });
}

void ScriptGeo::append(const QJSValue& to, const QJSValue& from) {
    guard([&]() -> QJSValue {
        // Копия прежде вставки: добавлять можно и самого себя.
        Lines tail = lines(from);
        Lines* target = held<Lines>(to);
        if(!target) fail(u"add: not lines"_s);
        target->append_range(tail | std::views::as_rvalue);
        return {};
    });
}

QJSValue ScriptGeo::makeRegion(const QJSValue& value) {
    return guard([&] { return wrap(region(value)); });
}

QJSValue ScriptGeo::makeLines(const QJSValue& value) {
    return guard([&] { return wrap(lines(value)); });
}

QJSValue ScriptGeo::makePath(const QJSValue& points, bool closed) {
    return guard([&] {
        Geo::Polyline path = this->path(points);
        path.closed = closed;
        return toJs(path);
    });
}

QJSValue ScriptGeo::circle(double cx, double cy, double diameter) {
    return guard([&]() -> QJSValue {
        finite(cx + cy, "circle: the centre");
        if(!(finite(diameter, "circle: the diameter") > 0.0)) fail(u"circle: the diameter must be positive"_s);
        return toJs(Geo::circle(diameter, {cx, cy}));
    });
}

QJSValue ScriptGeo::rectangle(double cx, double cy, double width, double height, double angle) {
    return guard([&]() -> QJSValue {
        finite(cx + cy, "rectangle: the centre");
        if(!(finite(width, "rectangle: the width") > 0.0) || !(finite(height, "rectangle: the height") > 0.0))
            fail(u"rectangle: the sides must be positive"_s);
        Geo::Polyline path = Geo::rectangle(width, height, {cx, cy});
        if(finite(angle, "rectangle: the angle") != 0.0) Geo::rotate(path, angle, {cx, cy});
        return toJs(path);
    });
}

QJSValue ScriptGeo::arc(double cx, double cy, double radius, double start, double sweep) {
    return guard([&]() -> QJSValue {
        finite(cx + cy + start, "arc: the centre and the angle");
        if(!(finite(radius, "arc: the radius") > 0.0) || finite(sweep, "arc: the sweep") == 0.0)
            fail(u"arc: the radius must be positive and the sweep not zero"_s);
        return toJs(Geo::arc({cx, cy}, radius, start * std::numbers::pi / 180.0, sweep * std::numbers::pi / 180.0));
    });
}

double ScriptGeo::bulge(double x1, double y1, double x2, double y2, double cx, double cy, bool ccw) const {
    return Geo::bulgeOf({x1, y1}, {x2, y2}, {cx, cy}, ccw ? Geo::Vertex::Ccw : Geo::Vertex::Cw);
}

QJSValue ScriptGeo::arcCenter(const QJSValue& from, const QJSValue& to) {
    return guard([&]() -> QJSValue {
        const QJSValue bulge = from.property(kBulge);
        const auto point = [](const QJSValue& p) {
            return QPointF{finite(p.property(kX).toNumber(), "arcCenter: a point"), finite(p.property(kY).toNumber(), "arcCenter: a point")};
        };
        const auto arc = Geo::arcOf(point(from), point(to), bulge.isNumber() ? bulge.toNumber() : 0.0);
        if(!arc) return QJSValue{QJSValue::NullValue};
        QJSValue out = engine_.newObject();
        out.setPrototype(pointProto_);
        out.setProperty(kX, arc->center.x());
        out.setProperty(kY, arc->center.y());
        return out;
    });
}

////////////////////////////////////////////////////////////////////////////////

void ScriptGeo::describe(ScriptApi::Kind& kind) {
    // Имена -- у живых объектов, здесь -- только что они такое.
    static const std::map<QString, QStringList> known{
        {u"Region"_s, {u"unite() Region"_s, u"subtract() Region"_s, u"intersect() Region"_s, u"exclude() Region"_s, u"offset() Region"_s, u"solid() Region"_s, u"removeSmall() Region"_s, u"bodies() Region[]"_s, u"contours() Lines"_s, u"contains() bool"_s, u"toArray() Body[]"_s, u"count number"_s, u"empty bool"_s, u"area number"_s, u"bounds Bounds"_s}},
        {u"Lines"_s, {u"subtract() Lines"_s, u"intersect() Lines"_s, u"offset() Region"_s, u"reversed() Lines"_s, u"flatten() Lines"_s, u"add() Lines"_s, u"forEach(Path) Lines"_s, u"map(Path) Lines"_s, u"filter(Path) Lines"_s, u"sortBy(Path) Lines"_s, u"toArray() Path[]"_s, u"count number"_s, u"empty bool"_s, u"length number"_s, u"bounds Bounds"_s}},
        {u"Path"_s, {u"closed bool"_s, u"points Point[]"_s, u"reversed() Path"_s, u"length number"_s, u"area number"_s, u"bounds Bounds"_s}},
        {u"Geo"_s, {u"unite() Region"_s, u"subtract() Region"_s, u"intersect() Region"_s, u"exclude() Region"_s, u"region() Region"_s, u"lines() Lines"_s, u"path() Path"_s, u"circle() Path"_s, u"rectangle() Path"_s, u"arc() Path"_s, u"polar() Position"_s, u"bulge() number"_s, u"arcCenter() Position"_s, u"deg2rad() number"_s, u"rad2deg() number"_s}},
    };
    QJSEngine engine;
    ScriptGeo geo{engine, 0.05};
    const QJSValue names = engine.evaluate(u"(function (object) { return Object.getOwnPropertyNames(object).filter(function (name) { return name != 'constructor'; }); })"_s);
    const std::pair<QString, QJSValue> objects[]{
        {u"Region"_s, geo.regionCtor_.property(u"prototype"_s)     },
        {u"Lines"_s,  geo.linesCtor_.property(u"prototype"_s)      },
        {u"Path"_s,   geo.pathProto_                               },
        {u"Geo"_s,    engine.globalObject().property(u"geo"_s)},
    };
    for(const auto& [type, object]: objects) {
        for(const QString& name: engine.fromScriptValue<QStringList>(names.call({object})))
            if(!ScriptApi::isRemoved(type, name)) kind.add(type, {name + u"() any"_s});
        kind.add(type, known.at(type));
    }
    kind.add(u"Point"_s, {u"x number"_s, u"y number"_s, u"bulge number"_s});
    kind.add(u"Position"_s, {u"x number"_s, u"y number"_s});
    kind.add(u"Bounds"_s, {u"left number"_s, u"right number"_s, u"top number"_s, u"bottom number"_s, u"width number"_s, u"height number"_s});
    kind.add(u"Body"_s, {u"outer Path"_s, u"holes Path[]"_s});
    kind.globals << ScriptApi::Member{.name = u"geo"_s, .type = u"Geo"_s};
}
