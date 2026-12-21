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
#include "graphicsview.h"
#include "project.h"

void AbstractFile::setTransform(const Transform& transform) {
    transform_ = transform;
    QTransform t{transform};
    for(auto&& ig: itemGroups_)
        for(auto&& gi: *ig)
            gi->setTransform(t);
    // Сдвинутый файл мог уйти за край сцены, а дальше края вид не прокрутить.
    if(auto* view = App::grViewPtr()) view->scheduleSceneRectUpdate();
}

void TransformDialog::apply(int32_t id, const Transform& transform) {
    if(auto* file = App::project().file(id)) // могли уже закрыть
        file->setTransform(transform);
}
