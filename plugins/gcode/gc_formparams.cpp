/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.1                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "gc_formparams.h"

#include "app.h"
#include "depthform.h"
#include "tool_selectorform.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QSpinBox>

namespace GCode {

namespace {

void checkRange(const QString& name, double value, double min, double max) {
    if(value < min - 1e-9 || value > max + 1e-9)
        throw Cli::UsageError{u"%1: %2 is out of range %3 ... %4"_s
                .arg(name, Cli::number(value), Cli::number(min), Cli::number(max))};
}

} // namespace

namespace Field {

FormParam depth(DepthForm* form, double min) {
    // Кому глубину дают выделенные объекты, решает форма (setAutoAvailable).
    const bool canAuto = form->isAutoAvailable();
    FormParam param{
        {.name = u"depth"_s,
         .value = canAuto ? u"<mm>|copper|board|auto"_s : u"<mm>|copper|board"_s,
         .help = canAuto
             ? u"cutting depth; copper and board take the thickness from the project, auto - the depth of the selected items or holes, a toolpath for each depth"_s
             : u"cutting depth; copper and board take the thickness from the project"_s,
         .required = true}
    };
    param.set = [form, min, canAuto](const QStringList& values) {
        const QString& value = values.last();
        if(canAuto && value == u"auto") return form->setSource(DepthForm::Auto);
        if(value == u"copper") return form->setSource(DepthForm::Copper);
        if(value == u"board") return form->setSource(DepthForm::Board);
        const double depth = Cli::toNumber(u"depth"_s, value);
        checkRange(u"depth"_s, depth, min, 100.0);
        form->setValue(depth);
    };
    param.widget = form;
    return param;
}

FormParam number(const QString& name, const QString& help, QDoubleSpinBox* box) {
    const double initial = box->value();
    FormParam param{
        {.name = name, .value = u"<%1...%2>"_s.arg(Cli::number(box->minimum()), Cli::number(box->maximum())), .help = help, .byDefault = Cli::number(initial)}
    };
    param.set = [name, box](const QStringList& values) {
        const double value = Cli::toNumber(name, values.last());
        checkRange(name, value, box->minimum(), box->maximum());
        box->setValue(value);
        // Поле округлило бы молча, а форма -- подправила вслед за другими полями.
        const double shift = std::abs(box->value() - value);
        if(shift > 0.5 * std::pow(10.0, -box->decimals()) + 1e-9)
            throw Cli::UsageError{u"%1: %2 is not possible with these settings, the nearest is %3"_s.arg(name, values.last(), Cli::number(box->value()))};
        if(shift > 1e-9)
            throw Cli::UsageError{u"%1: %2, no more than %3 digits after the point"_s.arg(name, values.last()).arg(box->decimals())};
    };
    param.reset = [box, initial] { box->setValue(initial); };
    param.widget = box;
    return param;
}

FormParam number(const QString& name, const QString& help, QSpinBox* box) {
    const int initial = box->value();
    FormParam param{
        {.name = name, .value = u"<%1...%2>"_s.arg(box->minimum()).arg(box->maximum()), .help = help, .byDefault = QString::number(initial)}
    };
    param.set = [name, box](const QStringList& values) {
        const int value = Cli::toInt(name, values.last());
        checkRange(name, value, box->minimum(), box->maximum());
        box->setValue(value);
    };
    param.reset = [box, initial] { box->setValue(initial); };
    param.widget = box;
    return param;
}

FormParam flag(const QString& name, const QString& help, QAbstractButton* button) {
    const bool initial = button->isChecked();
    FormParam param{
        {.name = name, .value = u"yes|no"_s, .help = help, .byDefault = initial ? u"yes"_s : u"no"_s}
    };
    param.set = [name, button](const QStringList& values) { button->setChecked(Cli::toBool(name, values.last())); };
    param.reset = [button, initial] { button->setChecked(initial); };
    param.widget = button;
    return param;
}

FormParam choice(const QString& name, const QString& help, std::vector<std::pair<QString, QAbstractButton*>> buttons) {
    QStringList words;
    qsizetype initial{};
    for(const auto& [word, button]: buttons) {
        if(button->isChecked()) initial = words.size();
        words << word;
    }
    FormParam param{
        {.name = name, .value = words.join(u'|'), .help = help, .byDefault = words[initial]}
    };
    // click(), а не setChecked(): сторону, направление и имя формы меняют по
    // clicked. Погашенную кнопку click() не трогает.
    param.set = [name, words, buttons](const QStringList& values) {
        auto* button = buttons[size_t(Cli::toChoice(name, values.last(), words))].second;
        button->click();
        if(!button->isChecked()) throw Cli::UsageError{u"%1=%2 is not available with these settings"_s.arg(name, values.last())};
    };
    param.reset = [button = buttons[size_t(initial)].second] {
        button->setChecked(true);
        button->click();
    };
    param.widget = buttons.front().second;
    return param;
}

FormParam choice(const QString& name, const QString& help, QComboBox* box, QStringList words) {
    const int initial = box->currentIndex();
    FormParam param{
        {.name = name, .value = words.join(u'|'), .help = help, .byDefault = words.value(initial)}
    };
    param.set = [name, words, box](const QStringList& values) { box->setCurrentIndex(Cli::toChoice(name, values.last(), words)); };
    param.reset = [box, initial] { box->setCurrentIndex(initial); };
    param.widget = box;
    return param;
}

FormParam tool(ToolSelectorForm* form) {
    FormParam param{
        {.name = u"tool"_s, .value = u"<name|id>"_s, .help = u"tool from the tool database, see the \"tools\" command"_s, .required = true}
    };
    param.set = [form](const QStringList& values) { form->setTool(findTool(u"tool"_s, values.last())); };
    return param;
}

} // namespace Field

const Tool& findTool(const QString& name, const QString& value) {
    std::vector<const Tool*> found;
    for(const auto& [id, tool]: App::toolHolder().tools())
        if(id > Tool::ID::Null && tool.type() != Tool::Group && tool.name() == value) found.push_back(&tool);
    if(found.size() == 1) return *found.front();
    if(!found.empty()) {
        QStringList ids;
        for(const Tool* tool: found) ids << QString::number(int(tool->id()));
        throw Cli::UsageError{u"%1: several tools are named \"%2\", use the id: %3"_s.arg(name, value, ids.join(u", "_s))};
    }
    bool ok{};
    const auto id = Tool::ID{value.toInt(&ok)};
    if(const Tool* tool = ok && id > Tool::ID::Null ? App::toolHolder().find(id) : nullptr; tool && tool->type() != Tool::Group)
        return *tool;
    throw Cli::UsageError{u"%1: there is no tool \"%2\" in the tool database"_s.arg(name, value)};
}

FormParam sourceFileParam(QComboBox* box, const QString& help) {
    FormParam param{
        {.name = u"file"_s, .value = u"<name>"_s, .help = help, .byDefault = u"the only suitable one"_s}
    };
    auto names = [box] {
        QStringList names;
        for(int i{}; i < box->count(); ++i) names << box->itemText(i);
        return names;
    };
    param.set = [box, names](const QStringList& values) {
        const QString& value = values.last();
        const int index = value == u"circles" ? box->findData(-1) : box->findText(value, Qt::MatchExactly);
        if(index < 0) throw Cli::UsageError{u"file: \"%1\" is not suitable here; there are: %2"_s.arg(value, names().join(u", "_s))};
        box->setCurrentIndex(index);
    };
    param.reset = [box, names] {
        if(box->count() > 1) throw Cli::UsageError{u"file: name one of %1"_s.arg(names().join(u", "_s))};
    };
    return param;
}

std::vector<double> toDiameters(const QString& name, const QString& value) {
    std::vector<double> diameters;
    for(const QString& part: value.split(u',')) diameters.push_back(Cli::toNumber(name, part.trimmed()));
    return diameters;
}

} // namespace GCode
