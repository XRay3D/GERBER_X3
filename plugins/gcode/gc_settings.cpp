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
#include "gc_settings.h"
#include "gc_file.h"
#include "gc_plugin.h"
#include "gc_post.h"
#include "gc_types.h"

#include "geo/boolean.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QUrl>

namespace GCode {

namespace {

// В настройках путь лежит так, чтобы программу можно было перенести: скрипт по
// умолчанию -- пустой строкой, свой внутри папки программы -- относительно неё.
QString toStored(const QString& path, const QString& defaultPath) {
    if(path.isEmpty() || QDir::cleanPath(path) == QDir::cleanPath(defaultPath)) return {};
    const QString relative = QDir{QCoreApplication::applicationDirPath()}.relativeFilePath(path);
    const bool outside = QDir::isAbsolutePath(relative) || relative == u".."_s || relative.startsWith(u"../"_s);
    return outside ? path : relative;
}

// Скрипта на записанном месте нет (старые настройки держали полный путь и для
// скрипта по умолчанию, а программу перенесли) -- берётся скрипт по умолчанию.
QString fromStored(const QString& stored, const QString& defaultPath) {
    if(stored.isEmpty()) return defaultPath;
    const QString path = QDir::cleanPath(QDir{QCoreApplication::applicationDirPath()}.absoluteFilePath(stored));
    if(QFile::exists(path)) return path;
    qWarning().noquote() << u"GCode: script not found, the default one is used:"_s << path;
    return defaultPath;
}

} // namespace

//------------------------------------------------------------------------------
// PluginTab

QString PluginTab::defaultScriptPath(const QString& gcName) {
    return QCoreApplication::applicationDirPath() + u"/scripts/"_s + gcName.toLower() + u".js"_s;
}

PluginTab::PluginTab(Plugin* plugin, QWidget* parent)
    : AbstractFileSettings{parent}
    , gcName_{plugin->gcName()} {
    setWindowTitle(gcName_);

    auto vLayout = new QVBoxLayout{this};
    vLayout->setContentsMargins(6, 6, 6, 6);

    vLayout->addWidget(new QLabel{QApplication::translate("GCodeSettings", "G-code generation script:", nullptr), this});

    auto hLayout = new QHBoxLayout;
    leScript_ = new QLineEdit{this};
    leScript_->setObjectName(u"script_"_s + gcName_);
    leScript_->setPlaceholderText(defaultScriptPath(gcName_));
    hLayout->addWidget(leScript_);

    auto btnBrowse = new QPushButton{QApplication::translate("GCodeSettings", "Browse...", nullptr), this};
    QObject::connect(btnBrowse, &QPushButton::clicked, leScript_, [this] {
        QString path = QFileDialog::getOpenFileName(
            this,
            QObject::tr("Select Script"),
            leScript_->text().isEmpty() ? defaultScriptPath(gcName_) : leScript_->text(),
            QObject::tr("JavaScript (*.js);;All files (*)"));
        if(!path.isEmpty()) leScript_->setText(path);
    });
    hLayout->addWidget(btnBrowse);

    auto btnDefault = new QPushButton{QApplication::translate("GCodeSettings", "Default", nullptr), this};
    QObject::connect(btnDefault, &QPushButton::clicked, leScript_, [this] {
        leScript_->setText(defaultScriptPath(gcName_));
    });
    hLayout->addWidget(btnDefault);
    vLayout->addLayout(hLayout);

    if(inner_ = plugin->createSettingsTab(this); inner_)
        vLayout->addWidget(inner_);
    vLayout->addStretch();
}

void PluginTab::readSettings(MySettings& settings) {
    settings.beginGroup(u"ScriptPaths"_s);
    QString path = settings.value(leScript_->objectName(), QString{}).toString();
    settings.endGroup();
    path = fromStored(path, defaultScriptPath(gcName_));
    leScript_->setText(path);
    App::gcSettings().scriptPaths_[gcName_] = path;
    if(inner_) inner_->readSettings(settings);
}

void PluginTab::writeSettings(MySettings& settings) {
    settings.beginGroup(u"ScriptPaths"_s);
    QString path = leScript_->text().trimmed();
    settings.QSettings::setValue(leScript_->objectName(), toStored(path, defaultScriptPath(gcName_)));
    settings.endGroup();
    if(path.isEmpty()) path = defaultScriptPath(gcName_);
    App::gcSettings().scriptPaths_[gcName_] = path;
    if(inner_) inner_->writeSettings(settings);
}

//------------------------------------------------------------------------------
// Tab

Tab::Tab(QWidget* parent)
    : AbstractFileSettings{parent} {
    setWindowTitle(u"G-Code"_s);
    setObjectName(u"tabGCode"_s);

    tabWidget = new QTabWidget{this};
    { // рамещение tabWidget
        auto vLayout = new QVBoxLayout{this};
        vLayout->setContentsMargins(6, 6, 6, 6);
        vLayout->addWidget(tabWidget);
    }

    auto tabCommon = new QWidget{tabWidget};
    tabWidget->addTab(tabCommon, QApplication::translate("GCodeSettings", "Common Settings", nullptr));

    auto vLayout = new QVBoxLayout{tabCommon};
    vLayout->setContentsMargins(6, 6, 6, 6);

    // Постпроцессор: диалект станка -- файл scripts/posts/<id>.js.
    vLayout->addWidget(new QLabel{QApplication::translate("GCodeSettings", "Postprocessor (CNC controller dialect):", nullptr), tabCommon});
    {
        auto hLayout = new QHBoxLayout;
        cbxPost = new QComboBox{tabCommon};
        cbxPost->setObjectName(u"cbxPost"_s);
        hLayout->addWidget(cbxPost, 1);
        auto btnFolder = new QPushButton{QApplication::translate("GCodeSettings", "Open scripts folder", nullptr), tabCommon};
        QObject::connect(btnFolder, &QPushButton::clicked, tabCommon, [] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(QCoreApplication::applicationDirPath() + u"/scripts"_s));
        });
        hLayout->addWidget(btnFolder);
        vLayout->addLayout(hLayout);
    }
    lblPostDescription = new QLabel{tabCommon};
    lblPostDescription->setWordWrap(true);
    lblPostDescription->setTextInteractionFlags(Qt::TextSelectableByMouse);
    vLayout->addWidget(lblPostDescription);
    QObject::connect(cbxPost, &QComboBox::currentIndexChanged, tabCommon, [this] { showPostDescription(); });

    // Папка
    chbxSameGFolder = new QCheckBox{tabCommon};
    chbxSameGFolder->setObjectName(u"chbxSameGFolder"_s);
    chbxSameGFolder->setText(QApplication::translate("GCodeSettings", "Save the G-Code to the project folder.", nullptr));
    vLayout->addWidget(chbxSameGFolder);

    // Инфо в УП
    chbxInfo = new QCheckBox{tabCommon};
    chbxInfo->setObjectName(u"chbxInfo"_s);
    chbxInfo->setText(QApplication::translate("GCodeSettings", "Add a comment with the parameters G-Code", nullptr));
    vLayout->addWidget(chbxInfo);

    // Расчёт офсетов. Порядок строк -- как в Geo::OffsetMethod.
    vLayout->addWidget(new QLabel{QApplication::translate("GCodeSettings", "Offset calculation:", nullptr), tabCommon});
    cbxOffsetMethod = new QComboBox{tabCommon};
    cbxOffsetMethod->setObjectName(u"cbxOffsetMethod"_s);
    cbxOffsetMethod->addItem(QApplication::translate("GCodeSettings", "Standard (recommended)", nullptr));
    cbxOffsetMethod->addItem(QApplication::translate("GCodeSettings", "Fast (experimental)", nullptr));
    vLayout->addWidget(cbxOffsetMethod);
    lblOffsetWarning = new QLabel{QApplication::translate("GCodeSettings",
                                      "Experimental calculation: toolpaths may contain errors. "
                                      "Check every program before milling.",
                                      nullptr),
        tabCommon};
    lblOffsetWarning->setObjectName(u"lblOffsetWarning"_s);
    lblOffsetWarning->setWordWrap(true);
    lblOffsetWarning->setStyleSheet(u"color: #d04000; font-weight: bold;"_s);
    lblOffsetWarning->hide();
    vLayout->addWidget(lblOffsetWarning);
    QObject::connect(cbxOffsetMethod, &QComboBox::currentIndexChanged, lblOffsetWarning,
        [this](int index) { lblOffsetWarning->setVisible(index == int(Geo::OffsetMethod::Equidistant)); });
    // activated -- только выбор пользователя: чтение настроек не переспрашивает.
    QObject::connect(cbxOffsetMethod, &QComboBox::activated, tabCommon, [this](int index) {
        if(index == int(Geo::OffsetMethod::Equidistant)
            && QMessageBox::warning(this, cbxOffsetMethod->itemText(index),
                   lblOffsetWarning->text() + u"\n\n"_s + QApplication::translate("GCodeSettings", "Use it anyway?", nullptr),
                   QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                != QMessageBox::Yes)
            cbxOffsetMethod->setCurrentIndex(int(Geo::OffsetMethod::Capsules));
    });
    vLayout->addStretch();

    // Вкладка на каждый gcode-плагин: скрипт + собственные настройки.
    for(auto& [type, ptr]: App::gCodePlugins()) {
        if(ptr->gcName().isEmpty()) continue;
        auto tab = new PluginTab{ptr, tabWidget};
        pluginTabs_.push_back(tab);
        tabWidget->addTab(tab, tab->windowTitle());
    }
}

