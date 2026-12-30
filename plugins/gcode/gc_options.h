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

#include "ggcore_export.h"
#include "scriptoptions.h"

#include <QTreeView>

#include <vector>

namespace GCode {

// Параметры объявляют все скрипты одинаково (scriptoptions.h); здесь -- окно и
// командная строка.
using ScriptApi::Option;
using ScriptApi::optionValues;
using ScriptApi::readOptions;

// Значение из текста командной строки; негодное -- Cli::UsageError. name --
// как параметр назван в команде.
GGCORE_EXPORT QVariant optionValue(const Option& option, const QString& name, const QString& text);
// coolantMist -> coolant-mist: так параметры сценариев пишутся в командах.
GGCORE_EXPORT QString kebab(const QString& name);

class OptionsModel;

// Параметры сценария деревом «параметр -- значение». Строк в коде нет: группы,
// подписи, вид значения и его границы -- всё из описания, которое отдал сам
// сценарий (options), так что своему посту или обработке достаточно его
// объявить.
//
// Высота -- по содержимому: прокручивается вкладка, а не дерево в ней.
class GGCORE_EXPORT OptionsView final : public QTreeView {
    OptionsModel* model_;

public:
    enum Column {
        Label,
        Value,
    };

    explicit OptionsView(QWidget* parent = nullptr);

    void setOptions(const std::vector<Option>& options, const QVariantMap& values);
    const std::vector<Option>& options() const;
    // Одно значение по имени; негодное или чужое имя -- false.
    bool setValue(const QString& name, const QVariant& value);
    // Значения всех параметров по именам; недописанное в ячейке принимается.
    QVariantMap values();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
};

} // namespace GCode
