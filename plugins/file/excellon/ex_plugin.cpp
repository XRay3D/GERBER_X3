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

} // namespace Excellon

// #include "moc_ex_plugin.cpp"