Tab::~Tab() { }

void Tab::fillPosts() {
    const QString current = cbxPost->currentData().toString();
    QSignalBlocker blocker{cbxPost};
    cbxPost->clear();
    for(const auto& info: Post::available())
        cbxPost->addItem(info.name, info.id);
    if(int idx = cbxPost->findData(current); idx >= 0) cbxPost->setCurrentIndex(idx);
}

void Tab::showPostDescription() {
    // Описание -- из самого поста: грузим его отдельно, текущий (в
    // App::gcSettings()) не трогаем, пока не нажат OK.
    Post post;
    post.load(cbxPost->currentData().toString());
    lblPostDescription->setText(post.description().isEmpty()
            ? QApplication::translate("GCodeSettings", "File extension: .%1", nullptr).arg(post.extension())
            : post.description() + u"\n"_s + QApplication::translate("GCodeSettings", "File extension: .%1", nullptr).arg(post.extension()));
}

void Tab::readSettings(MySettings& settings) {
    settings.beginGroup(u"GCode"_s);
    App::gcSettings().info_ = settings.getValue(chbxInfo, App::gcSettings().info_);
    App::gcSettings().sameFolder_ = settings.getValue(chbxSameGFolder, App::gcSettings().sameFolder_);

    // Испорченное значение -- на надёжный способ.
    if(settings.getValue(cbxOffsetMethod, int(Geo::OffsetMethod::Capsules)) < 0)
        cbxOffsetMethod->setCurrentIndex(int(Geo::OffsetMethod::Capsules));
    Geo::setOffsetMethod(Geo::OffsetMethod{cbxOffsetMethod->currentIndex()});

    // Ensure scripts and posts are on disk before listing them
    File::ensureDefaultScripts();

    App::gcSettings().postId_ = settings.value(u"Post"_s, App::gcSettings().postId_).toString();
    fillPosts();
    if(int idx = cbxPost->findData(App::gcSettings().postId_); idx >= 0)
        cbxPost->setCurrentIndex(idx);
    else if(cbxPost->count()) {
        cbxPost->setCurrentIndex(0);
        App::gcSettings().postId_ = cbxPost->currentData().toString();
    }
    showPostDescription();
    App::gcSettings().post();

    for(auto tab: pluginTabs_)
        tab->readSettings(settings);

    settings.endGroup();
}

void Tab::writeSettings(MySettings& settings) {
    settings.beginGroup(u"GCode"_s);
    App::gcSettings().info_ = settings.setValue(chbxInfo);
    App::gcSettings().sameFolder_ = settings.setValue(chbxSameGFolder);
    Geo::setOffsetMethod(Geo::OffsetMethod{settings.setValue(cbxOffsetMethod)});

    App::gcSettings().postId_ = cbxPost->currentData().toString();
    settings.QSettings::setValue(u"Post"_s, App::gcSettings().postId_);
    App::gcSettings().post();

    for(auto tab: pluginTabs_)
        tab->writeSettings(settings);

    settings.endGroup();
}

} // namespace GCode
