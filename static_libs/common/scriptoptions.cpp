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
#include "scriptoptions.h"

#include <QJSValue>
#include <QLocale>
#include <QSettings>
#include <algorithm>
#include <array>

using namespace Qt::Literals;

namespace ScriptApi {

namespace {

QString textOr(const QJSValue& obj, const QString& key, const QString& def) {
    auto v = obj.property(key);
    return v.isString() ? v.toString() : def;
}

// Подпись -- строка либо по языкам: {en: "...", ru: "..."}. Первой идёт на
// языке программы, второй английская.
std::pair<QString, QString> localized(const QJSValue& text, const QString& language, const QString& fallback) {
    if(text.isString()) return {text.toString(), text.toString()};
    const QString english = textOr(text, u"en"_s, fallback);
    return {textOr(text, language, english), english};
}

void readOptions(const QJSValue& list, const QString& owner, const QString& language,
    const QStringList& path, const QStringList& pathEnglish, std::vector<Option>& options) {
    const int count = list.isArray() ? list.property(u"length"_s).toInt() : 0;
    for(int i{}; i < count; ++i) {
        const QJSValue obj = list.property(i);
        if(obj.hasProperty(u"group"_s)) {
            const auto [title, english] = localized(obj.property(u"group"_s), language, {});
            if(title.isEmpty())
                qWarning().noquote() << "Script" << owner << "a group without a title, its options are shown outside";
            readOptions(obj.property(u"options"_s), owner, language,
                title.isEmpty() ? path : path + QStringList{title},
                title.isEmpty() ? pathEnglish : pathEnglish + QStringList{english}, options);
            continue;
        }
        Option option;
        option.name = textOr(obj, u"name"_s, {});
        option.path = path;
        option.pathEnglish = pathEnglish;
        const QString type = textOr(obj, u"type"_s, u"bool"_s);
        const QJSValue values = obj.property(u"values"_s);
        for(int k{}, n = values.isArray() ? values.property(u"length"_s).toInt() : 0; k < n; ++k) {
            // Вариант -- строка либо {value: "short", label: {en: "...", ru: "..."}}.
            const QJSValue item = values.property(k);
            option.values << (item.isObject() ? item.property(u"value"_s) : item).toString();
            option.titles << localized(item.property(u"label"_s), language, option.values.back()).first;
        }

        std::tie(option.label, option.english) = localized(obj.property(u"label"_s), language, option.name);
        option.tip = localized(obj.property(u"tip"_s), language, {}).first;

        auto number = [&obj](const QString& name, double byDefault) {
            const auto v = obj.property(name);
            return v.isNumber() ? v.toNumber() : byDefault;
        };
        option.min = number(u"min"_s, 0.0);
        option.max = number(u"max"_s, 1000000.0);
        option.step = number(u"step"_s, 1.0);
        option.decimals = std::clamp(int(number(u"decimals"_s, 3.0)), 0, 9);

        static constexpr std::array names{u"bool"_sv, u"number"_sv, u"choice"_sv, u"text"_sv};
        const auto at = std::ranges::find(names, QStringView{type});
        option.type = Option::Type(at - names.begin());
        if(option.name.isEmpty() || at == names.end() || (option.type == Option::Choice && option.values.isEmpty())) {
            qWarning().noquote() << "Script" << owner << "option" << (option.name.isEmpty() ? QString::number(i) : option.name)
                                 << "is described incorrectly and is skipped";
            continue;
        }
        // Значение у параметра одно, в какой бы группе он ни лежал.
        if(std::ranges::contains(options, option.name, &Option::name)) {
            qWarning().noquote() << "Script" << owner << "option" << option.name << "is declared twice, the second one is skipped";
            continue;
        }
        const QJSValue initial = obj.property(u"default"_s);
        const QVariant fallback[]{false, option.min, option.values.value(0), QString{}};
        option.byDefault = option.accept(initial.toVariant()).value_or(fallback[option.type]);
        options.push_back(std::move(option));
    }
}

} // namespace

std::vector<Option> readOptions(const QJSValue& list, const QString& owner) {
    std::vector<Option> options;
    const QString language = QSettings{}.value(u"MainWindow/locale"_s, QLocale{}.name()).toString().left(2);
    readOptions(list, owner, language, {}, {}, options);
    return options;
}

void writeOptions(const QString& group, const std::vector<Option>& options, const QVariantMap& values) {
    QSettings settings;
    for(const Option& option: options) {
        if(!values.contains(option.name)) continue;
        const QString key = group + u'/' + option.name;
        const auto value = option.accept(values[option.name]);
        if(!value || *value == option.byDefault)
            settings.remove(key);
        else
            settings.setValue(key, *value);
    }
}

QVariantMap readOptionValues(const QString& group, const std::vector<Option>& options) {
    const QSettings settings;
    QVariantMap values;
    for(const Option& option: options)
        values[option.name] = option.accept(settings.value(group + u'/' + option.name)).value_or(option.byDefault);
    return values;
}

QVariantMap optionValues(const std::vector<Option>& options, const QVariantMap& values) {
    QVariantMap out;
    for(const Option& option: options)
        out[option.name] = option.accept(values.value(option.name)).value_or(option.byDefault);
    return out;
}

std::optional<QVariant> Option::accept(const QVariant& value) const {
    if(!value.isValid()) return {};
    switch(type) {
    case Bool:
        return value.toBool();
    case Number: {
        bool ok{};
        const double number = value.toDouble(&ok);
        if(!ok || !(number >= min && number <= max)) return {};
        return number;
    }
    case Choice:
        if(!values.contains(value.toString())) return {};
        return value.toString();
    case Text:
        return value.toString();
    }
    return {};
}

} // namespace ScriptApi
