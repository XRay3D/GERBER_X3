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

#include <QJSValue>
#include <QStringList>
#include <QTreeView>
#include <QVariant>

#include <optional>
#include <vector>

namespace GCode {

// Параметр, объявленный сценарием (список options): постом -- что у этого
// станка бывает включено или нет, сценарием обработки или вставки -- его
// настройки. Поля в окне и параметры командной строки строятся по этому
// описанию, значения приходят в функции сценария по именам.
struct GGCORE_EXPORT Option {
    enum Type {
        Bool,
        Number,
        Choice,
        Text,
    };
    QString name;  // coolant, drillCycles
    QString label; // на языке программы
    QString english;
    QString tip; // подсказка, если сценарий её дал
    // Группы, в которые сценарий положил параметр, от внешней к внутренней.
    // Это только раскладка в окне: имя и значение от группы не зависят.
    QStringList path;
    QStringList pathEnglish;
    Type type{};
    QVariant byDefault;
    QStringList values;  // Choice
    double min{}, max{}; // Number
    double step{1.0};
    int decimals{3};

    // Значение из настроек либо из командной строки; негодное -- nullopt.
    std::optional<QVariant> accept(const QVariant& value) const;
};

// Список options сценария. Элемент с `group` и своим `options` -- группа, и так
// на любую глубину; наружу параметры идут одним списком в порядке объявления,
// а группы остаются у каждого в path. owner -- чей список, для предупреждений.
GGCORE_EXPORT std::vector<Option> readOptions(const QJSValue& list, const QString& owner);

// Значение из текста командной строки; негодное -- Cli::UsageError. name --
// как параметр назван в команде.
GGCORE_EXPORT QVariant optionValue(const Option& option, const QString& name, const QString& text);
// coolantMist -> coolant-mist: так параметры сценариев пишутся в командах.
GGCORE_EXPORT QString kebab(const QString& name);

// Значения по именам: принятые из values, остальные -- умолчания.
GGCORE_EXPORT QVariantMap optionValues(const std::vector<Option>& options, const QVariantMap& values = {});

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
