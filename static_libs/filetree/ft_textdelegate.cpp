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
#include "ft_textdelegate.h"

#include <QLineEdit>

namespace FileTree {

TextDelegate::TextDelegate(QObject* parent)
    : QStyledItemDelegate{parent} {
}

QWidget* TextDelegate::createEditor(QWidget* parent, const QStyleOptionViewItem& option, const QModelIndex& /*index*/) const {
    auto* le = new QLineEdit{parent};
    rect_ = option.rect;
    // Имя уходит в модель один раз -- по Enter или уходу из поля (это делает
    // базовый делегат). Фиксация на каждую букву возвращалась из модели через
    // dataChanged обратно в открытый редактор и портила ввод.
    return le;
}

void TextDelegate::setEditorData(QWidget* editor, const QModelIndex& index) const {
    auto* le = qobject_cast<QLineEdit*>(editor);
    le->setGeometry(rect_);
    le->setText(index.data(Qt::EditRole).toString());
}

void TextDelegate::setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const {
    auto* le = qobject_cast<QLineEdit*>(editor);
    model->setData(index, le->text());
}

} // namespace FileTree

#include "moc_ft_textdelegate.cpp"
