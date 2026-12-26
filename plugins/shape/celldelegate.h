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
#pragma once

#include "doublespinbox.h"
#include "shapepluginin.h"

#include <QStyledItemDelegate>
#include <set>

namespace Shapes {

// Ячейка таблицы фигуры: число, которое уходит в фигуру на каждое изменение,
// а не по закрытию редактора. Модель отдаёт множество значений выделенных
// фигур. Наследник создаёт поле со своими границами и отдаёт его track().
class CellDelegate : public QStyledItemDelegate {
    mutable double last{};
    bool committing{};

public:
    using QStyledItemDelegate::QStyledItemDelegate;

    // QAbstractItemDelegate interface
    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        // Своя же запись возвращается сюда через dataChanged. Переписать ею
        // текст -- оборвать набор: «0.5» кончался бы на «0.000».
        if(committing) return;
        auto* dsbx = static_cast<QDoubleSpinBox*>(editor);
        // Пустое множество -- ни одной выделенной фигуры (идёт рисование).
        if(auto set = index.data(Qt::EditRole).value<std::set<double>>(); !set.empty())
            dsbx->setValue(*set.begin());
        // Сравниваем с тем, что спинбокс реально показал (после округления и
        // обрезки диапазоном), иначе уход фокуса записал бы округлённое значение.
        last = dsbx->value();
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override {
        const double value = static_cast<QDoubleSpinBox*>(editor)->value();
        if(qFuzzyCompare(last, value)) return;
        last = value;
        model->setData(index, value);
    }

protected:
    QWidget* track(QDoubleSpinBox* dsbx) const {
        AbstractShape::newEditSession(); // набор в одной ячейке -- один шаг отмены
        watchField(dsbx);
        connect(dsbx, &QDoubleSpinBox::valueChanged, this, [this, dsbx] {
            auto* self = const_cast<CellDelegate*>(this);
            self->committing = true;
            emit self->commitData(dsbx);
            self->committing = false;
        });
        return dsbx;
    }
};

} // namespace Shapes
