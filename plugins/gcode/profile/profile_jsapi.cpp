/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                          *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "profile_jsapi.h"
#include "scriptapi.h"
#include "profile.h"
#include "profile_bridges.h"

#include "app.h"
#include "gc_jsproxy.h"
#include "project.h"
#include "scriptgeo.h"

#include <QJSEngine>

namespace Profile {

namespace {

// Подсказки редактора скриптов: в profile.js есть file.ext.
const bool described = (ScriptApi::provide([] {
    auto* kind = ScriptApi::kind(u"generate"_s);
    if(!kind) return;
    kind->addObject(u"Bridges"_s, BridgesApi::staticMetaObject, {
        {u"chain"_s, u"Piece[]"_s},
        {u"split"_s, u"Hump"_s   }
    });
    kind->add(u"Piece"_s, {u"path Path"_s, u"bridge bool"_s});
    kind->add(u"Hump"_s, {u"up Path"_s, u"flat Path"_s, u"down Path"_s});
    kind->add(u"File"_s, {u"ext Bridges"_s});
}), true);

} // namespace

BridgesApi::BridgesApi(File* file, GCode::GcFileProxy* proxy)
    : QObject{}
    , file_{file}
    , proxy_{proxy} { }

bool BridgesApi::hasBridges() const { return file_->hasBridges(); }
double BridgesApi::tabTop() const { return file_->bridgeTabTop(); }

const Geo::Polygons& BridgesApi::region() {
    const QPointF offset = proxy_->offset();
    if(!regionOffset_ || *regionOffset_ != offset) {
        regionOffset_ = offset;
        region_ = file_->bridgeRegion(offset);
    }
    return region_;
}

QJSValue BridgesApi::chain(const QJSValue& value) {
    return proxy_->geo().guard([&] { return chain(proxy_->geo().path(value)); });
}

QJSValue BridgesApi::chain(const Geo::Polyline& path) {
    QJSEngine& engine = *proxy_->engine();
    if(path.empty()) return engine.newArray(0);

    if(!checked_) { // раз на УП: от тайла не зависит
        checked_ = true;
        if(file_->hasStrayBridge()) {
            engine.throwError(tr("A bridge does not touch any toolpath. Check the bridge positions."));
            return {};
        }
        if(tabTop() >= 0.0 && App::project().clearence() <= 0.0) {
            engine.throwError(tr("Full-height bridges need a positive clearance height."));
            return {};
        }
    }

    const std::vector<Piece> pieces = chainPieces(path, region());
    QJSValue arr = engine.newArray(static_cast<uint>(pieces.size()));
    for(uint i{}; const Piece& piece: pieces) {
        QJSValue obj = engine.newObject();
        obj.setProperty(u"bridge"_s, piece.bridge);
        obj.setProperty(u"path"_s, proxy_->geo().toJs(piece.path));
        arr.setProperty(i++, obj);
    }
    return arr;
}

QJSValue BridgesApi::split(const QJSValue& value) {
    ScriptGeo& geo = proxy_->geo();
    return geo.guard([&] {
        const auto [up, flat, down] = splitBridge(geo.path(value), file_->params().getToolDiameter());
        QJSValue obj = proxy_->engine()->newObject();
        obj.setProperty(u"up"_s, geo.toJs(up));
        obj.setProperty(u"flat"_s, flat.empty() ? QJSValue{QJSValue::NullValue} : geo.toJs(flat));
        obj.setProperty(u"down"_s, geo.toJs(down));
        return obj;
    });
}

} // namespace Profile
