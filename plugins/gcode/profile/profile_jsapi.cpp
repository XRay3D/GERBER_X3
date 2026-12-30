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

#include <QJSEngine>

namespace Profile {

namespace {

// Подсказки редактора скриптов: в profile.js есть file.ext.
const bool described = (ScriptApi::provide([] {
    auto* kind = ScriptApi::kind(u"generate"_s);
    if(!kind) return;
    kind->addObject(u"Bridges"_s, BridgesApi::staticMetaObject, {
        {u"chain"_s, u"Chain"_s     },
        {u"split"_s, u"Hump"_s      },
        {u"lines"_s, u"string[]"_s  }
    });
    kind->add(u"Chain"_s, {u"startX number"_s, u"startY number"_s, u"entryX number"_s, u"entryY number"_s});
    kind->items[u"Chain"_s] = u"Piece"_s;
    kind->add(u"Piece"_s, {u"id number"_s, u"bridge bool"_s, u"perimeter number"_s});
    kind->add(u"Hump"_s, {u"up number"_s, u"flat number"_s, u"down number"_s});
    kind->add(u"File"_s, {u"ext Bridges"_s});
}), true);

} // namespace

BridgesApi::BridgesApi(File* file, GCode::GcFileProxy* proxy)
    : QObject{}
    , file_{file}
    , proxy_{proxy} { }

bool BridgesApi::hasBridges() const { return file_->hasBridges(); }
double BridgesApi::tabTop() const { return file_->bridgeTabTop(); }

int BridgesApi::add(Geo::Polyline&& path) {
    pool_.push_back(std::move(path));
    return static_cast<int>(pool_.size()) - 1;
}

const Geo::Polygons& BridgesApi::region() {
    const QPointF offset = proxy_->offset();
    if(!regionOffset_ || *regionOffset_ != offset) {
        regionOffset_ = offset;
        region_ = file_->bridgeRegion(offset);
    }
    return region_;
}

QJSValue BridgesApi::chain(int pathssIdx, int pathIdx) {
    QJSEngine& engine = *proxy_->engine();
    const auto& pathss = proxy_->cachedPathss();
    if(pathssIdx < 0 || pathssIdx >= static_cast<int>(pathss.size())) return engine.newArray(0);
    const auto& paths = pathss[static_cast<size_t>(pathssIdx)];
    if(pathIdx < 0 || pathIdx >= static_cast<int>(paths.size()) || paths[static_cast<size_t>(pathIdx)].empty()) return engine.newArray(0);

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

    std::vector<Piece> pieces = chainPieces(paths[static_cast<size_t>(pathIdx)], region());
    QJSValue arr = engine.newArray(static_cast<uint>(pieces.size()));
    // Разрезание замкнутого контура может перенести начало обхода.
    const auto& start = pieces.front().path.front();
    arr.setProperty(u"startX"_s, start.x());
    arr.setProperty(u"startY"_s, start.y());
    for(uint i{}; i < pieces.size(); ++i) {
        QJSValue obj = engine.newObject();
        if(i == 1 && pieces.front().bridge) {
            const auto& entry = pieces[i].path.front();
            arr.setProperty(u"entryX"_s, entry.x());
            arr.setProperty(u"entryY"_s, entry.y());
        }
        obj.setProperty(u"bridge"_s, pieces[i].bridge);
        obj.setProperty(u"perimeter"_s, pieces[i].path.perimeter());
        obj.setProperty(u"id"_s, add(std::move(pieces[i].path)));
        arr.setProperty(i, obj);
    }
    return arr;
}

QJSValue BridgesApi::split(int id) {
    QJSEngine& engine = *proxy_->engine();
    QJSValue obj = engine.newObject();
    if(id < 0 || id >= static_cast<int>(pool_.size())) return obj;
    auto [up, flat, down] = splitBridge(pool_[static_cast<size_t>(id)], file_->params().getToolDiameter());
    obj.setProperty(u"up"_s, add(std::move(up)));
    obj.setProperty(u"flat"_s, flat.empty() ? -1 : add(std::move(flat)));
    obj.setProperty(u"down"_s, add(std::move(down)));
    return obj;
}

int BridgesApi::reverse(int id) {
    if(id < 0 || id >= static_cast<int>(pool_.size())) return -1;
    return add(pool_[static_cast<size_t>(id)].reversed());
}

double BridgesApi::perimeter(int id) const {
    if(id < 0 || id >= static_cast<int>(pool_.size())) return 0.0;
    return pool_[static_cast<size_t>(id)].perimeter();
}

QJSValue BridgesApi::lines(int id, double perimeter, double depth) {
    if(id < 0 || id >= static_cast<int>(pool_.size())) return proxy_->engine()->newArray(0);
    return proxy_->linesFor(pool_[static_cast<size_t>(id)], perimeter, depth);
}

} // namespace Profile
