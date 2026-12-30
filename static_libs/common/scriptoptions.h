/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include <QString>
#include <QStringList>
#include <QVariant>
#include <optional>
#include <vector>

class QJSValue;

namespace ScriptApi {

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

// Значения по именам: принятые из values, остальные -- умолчания.
GGCORE_EXPORT QVariantMap optionValues(const std::vector<Option>& options, const QVariantMap& values = {});

} // namespace ScriptApi
