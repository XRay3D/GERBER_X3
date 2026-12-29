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
#include "ft_sidedelegate.h"

#include "ft_comboeditor.h"

namespace FileTree {

SideDelegate::SideDelegate(QObject* parent)
    : QStyledItemDelegate{parent} {
}

QWidget* SideDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem& /*option*/, const QModelIndex& /*index*/) const {
    auto* comboBox = new ComboEditor{parent};
    comboBox->addItems(tr("Top|Bottom").split(u'|'));
    comboBox->setItemData(0, comboBox->size(), Qt::SizeHintRole);
    comboBox->setItemData(1, comboBox->size(), Qt::SizeHintRole);
    connect(comboBox, qOverload<int>(&QComboBox::activated), this, &SideDelegate::emitCommitData);
    connect(comboBox, &ComboEditor::closed, this, &SideDelegate::emitClose);
    return comboBox;
}

void SideDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const {
    auto* comboBox = qobject_cast<QComboBox*>(editor);
    if(!comboBox)
        return;
    comboBox->setCurrentIndex(index.data(Qt::EditRole).toInt());
}

void SideDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const {
    auto* comboBox = qobject_cast<QComboBox*>(editor);
    if(!comboBox)
        return;
    model->setData(index, bool(comboBox->currentIndex()));
}

void SideDelegate::emitCommitData() {
    auto* editor = qobject_cast<QWidget*>(sender());
    emit commitData(editor);
    emit closeEditor(editor);
}

void SideDelegate::emitClose() { emit closeEditor(qobject_cast<QWidget*>(sender())); }

} // namespace FileTree

#include "moc_ft_sidedelegate.cpp"
