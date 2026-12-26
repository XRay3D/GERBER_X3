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
#include "shape_group.h"
#include "abstract_shape.h"
#include "ft_model.h"
#include "shape_ops.h"

#include <QMenu>
#include <QTimer>
#include <QUndoStack>

namespace Shapes {

GroupNode::GroupNode(int32_t group)
    : FileTree::Node{FileTree::Folder} { setId(group); }

std::vector<AbstractShape*> GroupNode::shapes() const {
    return {std::from_range, childs | v::transform([](const auto& child) { return static_cast<AbstractShape*>(child.get()); })};
}

QVariant GroupNode::data(const QModelIndex& index, int role) const {
    // Галочка одна на всех: стоит, снята или наполовину.
    auto common = [this](auto test) {
        const auto list = shapes();
        const auto count = r::count_if(list, test);
        return !count ? Qt::Unchecked : count == std::ssize(list) ? Qt::Checked : Qt::PartiallyChecked;
    };
    switch(role) {
    case FileTree::Id         : return id();
    case FileTree::NodeType   : return FileTree::PathGroup; // не Folder: меню своё, а не папки типа
    case FileTree::ContentType: return FileTree::AbstractShape;
    default                   : break;
    }
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::DisplayRole   : return QObject::tr("Group %1").arg(id());
        case Qt::DecorationRole: return QIcon::fromTheme(u"object-group"_s);
        case Qt::CheckStateRole: return common([](const AbstractShape* s) { return s->isVisible(); });
        }
        break;
    case FileTree::Column::ItemsType:
        switch(role) {
        case Qt::DisplayRole   : return QObject::tr("Editable");
        case Qt::CheckStateRole: return common([](const AbstractShape* s) { return s->isEditable(); });
        }
        break;
    default: break;
    }
    return {};
}

bool GroupNode::setData(const QModelIndex& index, const QVariant& value, int role) {
    const bool on = role == Qt::CheckStateRole ? value.value<Qt::CheckState>() == Qt::Checked : value.toBool();
    const auto column = FileTree::Column(index.column());
    if(role == FileTree::Select)
        for(AbstractShape* shape: shapes()) shape->setSelected(on && shape->isVisible());
    else if(role == Qt::CheckStateRole && column == FileTree::Column::NameColorVisible)
        for(AbstractShape* shape: shapes()) shape->setVisible(on);
    else if(role == Qt::CheckStateRole && column == FileTree::Column::ItemsType)
        for(AbstractShape* shape: shapes()) shape->setEditable(on);
    else
        return false;
    if(role == Qt::CheckStateRole)
        for(AbstractShape* shape: shapes()) App::fileModel().updateNode(shape);
    return true;
}

Qt::ItemFlags GroupNode::flags(const QModelIndex& index) const {
    const Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    return index.column() == FileTree::Column::Side ? flags : flags | Qt::ItemIsUserCheckable;
}

void GroupNode::menu(QMenu& menu, FileTree::View* /*tv*/) {
    // Оба пункта убирают и саму папку, а меню открыто её же строкой: после него.
    menu.addAction(QIcon::fromTheme(u"object-ungroup"_s), QObject::tr("Ungroup"),
        [this] { QTimer::singleShot(0, [group = id()] { ungroup(std::array{group}); }); });
    menu.addAction(QIcon::fromTheme(u"edit-delete"_s), QObject::tr("Delete Group"), [this] {
        QTimer::singleShot(0, [index = QPersistentModelIndex{index()}] {
            if(index.isValid()) App::fileModel().removeRow(index.row(), index.parent());
        });
    });
}

void GroupNode::beforeRemove() {
    if(childs.empty()) return; // опустевшую папку убирает само дерево
    App::undoStack().beginMacro(QObject::tr("Delete shapes"));
    for(AbstractShape* shape: shapes()) shape->beforeRemove();
    App::undoStack().endMacro();
}

} // namespace Shapes
