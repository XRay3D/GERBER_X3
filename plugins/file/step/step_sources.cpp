/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "step_sources.h"

#include <QFileInfo>

namespace Step {

Sources::Registry& Sources::registry() {
    static Registry registry;
    return registry;
}

std::shared_ptr<const Model> Sources::model(const QString& path, const QDateTime& modified) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    const auto it = sources.find(path);
    if(it == sources.end() || !it->second.model) return {};
    // Файла на диске уже нет -- остаётся то, что прочитано.
    return !modified.isValid() || it->second.modified == modified ? it->second.model : nullptr;
}

void Sources::keep(const QString& path, std::shared_ptr<const Model> model, const QDateTime& modified) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    Source& source = sources[path];
    source.model = std::move(model);
    source.modified = modified;
}

Bodies Sources::wanted(const QString& path) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    const auto it = sources.find(path);
    return it == sources.end() ? Bodies{} : it->second.wanted;
}

void Sources::shown(const QString& path, const Bodies& bodies) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    Source& source = sources[path];
    // Пока виды считались, отметку могли сменить ещё раз -- её не теряем.
    const bool same = r::equal(source.wanted, bodies, {}, &Body::name, &Body::name);
    if(!source.shown || !same) source.wanted = bodies;
    source.shown = bodies;
    source.busy = false;
}

void Sources::want(const QString& path, size_t body, bool on) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    if(const auto it = sources.find(path); it != sources.end() && body < it->second.wanted.size()) it->second.wanted[body].on = on;
}

bool Sources::available(const QString& path) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    const auto it = sources.find(path);
    return (it != sources.end() && it->second.model) || QFileInfo::exists(path);
}

void Sources::begin(const QString& path) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    sources[path].busy = true;
}

bool Sources::busy(const QString& path) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    const auto it = sources.find(path);
    return it != sources.end() && it->second.busy;
}

void Sources::revert(const QString& path) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    const auto it = sources.find(path);
    if(it == sources.end()) return;
    if(!it->second.shown) return void(sources.erase(it)); // файл так и не открылся
    it->second.wanted = *it->second.shown;
    it->second.busy = false;
}

void Sources::forget(const QString& path) {
    auto& [mutex, sources] = registry();
    std::lock_guard lock{mutex};
    sources.erase(path);
}

} // namespace Step
