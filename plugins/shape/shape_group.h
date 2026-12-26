/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.14                                                          *
 * Date      :  December 26, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <ft_node.h>

namespace Shapes {

// Папка группы в дереве -- «Фигуры / Группа N». Своих данных у неё нет: номер
// группы хранят сами фигуры, а папка появляется и исчезает вместе с ними
// (см. FileTree::Model::placeShape).
class GroupNode final : public FileTree::Node {
public:
    explicit GroupNode(int32_t group);

    // FileTree::Node interface
    QVariant data(const QModelIndex& index, int role) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    void menu(QMenu& menu, FileTree::View* tv) override;
    void beforeRemove() override;

private:
    std::vector<class AbstractShape*> shapes() const;
};

} // namespace Shapes
