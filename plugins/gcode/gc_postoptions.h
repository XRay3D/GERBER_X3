/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "gc_post.h"

#include <QTreeView>

namespace GCode {

class PostOptionsModel;

// Параметры поста деревом «параметр -- значение». Строк в коде нет: группы,
// подписи, вид значения и его границы -- всё из описания, которое отдал сам
// пост (post.options), так что своему посту достаточно его объявить.
//
// Высота -- по содержимому: прокручивается вкладка, а не дерево в ней.
class PostOptionsView final : public QTreeView {
    PostOptionsModel* model_;

public:
    enum Column {
        Label,
        Value,
    };

    explicit PostOptionsView(QWidget* parent = nullptr);

    void setPost(const std::vector<Post::Option>& options, const QVariantMap& values);
    // Значения всех параметров по именам; недописанное в ячейке принимается.
    QVariantMap values();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
};

} // namespace GCode
