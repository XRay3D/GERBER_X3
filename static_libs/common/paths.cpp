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
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QHash>
#include <QMap>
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

QByteArray sum(const QByteArray& data) { return QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex(); }

// Какую версию своих скриптов программа видела в папке последней. Строка
// файла -- "<md5> <имя>".
const QString sumsName = u".defaults"_s;
using Sums = QMap<QString, QByteArray>;

Sums readSums(const QString& dir) {
    Sums sums;
    const QByteArray text = read(dir + u'/' + sumsName).value_or(QByteArray{});
    for(const QByteArray& line: text.split('\n'))
        if(const auto space = line.indexOf(' '); space > 0)
            sums.insert(QString::fromUtf8(line.sliced(space + 1)), line.first(space));
    return sums;
}

// Папка на диске -> откуда её скрипты в ресурсах.
QHash<QString, QString>& originDirs() {
    static QHash<QString, QString> dirs;
    return dirs;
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
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/scripts"_s;
    // Раньше всех: папку создаёт любой, кто в неё пишет.
    static const bool adopted = (adoptScripts(oldScripts(), dir), true);
    Q_UNUSED(adopted)
    return dir;
}

QString oldScripts() {
    // В .app скрипты никогда не лежали.
    return bundleContents().isEmpty() ? QCoreApplication::applicationDirPath() + u"/scripts"_s : QString{};
}

void adoptScripts(const QString& from, const QString& to) {
    if(from.isEmpty() || !QDir{from}.exists() || QDir{to}.exists()) return;
    const QDir source{from};
    QHash<QString, Sums> known; // папка -> суммы, которые в ней записаны
    QDirIterator it{from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories};
    while(it.hasNext()) {
        const QFileInfo file = it.nextFileInfo();
        const QString path = to + u'/' + source.relativeFilePath(file.filePath());
        const auto data = read(file.filePath());
        if(!data) continue;
        if(file.fileName() != sumsName) {
            auto sums = known.constFind(file.path());
            if(sums == known.cend()) sums = known.insert(file.path(), readSums(file.path()));
            // Нетронутое программа и так запишет -- своей версии.
            if(sums->value(file.fileName()) == sum(*data)) continue;
        }
        QDir{}.mkpath(QFileInfo{path}.path());
        write(path, *data);
    }
}

QString backupScript(const QString& path) {
    // Одна папка на запуск: заменённое вместе лежит вместе.
    static const QString stamp = QDateTime::currentDateTime().toString(u"yyyy-MM-dd_HH-mm-ss"_s);
    const QString folder = scripts() + u"/backup/"_s + stamp;
    const auto data = read(path);
    if(!data) return {};
    const QString relative = QDir{scripts()}.relativeFilePath(path);
    const QString wanted = folder + u'/' + (QDir::isRelativePath(relative) && !relative.startsWith(u"../"_s) ? relative : QFileInfo{path}.fileName());
    QString copy = wanted;
    for(int number = 2; QFile::exists(copy); ++number) {
        if(read(copy) == data) return copy; // такая копия уже есть
        copy = wanted + u'.' + QString::number(number);
    }
    QDir{}.mkpath(QFileInfo{copy}.path());
    return write(copy, *data) ? copy : QString{};
}

QStringList extractScripts(const QString& resources, const QString& dir) {
    QDir{}.mkpath(dir);
    originDirs()[QDir::cleanPath(dir)] = resources;

    const Sums oldSums = readSums(dir);
    Sums sums = oldSums;
    QStringList replaced;
    for(const QString& name: QDir{resources}.entryList(QDir::Files, QDir::Name)) {
        const auto source = read(resources + u'/' + name);
        if(!source) continue;
        const QString path = dir + u'/' + name;
        const QByteArray ours = sum(*source);
        const QByteArray known = oldSums.value(name);
        if(!QFile::exists(path)) {
            if(write(path, *source)) sums[name] = ours;
            continue;
        }
        const auto current = read(path);
        if(!current) continue;
        const QByteArray now = sum(*current);
        if(now == ours) {
            sums[name] = ours;
        } else if(now == known) {
            if(write(path, *source)) sums[name] = ours;
        } else if(known != ours) { // правил пользователь, а в программе он с тех пор другой
            const QString copy = backupScript(path);
            if(copy.isEmpty() || !write(path, *source)) continue;
            sums[name] = ours;
            replaced << path;
            qWarning().noquote() << u"Script updated:"_s << path << u"your version:"_s << copy;
        }
    }
    if(sums != oldSums) {
        QByteArray text;
        for(auto it = sums.cbegin(); it != sums.cend(); ++it) text += it.value() + ' ' + it.key().toUtf8() + '\n';
        write(dir + u'/' + sumsName, text);
    }
    replacedScripts() += replaced;
    return replaced;
}

QStringList& replacedScripts() {
    static QStringList paths;
    return paths;
}

QString scriptOrigin(const QString& path) {
    const QFileInfo file{QDir::cleanPath(path)};
    const QString resources = originDirs().value(file.path());
    if(resources.isEmpty()) return {};
    const QString origin = resources + u'/' + file.fileName();
    return QFile::exists(origin) ? origin : QString{};
}

} // namespace Paths
