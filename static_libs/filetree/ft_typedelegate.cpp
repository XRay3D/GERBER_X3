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
#include "ft_typedelegate.h"

#include "abstract_file.h"
#include "ft_comboeditor.h"
#include "project.h"

namespace FileTree {

TypeDelegate::TypeDelegate(QObject* parent)
    : QStyledItemDelegate{parent} {
}

QWidget* TypeDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem& /*option*/, const QModelIndex& /*index*/) const {
    auto comboBox = new ComboEditor{parent};
    connect(comboBox, qOverload<int>(&QComboBox::activated), this, &TypeDelegate::emitCommitData);
    connect(comboBox, &ComboEditor::closed, this, &TypeDelegate::emitClose);
    return comboBox;
}

void TypeDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const {
    auto comboBox = qobject_cast<QComboBox*>(editor);
    comboBox->clear();
    int ctr{};
    for(auto& [id, name, toolTip]: App::project().file(index.data(Qt::UserRole).toInt())->displayedTypes()) {
        if(id < 0)
            continue;
        comboBox->addItem(name, id);
        comboBox->setItemData(ctr, comboBox->size(), Qt::SizeHintRole);
        comboBox->setItemData(ctr, {name + u'\n' + toolTip}, Qt::ToolTipRole);
        ++ctr;
    }
    comboBox->setCurrentIndex(index.data(Qt::EditRole).toInt());
}

void TypeDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const {
    auto comboBox = qobject_cast<QComboBox*>(editor);
    model->setData(index, comboBox->currentData());
}

void TypeDelegate::emitCommitData() {
    auto* editor = qobject_cast<QWidget*>(sender());
    emit commitData(editor);
    emit closeEditor(editor);
}

void TypeDelegate::emitClose() { emit closeEditor(qobject_cast<QWidget*>(sender())); }

} // namespace FileTree

#include "moc_ft_typedelegate.cpp"
