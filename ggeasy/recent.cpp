/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
// #include "a_pch.h"
#include "recent.h"

#include "mainwindow.h"

#include <QFileInfo>
#include <QMenu>
#include <QSettings>

Recent::Recent(MainWindow* mainWindow, QString&& recentFilesKey)
    : QObject{mainWindow}
    , mainWindow(mainWindow)
    , recentFilesKey(std::move(recentFilesKey)) {
}

void Recent::createMenu(QMenu* fileMenu, const QString& menuName) {
    recentMenu = fileMenu->addMenu(menuName);
    connect(recentMenu, &QMenu::aboutToShow, this, &Recent::updateRecentFileActions);
    recentFileSubMenuAct = recentMenu->menuAction();

    for(int i{}; i < Recent::MaxRecentFiles; ++i) {
        recentFileActs[i] = recentMenu->addAction(QString(), this, &Recent::openRecentFile);
        recentFileActs[i]->setVisible(false);
    }
    recentMenu->addSeparator();
    recentFileActs[Recent::MaxRecentFiles] = recentMenu->addAction(tr("Clear Recent"), this, [this] {
        QSettings settings;
        writeRecentFiles({}, settings);
        updateRecentFileActions();
        setRecentFilesVisible(hasRecentFiles());
    });

    recentFileSeparator = fileMenu->addSeparator();
    setRecentFilesVisible(hasRecentFiles());
}

QStringList Recent::readRecentFiles(QSettings& settings) const {
    QStringList result;
    const int count = settings.beginReadArray(recentFilesKey);
    for(int i{}; i < count; ++i) {
        settings.setArrayIndex(i);
        auto filePath{settings.value(fileKey()).toString()};
        if(QFileInfo::exists(filePath))
            result.push_back(filePath);
    }
    settings.endArray();
    return result;
}

void Recent::writeRecentFiles(const QStringList& files, QSettings& settings) const {
    const int count = files.size();
    settings.beginWriteArray(recentFilesKey);
    for(int i{}; i < count; ++i) {
        settings.setArrayIndex(i);
        settings.setValue(fileKey(), files.at(i));
    }
    settings.endArray();
}

QString Recent::fileKey() { return u"file"_s; }

void Recent::setRecentFilesVisible(bool visible) {
    recentFileSubMenuAct->setVisible(visible);
    recentFileSeparator->setVisible(visible);
}

bool Recent::hasRecentFiles() const {
    QSettings settings;
    return !readRecentFiles(settings).isEmpty(); // удалённые с диска меню не показывает
}

void Recent::prependToRecentFiles(const QString& fileName) {
    QSettings settings;
    const QStringList oldRecentFiles = readRecentFiles(settings);
    QStringList recentFiles = oldRecentFiles;
    recentFiles.removeAll(fileName);
    recentFiles.prepend(fileName);
    if(recentFiles.size() > MaxRecentFiles) // в меню больше не влезет -- и хранить незачем
        recentFiles.resize(MaxRecentFiles);
    if(oldRecentFiles != recentFiles)
        writeRecentFiles(recentFiles, settings);
    setRecentFilesVisible(!recentFiles.isEmpty());
    mainWindow->documentWasModified();
}

void Recent::updateRecentFileActions() {
    QSettings settings;

    const QStringList recentFiles = readRecentFiles(settings);
    const int count = qMin(int(MaxRecentFiles), recentFiles.size());
    int i{};
    for(; i < count; ++i) {
        const QString fileName = mainWindow->strippedName(recentFiles.at(i));
        recentFileActs[i]->setText(tr("&%1 %2").arg(i + 1).arg(fileName));
        recentFileActs[i]->setData(recentFiles.at(i));
        recentFileActs[i]->setVisible(true);
    }
    for(; i < MaxRecentFiles; ++i)
        recentFileActs[i]->setVisible(false);

    // Файлы могли пропасть уже при запущенной программе: пункт остаётся, чтобы
    // подменю не открывалось пустым.
    recentFileActs[MaxRecentFiles]->setVisible(true);
}

void Recent::openRecentFile() {
    if(const QAction* action = qobject_cast<const QAction*>(sender()))
        mainWindow->loadFile(action->data().toString());
}

#include "moc_recent.cpp"
