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
#include "gi_datapath.h"
#include "gi_datasolid.h"
#include "graphicsview.h"
#include "project.h"

bool& AbstractFile::deferGraphics() {
    static thread_local bool defer{};
    return defer;
}

void AbstractFile::setTransform(const Transform& transform) {
    transform_ = transform;
    for(size_t group{}; auto&& ig: itemGroups_) {
        const QTransform t = groupTransform(group++);
        for(auto&& gi: *ig)
            gi->setTransform(t);
    }
    // Сдвинутый файл мог уйти за край сцены, а дальше края вид не прокрутить.
    if(auto* view = App::grViewPtr()) view->scheduleSceneRectUpdate();
}

namespace {

void show(const std::vector<Gi::Group*>& groups, const AbstractFile::ItemEdit& edit) {
    if(edit.group < 0 || std::cmp_greater_equal(edit.group, groups.size())) return;
    const auto& items = *groups[edit.group];
    if(edit.index < 0 || std::cmp_greater_equal(edit.index, items.size())) return;
    Gi::Item* item = items[edit.index].get();
    if(auto* fill = dynamic_cast<Gi::DataFill*>(item)) {
        fill->setLocalRegion(edit.region);
        if(edit.region.empty()) fill->setSelected(false);
    } else if(auto* path = dynamic_cast<Gi::DataPath*>(item)) {
        path->setLocalCurves(edit.lines);
    }
}

} // namespace

const AbstractFile::ItemEdit* AbstractFile::itemEdit(int group, int index) const {
    auto it = r::find_if(itemEdits_, [=](const ItemEdit& e) { return e.group == group && e.index == index; });
    return it == itemEdits_.end() ? nullptr : &*it;
}

void AbstractFile::setItemEdit(const ItemEdit& edit, bool edited) {
    std::erase_if(itemEdits_, [&](const ItemEdit& e) { return e.group == edit.group && e.index == edit.index; });
    if(edited) itemEdits_.push_back(edit);
    show(itemGroups_, edit);
}

void AbstractFile::applyItemEdits() {
    for(const ItemEdit& edit: itemEdits_) show(itemGroups_, edit);
}

void TransformDialog::apply(int32_t id, const Transform& transform) {
    if(auto* file = App::project().file(id)) // могли уже закрыть
        file->setTransform(transform);
}
