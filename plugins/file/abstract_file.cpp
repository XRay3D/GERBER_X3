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
#include "abstract_file.h"
#include "gi_datasolid.h"
#include "graphicsview.h"
#include "project.h"

bool& AbstractFile::deferGraphics() {
    static thread_local bool defer{};
    return defer;
}

void AbstractFile::setTransform(const Transform& transform) {
    transform_ = transform;
    QTransform t{transform};
    for(auto&& ig: itemGroups_)
        for(auto&& gi: *ig)
            gi->setTransform(t);
    // Сдвинутый файл мог уйти за край сцены, а дальше края вид не прокрутить.
    if(auto* view = App::grViewPtr()) view->scheduleSceneRectUpdate();
}

namespace {

Gi::DataFill* fillAt(const std::vector<Gi::Group*>& groups, int group, int index) {
    if(group < 0 || std::cmp_greater_equal(group, groups.size())) return nullptr;
    const auto& items = *groups[group];
    if(index < 0 || std::cmp_greater_equal(index, items.size())) return nullptr;
    return dynamic_cast<Gi::DataFill*>(items[index].get());
}

} // namespace

const AbstractFile::ItemEdit* AbstractFile::itemEdit(int group, int index) const {
    auto it = r::find_if(itemEdits_, [=](const ItemEdit& e) { return e.group == group && e.index == index; });
    return it == itemEdits_.end() ? nullptr : &*it;
}

void AbstractFile::setItemRegion(int group, int index, const Geo::Polygons& region, bool edited) {
    auto* item = fillAt(itemGroups_, group, index);
    if(!item) return;
    std::erase_if(itemEdits_, [=](const ItemEdit& e) { return e.group == group && e.index == index; });
    if(edited) itemEdits_.push_back({group, index, region});
    item->setLocalRegion(region);
    if(region.empty()) item->setSelected(false);
}

void AbstractFile::applyItemEdits() {
    for(const ItemEdit& edit: itemEdits_)
        if(auto* item = fillAt(itemGroups_, edit.group, edit.index)) item->setLocalRegion(edit.region);
}

void TransformDialog::apply(int32_t id, const Transform& transform) {
    if(auto* file = App::project().file(id)) // могли уже закрыть
        file->setTransform(transform);
}
