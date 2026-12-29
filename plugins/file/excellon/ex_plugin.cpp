/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 11, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "ex_plugin.h"
#include "ex_file.h"

#include "ex_settingstab.h"
#include "ex_types.h"

#include "abstract_file.h"

#include "utils.h"

#include <QComboBox>
#include <QJsonObject>
#include <variant>

namespace Excellon {

Plugin::Plugin(QObject* parent)
    : AbstractFilePlugin{parent}
    , Parser(this) {
}

AbstractFile* Plugin::parseFile(const QString& fileName, uint32_t type_) {
    if(type_ != type()) return nullptr;
    return Parser::parseFile(fileName);
}

bool Plugin::thisIsIt(const QString& fileName) {
    if(fileName.endsWith(u".dxf"_s, Qt::CaseInsensitive))
        return false;
    QFile file{fileName};
    if(!file.open(QFile::ReadOnly | QFile::Text))
        return false;

    QTextStream in{&file};
    QString line;

    // Не ctre: на вход попадает любой файл, а ".*" у ctre рекурсивен -- по кадру
    // стека на символ. Проект в одну строку на полмегабайта ронял программу.
    auto isTool = [](QStringView str) { // T<номер>...
        return str.size() > 1 && str[0] == u'T' && u'0' <= str[1] && str[1] <= u'9';
    };

    while(in.readLineInto(&line)) {
        if(isTool(line) || line.contains(u"Holesize"_s)) return true;
    }

    return false;
}

uint32_t Plugin::type() const { return int(EXCELLON); }

QString Plugin::folderName() const { return tr("Excellon"); }

AbstractFile* Plugin::loadFile(std::string_view json) const { return Serial::load<File>(json); }

// Имя типа — из аннотации на классе File: один источник истины.
std::string_view Plugin::typeName() const { return Serial::typeNameOf<File>(); }

QIcon Plugin::icon() const { return decoration(Qt::lightGray, u'E'); }

AbstractFileSettings* Plugin::createSettingsTab(QWidget* parent) {
    auto tab = new ExSettingsTab{parent};
    tab->setWindowTitle(u"Excellon"_s);
    return tab;
}

std::vector<Cli::Command> Plugin::commands() {
    Cli::Command format{
        u"excellon-format"_s, u"Number format of a drill file"_s,
        {
            {.name = u"file"_s, .value = u"<name>"_s, .help = u"drill file"_s, .byDefault = u"the only one"_s},
            {.name = u"units"_s, .value = u"mm|inch"_s, .help = u"units of the file"_s},
            {.name = u"zeros"_s, .value = u"leading|trailing"_s, .help = u"which zeros the numbers keep, as in the format window"_s},
            {.name = u"integer"_s, .value = u"<0...8>"_s, .help = u"digits before the point"_s},
            {.name = u"decimal"_s, .value = u"<0...8>"_s, .help = u"digits after the point"_s},
        },
        [this](const Cli::Values& values) {
            auto* file = static_cast<File*>(findFile(values.value(u"file"_s)));
            Format format = file->format();
            if(values.has(u"units"_s)) format.unitMode = Cli::toChoice(u"units"_s, values.value(u"units"_s), {u"inch"_s, u"mm"_s}) ? Millimeters : Inches;
            if(values.has(u"zeros"_s)) format.zeroMode = Cli::toChoice(u"zeros"_s, values.value(u"zeros"_s), {u"leading"_s, u"trailing"_s}) ? TrailingZeros : LeadingZeros;
            auto digits = [&values](const QString& name, int byDefault) {
                if(!values.has(name)) return byDefault;
                const int count = Cli::toInt(name, values.value(name));
                if(count < 0 || count > 8) throw Cli::UsageError{u"%1: %2 is out of range 0 ... 8"_s.arg(name).arg(count)};
                return count;
            };
            format.integer = digits(u"integer"_s, format.integer);
            format.decimal = digits(u"decimal"_s, format.decimal);
            file->setFormat(format);
            App::project().setChanged();
        }
    };
    return {std::move(format)};
}

} // namespace Excellon

// #include "moc_ex_plugin.cpp"
