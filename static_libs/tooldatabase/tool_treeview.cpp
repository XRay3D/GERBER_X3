/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "tool_treeview.h"
#include "tool_item.h"

#include <QFile>
#include <QHeaderView>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>

ToolTreeView::ToolTreeView(QWidget* parent)
    : QTreeView{parent} {
    setDragDropMode(QAbstractItemView::InternalMove);
    setDefaultDropAction(Qt::MoveAction);
    setAlternatingRowColors(true);
    setAnimated(true);

    model_ = new ToolModel{this};
    setModel(model_); // NOTE V1053. Calling the 'foo' virtual function in the constructor/destructor may lead to unexpected result at runtime.
    connect(selectionModel(), &QItemSelectionModel::selectionChanged, this, &ToolTreeView::updateActions);
    header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    header()->setSectionResizeMode(1, QHeaderView::Stretch);
    setMinimumWidth(400);
    setIconSize(QSize(24, 24));
}

void ToolTreeView::newGroup() {
    // Дети есть только у столбца 0, а текущей бывает любая ячейка строки.
    QModelIndex index = selectionModel()->currentIndex().siblingAtColumn(0);
    if(index.data(Qt::UserRole).toInt())
        index = index.parent();
    if(!model_->insertRows(0, 1, index))
        return;
    index = model_->index(0, 0, index);
    model_->setData(index, tr("New Group"), Qt::EditRole);
    selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
}

void ToolTreeView::newTool() {
    QModelIndex index = selectionModel()->currentIndex().siblingAtColumn(0);
    if(index.data(Qt::UserRole).toInt())
        index = index.parent();
    if(!model_->insertRows(index.data(Qt::UserRole + 1).toInt(), 1, index))
        return;

    ToolItem* item = nullptr;

    if(!index.isValid())
        item = static_cast<ToolItem*>(model_->index(0, 0, index).internalPointer());
    else
        item = static_cast<ToolItem*>(index.internalPointer())->lastChild();

    if(item) {
        item->setIsTool();
        item->tool().setName(tr("New Tool ") + QString::number(+item->toolId()));
        model_->itemChanged(item);
        index = model_->createIndex(item->row(), 0, item);
        selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
    }
}

void ToolTreeView::deleteItem() {
    if(QMessageBox::question(this, tr("Warning"), tr("Are you sure you want to delete the item and all content?"), QMessageBox::Yes, QMessageBox::No) == QMessageBox::No)
        return;
    QModelIndex index = selectionModel()->currentIndex();
    if(model_->removeRows(index.row(), 1, index.parent()))
        updateActions();
}

void ToolTreeView::copyTool() {
    QModelIndex index = selectionModel()->currentIndex();
    ToolItem* itemSrc = static_cast<ToolItem*>(index.internalPointer());
    if(!itemSrc || !itemSrc->isTool())
        return;
    if(!model_->insertRows(index.row() + 1, 1, index.parent()))
        return;

    index = index.sibling(index.row() + 1, 0);

    ToolItem* itemDst = static_cast<ToolItem*>(index.internalPointer());
    itemDst->setIsTool();
    const Tool::ID newId = itemDst->toolId();
    itemDst->tool() = itemSrc->tool();
    // Присваивание Tool целиком тащит и id источника -- вернуть только что
    // выданный свежий id, иначе копия дублирует id оригинала.
    itemDst->tool().setId(newId);
    model_->itemChanged(itemDst);
    selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
}

void ToolTreeView::updateActions() {
    QModelIndex index = selectionModel()->currentIndex();
    ToolItem* item = static_cast<ToolItem*>(index.internalPointer());
    buttons_[Delete]->setEnabled(!selectionModel()->selection().isEmpty());
    if(item) {
        buttons_[Copy]->setEnabled(item->isTool());
    } else
        buttons_[Copy]->setEnabled(false);
    emit itemSelected(item);
    expandAll();
}

void ToolTreeView::setButtons(const std::vector<QPushButton*>& buttons) {
    buttons_ = buttons;
    connect(buttons_[Copy], &QPushButton::clicked, this, &ToolTreeView::copyTool);
    connect(buttons_[Delete], &QPushButton::clicked, this, &ToolTreeView::deleteItem);
    connect(buttons_[New], &QPushButton::clicked, this, &ToolTreeView::newTool);
    connect(buttons_[NewGroup], &QPushButton::clicked, this, &ToolTreeView::newGroup);
    updateActions();
}

void ToolTreeView::updateItem() {
    for(const QModelIndex& index: selectionModel()->selectedRows())
        model_->itemChanged(static_cast<ToolItem*>(index.internalPointer()));
    resizeColumnToContents(0);
}

#include "moc_tool_treeview.cpp"
