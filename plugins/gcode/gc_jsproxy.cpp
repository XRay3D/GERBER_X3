/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_jsproxy.h"
#include "gc_file.h"

#include "app.h"
#include "project.h"

#include "gc_steps_js.h"
#include "scriptapi.h"
#include "scriptgeo.h"
#include "serial.h"
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace GCode {

GcFileProxy::GcFileProxy(File* file, QJSEngine* engine, ScriptGeo* geo, QObject* parent)
    : QObject{parent}
    , file_{file}
    , engine_{engine}
    , geo_{geo} {
}

QJSValue GcFileProxy::toolObject() const {
    return toolValue(*engine_, file_->gcp.tool(), file_->gcp.getToolDiameter());
}

bool GcFileProxy::laser() const { return file_->toolType() == Tool::Laser; }
bool GcFileProxy::spiralRamp() const { return file_->gcp.spiralRamp(); }
bool GcFileProxy::fullRetract() const { return App::gcSettings().drillRetract_ != Settings::ShortRetract; }
double GcFileProxy::feedRate() const { return file_->feedRate(); }
double GcFileProxy::plungeRate() const { return file_->plungeRate(); }
int GcFileProxy::spindleSpeed() const { return file_->spindleSpeed(); }
QString GcFileProxy::strFeed() const { return file_->strFeed(); }
QString GcFileProxy::strPlungeFeed() const { return file_->strPlungeFeed(); }
QString GcFileProxy::strSpindle() const { return file_->strSpindle(); }
bool GcFileProxy::inside() const { return !file_->gcp.params.contains(GCode::Params::Side) || file_->gcp.side() != GCode::Outer; }
bool GcFileProxy::climb() const { return !file_->gcp.params.contains(GCode::Params::Convent) || !file_->gcp.convent(); }
bool GcFileProxy::leftHand() const { return file_->gcp.leftHand(); }
double GcFileProxy::threadPitch() const { return file_->gcp.tool().passDepth(); }
double GcFileProxy::threadHoleDiam() const { return file_->gcp.tool().holeDiam(); }
bool GcFileProxy::slotMilling() const { return file_->gcp.slotMilling(); }
bool GcFileProxy::circle() const { return file_->gcp.circle(); }
bool GcFileProxy::chamfer() const { return file_->gcp.chamfer(); }
int GcFileProxy::starts() const { return file_->gcp.starts(); }
QJSValue GcFileProxy::properties() const { return propertiesValue(*engine_); }
int GcFileProxy::finishFrom() const { return static_cast<int>(file_->gcp.finishFrom()); }
bool GcFileProxy::notTile() const { return file_->gcp.params.contains(Params::NotTile); }
QString GcFileProxy::name() const { return file_->shortName(); }
QString GcFileProxy::programName() const { return file_->programName_; }

namespace {

// Serial пишет QPointF массивом [x, y], QRectF -- [x, y, w, h]. Скрипту
// удобнее объекты с именованными полями.
QVariant asPoint(const QVariant& v) {
    const auto list = v.toList();
    if(list.size() != 2) return v;
    return QVariantMap{
        {u"x"_s, list[0]},
        {u"y"_s, list[1]}
    };
}
QVariant asRect(const QVariant& v) {
    const auto list = v.toList();
    if(list.size() != 4) return v;
    return QVariantMap{
        {u"x"_s,      list[0]},
        {u"y"_s,      list[1]},
        {u"width"_s,  list[2]},
        {u"height"_s, list[3]}
    };
}

} // namespace

QJSValue GcFileProxy::propertiesValue(QJSEngine& engine) {
    Serial::Writer sb;
    Serial::write(sb, App::project().header());
    std::string_view view;
    if(auto err = sb.view().get(view); err) {
        qWarning() << "GCode JS: project header:" << simdjson::error_message(err);
        return engine.newObject();
    }
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(QByteArray{view.data(), static_cast<qsizetype>(view.size())}, &parseError);
    if(parseError.error != QJsonParseError::NoError) {
        qWarning() << "GCode JS: project header:" << parseError.errorString();
        return engine.newObject();
    }
    QVariantMap map = doc.object().toVariantMap();
    map[u"clearance"_s] = map.take(u"clearence"_s);
    map[u"tiling"_s] = map.take(u"tailing"_s);
    for(const QString& key: {u"home"_s, u"zero"_s})
        if(map.contains(key)) map[key] = asPoint(map[key]);
    for(const QString& key: {u"workRect"_s, u"viewRect"_s})
        if(map.contains(key)) map[key] = asRect(map[key]);
    if(map.contains(u"pins"_s)) {
        QVariantList pins = map[u"pins"_s].toList();
        for(QVariant& pin: pins) pin = asPoint(pin);
        map[u"pins"_s] = pins;
    }
    const QJSValue out = engine.toScriptValue(map);
    ScriptApi::trapRemoved(engine, out, u"Properties"_s);
    return out;
}
bool GcFileProxy::arcTurns() const { return file_->arcTurns(); }
double GcFileProxy::zVal() const { return file_->z_; }
void GcFileProxy::setZ(double z) { file_->z_ = z; }

QJSValue GcFileProxy::getToolPaths(double ox, double oy) {
    offset_ = {ox, oy};
    cachedPathss_ = file_->mirrorAndOffsetCurves(offset_);

    QJSValue groups = engine_->newArray(uint(cachedPathss_.size()));
    for(uint i{}; i < cachedPathss_.size(); ++i) {
        const Geo::Polylines& paths = cachedPathss_[i];
        QJSValue group = engine_->newArray(uint(paths.size()));
        for(uint j{}; j < paths.size(); ++j) {
            QJSValue path = geo_->toJs(paths[j]);
            if(file_->isIdle(i, j)) path.setProperty(u"idle"_s, true);
            group.setProperty(j, path);
        }
        groups.setProperty(i, group);
    }
    return groups;
}

static QJSValue toArray(QJSEngine& engine, const std::vector<double>& values) {
    QJSValue arr = engine.newArray(static_cast<uint>(values.size()));
    for(uint i{}; i < values.size(); ++i)
        arr.setProperty(i, values[i]);
    return arr;
}

QJSValue GcFileProxy::param(const QString& key) const {
    const auto it = file_->gcp.params.find(key);
    if(it == file_->gcp.params.end()) return {};
    return std::visit([](const auto& value) -> QJSValue {
        using T = std::decay_t<decltype(value)>;
        if constexpr(std::is_same_v<T, QString>)
            return value;
        else if constexpr(std::is_same_v<T, double>)
            return value;
        else if constexpr(std::is_same_v<T, qsizetype>)
            return static_cast<double>(value);
        else
            return {};
    },
        static_cast<const V&>(it->second));
}

QJSValue GcFileProxy::getDepths() const { return toArray(*engine_, file_->getDepths()); }
QJSValue GcFileProxy::getDepthsTo(double depth) const { return toArray(*engine_, file_->depthsTo(depth)); }
QJSValue GcFileProxy::getFinishDepths() const { return toArray(*engine_, file_->getFinishDepths()); }

void GcFileProxy::startPath(double x, double y) {
    file_->startPath({x, y});
}

void GcFileProxy::endPath() {
    file_->endPath();
}

void GcFileProxy::addLine(const QString& line) {
    // Опечатка в имени -- это undefined, а арифметика с ним -- NaN: станку такое
    // слово уходить не должно.
    static const QRegularExpression broken{uR"(^[^;(]*[A-Z]\s*[-+]?(NaN|undefined|null|Infinity)\b)"_s};
    if((line.contains(u"NaN") || line.contains(u"undefined") || line.contains(u"null") || line.contains(u"Infinity")) && broken.match(line).hasMatch())
        return engine_->throwError(u"addLine: not a number in \"%1\""_s.arg(line));
    // formatted() может дать дугу несколькими строками, а нумерация и фильтры
    // работают по одной.
    file_->lines_.append_range(line.split(u'\n'));
}

QString GcFileProxy::comment(const QString& text) const { return File::comment(text); }
QString GcFileProxy::spindleOn() const { return App::gcSettings().post().spindleOn(file_->postContext()); }
QString GcFileProxy::spindleOff() const { return App::gcSettings().post().spindleOff(file_->postContext()); }
QString GcFileProxy::laserOn(bool dynamic) const { return App::gcSettings().post().laserOn(file_->postContext(), dynamic); }
QString GcFileProxy::laserOff() const { return App::gcSettings().post().laserOff(file_->postContext()); }

QJSValue GcFileProxy::pathLines(const QJSValue& path) { return linesOf(path, 0.0); }

QJSValue GcFileProxy::pathLines(const QJSValue& path, double depth) { return linesOf(path, depth); }

QJSValue GcFileProxy::linesOf(const QJSValue& value, double depth) {
    return geo_->guard([&]() -> QJSValue {
        const Geo::Polyline path = geo_->path(value);
        if(path.empty()) return engine_->newArray();
        const auto lines = file_->savePath(path, depth != 0.0 ? path.perimeter() : 0.0, depth, value.property(u"idle"_s).toBool());
        QJSValue out = engine_->newArray(uint(lines.size()));
        for(uint i{}; i < lines.size(); ++i) out.setProperty(i, lines[i]);
        return out;
    });
}

bool GcFileProxy::linkIsFree(int pi, double x1, double y1, double x2, double y2) const {
    if(pi < 0 || pi >= static_cast<int>(cachedPathss_.size())) return false;
    const QPointF from{x1, y1}, along = QPointF{x2, y2} - from;
    const double length = std::hypot(along.x(), along.y());
    if(length <= Geo::exitWeldTolerance) return true;

    const double radius = file_->params().getToolDiameter() * 0.5;
    const double slack = radius * 0.01; // хорды и округление
    const double reach = radius + slack;
    const QPointF side = QPointF{-along.y(), along.x()} * ((radius - slack) / length);

    // Дальше от переезда, чем на диаметр, пути группы ничего в нём не выбирают.
    const QRectF track = QRectF{from, from + along}.normalized().adjusted(-2.0 * reach, -2.0 * reach, 2.0 * reach, 2.0 * reach);
    std::vector<const Geo::Polyline*> near;
    for(const Geo::Polyline& path: cachedPathss_[static_cast<size_t>(pi)])
        if(path.boundingRect().adjusted(-reach, -reach, reach, reach).intersects(track)) near.push_back(&path);

    auto cut = [&](QPointF point) {
        return r::any_of(near, [&](const Geo::Polyline* path) { return Geo::closestPoint(*path, point).distance <= reach; });
    };
    const int steps = std::max(1, static_cast<int>(std::ceil(length / (radius * 0.25))));
    for(int i{}; i <= steps; ++i)
        for(const double across: {0.0, -1.0, 1.0, -0.5, 0.5})
            if(!cut(from + along * (double(i) / steps) + side * across)) return false;
    return true;
}

bool GcFileProxy::drillCycle(const QJSValue& points, const QJSValue& depths, bool fullRetract) {
    std::vector<QPointF> holes;
    const uint count = points.property(u"length"_s).toUInt();
    holes.reserve(count);
    for(uint i{}; i < count; ++i) {
        const QJSValue point = points.property(i);
        holes.emplace_back(point.property(u"x"_s).toNumber(), point.property(u"y"_s).toNumber());
    }
    std::vector<double> levels;
    for(uint i{}; i < depths.property(u"length"_s).toUInt(); ++i)
        levels.push_back(depths.property(i).toNumber());
    return file_->drillCycle(holes, levels, fullRetract);
}

QString GcFileProxy::formatted(const QJSValue& parts) {
    std::vector<QString> data;
    const uint len = parts.property(u"length"_s).toUInt();
    data.reserve(len);
    for(uint i{}; i < len; ++i)
        data.emplace_back(parts.property(i).toString());
    return file_->formatedText(data);
}

QString GcFileProxy::g0() { return file_->g0(); }
QString GcFileProxy::g1() { return file_->g1(); }
QString GcFileProxy::g2() { return file_->g2(); }
QString GcFileProxy::g3() { return file_->g3(); }

QString GcFileProxy::fmtX(double v) { return File::x(v); }
QString GcFileProxy::fmtY(double v) { return File::y(v); }
QString GcFileProxy::fmtZ(double v) { return File::z(v); }
QString GcFileProxy::fmtI(double v) { return File::i(v); }
QString GcFileProxy::fmtJ(double v) { return File::j(v); }
QString GcFileProxy::fmtS(int v) { return File::speed(static_cast<double>(v)); }
QString GcFileProxy::fmtF(double v) { return u'F' + File::formatValue(v); }

} // namespace GCode
