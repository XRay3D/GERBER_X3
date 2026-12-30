// Скрипты в папке данных программы: что обновляется, что остаётся, что уходит
// в backup. Вместо ресурсов -- обычные папки «версий» программы.
#include "paths.h"

#include <QDirIterator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::Literals;

namespace {

QByteArray text(const QString& path) {
    QFile file{path};
    return file.open(QIODevice::ReadOnly) ? file.readAll() : "нет файла"_ba;
}

void put(const QString& path, const QByteArray& data) {
    QDir{}.mkpath(QFileInfo{path}.path());
    QFile file{path};
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QStringList files(const QString& dir) {
    QStringList list;
    for(QDirIterator it{dir, QDir::Files, QDirIterator::Subdirectories}; it.hasNext();) list << QDir{dir}.relativeFilePath(it.next());
    list.sort();
    return list;
}

} // namespace

class TestPaths : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> temp;
    QString v1, v2, dir; // две версии программы и папка скриптов

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(u"GGEasyTest"_s);
    }
    void init() {
        temp = std::make_unique<QTemporaryDir>();
        v1 = temp->filePath(u"v1"_s), v2 = temp->filePath(u"v2"_s);
        QDir{Paths::scripts()}.removeRecursively();
        dir = Paths::scripts() + u"/posts"_s;
        put(v1 + u"/a.js"_s, "a1");
        put(v1 + u"/b.js"_s, "b");
        put(v2 + u"/a.js"_s, "a2");
        put(v2 + u"/b.js"_s, "b");
    }
    void cleanup() { QDir{Paths::scripts()}.removeRecursively(); }

    void first() {
        QVERIFY(Paths::extractScripts(v1, dir).isEmpty());
        QCOMPARE(text(dir + u"/a.js"_s), "a1");
        QCOMPARE(text(dir + u"/b.js"_s), "b");
    }

    void untouchedIsUpdated() {
        Paths::extractScripts(v1, dir);
        const QDateTime written = QFileInfo{dir + u"/b.js"_s}.lastModified();
        QTest::qWait(20);
        QVERIFY(Paths::extractScripts(v2, dir).isEmpty());
        QCOMPARE(text(dir + u"/a.js"_s), "a2");
        QCOMPARE(QFileInfo{dir + u"/b.js"_s}.lastModified(), written); // такой же -- пропущен
        QVERIFY(!QDir{Paths::scripts() + u"/backup"_s}.exists());
    }

    void editedStaysInTheSameVersion() {
        Paths::extractScripts(v1, dir);
        put(dir + u"/a.js"_s, "mine");
        QVERIFY(Paths::extractScripts(v1, dir).isEmpty());
        QVERIFY(Paths::extractScripts(v1, dir).isEmpty());
        QCOMPARE(text(dir + u"/a.js"_s), "mine");
    }

    void editedIsReplacedByNewVersion() {
        Paths::extractScripts(v1, dir);
        put(dir + u"/a.js"_s, "mine");
        put(dir + u"/b.js"_s, "mine too"); // вшитый не изменился
        put(dir + u"/own.js"_s, "own");
        QCOMPARE(Paths::extractScripts(v2, dir), QStringList{dir + u"/a.js"_s});
        QCOMPARE(text(dir + u"/a.js"_s), "a2");
        QCOMPARE(text(dir + u"/b.js"_s), "mine too");
        QCOMPARE(text(dir + u"/own.js"_s), "own");
        const QStringList copies = files(Paths::scripts() + u"/backup"_s);
        QCOMPARE(copies.size(), 1);
        QVERIFY(copies.front().endsWith(u"/posts/a.js"_s));
        QCOMPARE(text(Paths::scripts() + u"/backup/"_s + copies.front()), "mine");
        // Вторая правка того же файла прежнюю копию не затирает.
        put(dir + u"/a.js"_s, "mine again");
        QCOMPARE(Paths::extractScripts(v1, dir).size(), 1);
        QCOMPARE(files(Paths::scripts() + u"/backup"_s).size(), 2);
        QVERIFY(Paths::extractScripts(v1, dir).isEmpty());
    }

    void origin() {
        Paths::extractScripts(v1, dir);
        put(dir + u"/own.js"_s, "own");
        QCOMPARE(Paths::scriptOrigin(dir + u"/a.js"_s), v1 + u"/a.js"_s);
        QCOMPARE(Paths::scriptOrigin(dir + u"/own.js"_s), QString{});
    }

    void adopted() {
        const QString old = temp->filePath(u"old"_s), to = temp->filePath(u"new"_s);
        Paths::extractScripts(v1, old + u"/posts"_s);
        put(old + u"/posts/a.js"_s, "mine");
        put(old + u"/posts/own.js"_s, "own");
        Paths::adoptScripts(old, to);
        QCOMPARE(files(to), (QStringList{u"posts/a.js"_s, u"posts/own.js"_s})); // нетронутый b.js запишет программа
        Paths::extractScripts(v1, to + u"/posts"_s);
        QCOMPARE(text(to + u"/posts/a.js"_s), "mine");
        QCOMPARE(text(to + u"/posts/b.js"_s), "b");
        // Второй раз не переносится: папка уже есть.
        put(old + u"/posts/late.js"_s, "late");
        Paths::adoptScripts(old, to);
        QVERIFY(!QFile::exists(to + u"/posts/late.js"_s));
    }
};

QTEST_GUILESS_MAIN(TestPaths)
#include "test_paths.moc"
