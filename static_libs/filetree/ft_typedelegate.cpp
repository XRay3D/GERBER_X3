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
#include "ft_typedelegate.h"

#include "abstract_file.h"
#include "project.h"

#include <QComboBox>

namespace FileTree {

TypeDelegate::TypeDelegate(QObject* parent)
    : QStyledItemDelegate{parent} {
}

QWidget* TypeDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem& /*option*/, const QModelIndex& /*index*/) const {
    auto comboBox = new QComboBox{parent};
    connect(comboBox, qOverload<int>(&QComboBox::activated), this, &TypeDelegate::emitCommitData);
    // Список раскрывается один раз -- здесь, а не в setEditorData: тот зовётся
    // и на каждый dataChanged. Отложенно -- чтобы вид успел поставить редактор.
    QMetaObject::invokeMethod(comboBox, &QComboBox::showPopup, Qt::QueuedConnection);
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

} // namespace FileTree

#include "moc_ft_typedelegate.cpp"
