/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.15                                                         *
 * Date      :  December 27, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "paths.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QSaveFile>
#include <QStandardPaths>
#include <optional>

using namespace Qt::Literals;

namespace {

// Contents внутри .app или пустая строка: собранная на месте программа и в
// macOS запускается без .app, и тогда всё лежит рядом с ней.
QString bundleContents() {
#ifdef Q_OS_MACOS
    if(const QString dir = QCoreApplication::applicationDirPath(); dir.endsWith(u".app/Contents/MacOS"_s))
        return QDir::cleanPath(dir + u"/.."_s);
#endif
    return {};
}

std::optional<QByteArray> read(const QString& path) {
    QFile file{path};
    if(!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}

// QSaveFile: недописанный файл не появится.
bool write(const QString& path, const QByteArray& data) {
    QSaveFile file{path};
    if(file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit()) return true;
    qWarning().noquote() << u"Cannot write"_s << path << file.errorString();
    return false;
}

} // namespace

namespace Paths {

QString plugins() {
    const QString contents = bundleContents();
    if(contents.isEmpty()) return QCoreApplication::applicationDirPath() + u"/plugins"_s;
    return contents + u"/PlugIns"_s;
}

QString resources() {
    const QString contents = bundleContents();
    if(contents.isEmpty()) return QCoreApplication::applicationDirPath();
    return contents + u"/Resources"_s;
}

QString scripts() {
    if(bundleContents().isEmpty()) return QCoreApplication::applicationDirPath() + u"/scripts"_s;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/scripts"_s;
}

void extractScripts(const QString& resources, const QString& dir) {
    QDir{}.mkpath(dir);

    // Суммы файлов в том виде, в каком их записала программа: совпала --
    // пользователь файл не менял. Строка -- "<md5> <имя>".
    const QString sumsPath = dir + u"/.defaults"_s;
    const QByteArray oldSums = read(sumsPath).value_or(QByteArray{});
    QHash<QString, QByteArray> sums;
    for(const QByteArray& line: oldSums.split('\n'))
        if(const auto space = line.indexOf(' '); space > 0)
            sums.insert(QString::fromUtf8(line.sliced(space + 1)), line.first(space));

    auto sum = [](const QByteArray& data) { return QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex(); };

    QByteArray newSums;
    for(const QString& name: QDir{resources}.entryList(QDir::Files, QDir::Name)) {
        const auto source = read(resources + u'/' + name);
        if(!source) continue;
        const QString path = dir + u'/' + name;
        const QByteArray ours = sum(*source);
        QByteArray known = sums.value(name);
        if(!QFile::exists(path)) {
            if(write(path, *source)) known = ours;
        } else if(const auto current = read(path)) {
            if(const QByteArray now = sum(*current); now == ours || (now == known && write(path, *source)))
                known = ours;
        }
        if(!known.isEmpty()) newSums += known + ' ' + name.toUtf8() + '\n';
    }
    if(newSums != oldSums) write(sumsPath, newSums);
}

} // namespace Paths
