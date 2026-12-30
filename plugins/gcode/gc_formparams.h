/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.1.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include "commandline.h"
#include "tool.h"

#include <vector>

class DepthForm;
class QAbstractButton;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QWidget;
class ToolSelectorForm;

namespace GCode {

// Параметр команды сценария, привязанный к полю формы. Своих значений у
// сценария нет: он заполняет ту же форму, что и человек, и пределы, умолчания
// и связи полей у них общие.
struct FormParam : Cli::Param {
    std::function<void(const QStringList&)> set{}; // значений больше одного -- только у many
    std::function<void()> reset{};                 // стандартное значение
    // Поле погашено или скрыто -- параметр при таких настройках не действует, и
    // сценарию, который его задал, надо об этом сказать.
    QWidget* widget{};
};

using FormParams = std::vector<FormParam>;

namespace Field {

// min -- наименьшая глубина: нулевая нужна только там, где глубина -- уровень, а не рез.
GGCORE_EXPORT FormParam depth(DepthForm* form, double min = 0.001);
GGCORE_EXPORT FormParam number(const QString& name, const QString& help, QDoubleSpinBox* box);
GGCORE_EXPORT FormParam number(const QString& name, const QString& help, QSpinBox* box);
GGCORE_EXPORT FormParam flag(const QString& name, const QString& help, QAbstractButton* button);
GGCORE_EXPORT FormParam choice(const QString& name, const QString& help, std::vector<std::pair<QString, QAbstractButton*>> buttons);
GGCORE_EXPORT FormParam choice(const QString& name, const QString& help, QComboBox* box, QStringList words);
GGCORE_EXPORT FormParam tool(ToolSelectorForm* form);

} // namespace Field

// Инструмент из базы по имени или номеру.
GGCORE_EXPORT const Tool& findTool(const QString& name, const QString& value);

// Файл проекта из списка формы (данные строки -- его id) по имени.
GGCORE_EXPORT FormParam sourceFileParam(QComboBox* box, const QString& help);

// Диаметры через запятую.
GGCORE_EXPORT std::vector<double> toDiameters(const QString& name, const QString& value);
// Тот же диаметр: в подписях форм он записан с точностью до тысячных.
inline bool sameDiameter(double a, double b) { return std::abs(a - b) < 0.0011; }

} // namespace GCode
