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
#include "gc_generator.h"
#include "gc_plugin.h"
#include "gc_post.h"
#include "gc_options.h"
#include "gc_types.h"
#include "paths.h"
#include "scripteditor.h"

#include "geo/boolean.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QUrl>

namespace GCode {

namespace {

// Папка, в которой лежит папка скриптов, -- папка данных программы.
QDir scriptsRoot() { return QDir{QFileInfo{Paths::scripts()}.path()}; }

// В настройках путь лежит так, чтобы папку данных можно было перенести: скрипт по
// умолчанию -- пустой строкой, свой внутри неё -- относительно неё.
QString toStored(const QString& path, const QString& defaultPath) {
    if(path.isEmpty() || QDir::cleanPath(path) == QDir::cleanPath(defaultPath)) return {};
    const QString relative = scriptsRoot().relativeFilePath(path);
    const bool outside = QDir::isAbsolutePath(relative) || relative == u".."_s || relative.startsWith(u"../"_s);
    return outside ? path : relative;
}

// В 1.0.1 и раньше скрипты лежали рядом с программой, туда же смотрят и старые настройки:
// относительный путь -- от её папки, полный -- прямо в прежние scripts/, откуда
// всё своё уже перенесено. Скрипта нет нигде -- берётся скрипт по умолчанию.
QString fromStored(const QString& stored, const QString& defaultPath) {
    if(stored.isEmpty()) return defaultPath;
    if(const QString old = Paths::oldScripts(); !old.isEmpty())
        if(const QString relative = QDir{old}.relativeFilePath(QDir{QFileInfo{old}.path()}.absoluteFilePath(stored));
            QDir::isRelativePath(relative) && !relative.startsWith(u"../"_s))
            if(const QString moved = QDir::cleanPath(Paths::scripts() + u'/' + relative); QFile::exists(moved)) return moved;
    for(const QDir& root: {scriptsRoot(), QDir{QCoreApplication::applicationDirPath()}})
        if(const QString path = QDir::cleanPath(root.absoluteFilePath(stored)); QFile::exists(path)) return path;
    qWarning().noquote() << u"GCode: script not found, the default one is used:"_s << stored;
    return defaultPath;
}

// Содержимое вкладки с прокруткой: параметров у скрипта бывает много, а экран --
// невысокий. Вбок не прокручивается: вкладка не уже своих полей.
QScrollArea* createScroll(QWidget* parent) {
    auto scroll = new QScrollArea{parent};
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto content = new QWidget;
    scroll->setWidget(content);
    // Фон -- вкладки, а не свой.
    scroll->viewport()->setAutoFillBackground(false);
    content->setAutoFillBackground(false);
    (new QVBoxLayout{content})->setContentsMargins(6, 6, 6, 6);
    return scroll;
}

void fitWidth(QScrollArea* scroll) {
    scroll->widget()->layout()->activate();
    scroll->setMinimumWidth(scroll->widget()->minimumSizeHint().width() + scroll->verticalScrollBar()->sizeHint().width());
}

const QString errorStyle = u"color: #d04000; font-weight: bold;"_s;

// До 1.1.0 отскок сверла и порядок профиля были списками программы, теперь это
// параметры скриптов. Выбранное переносится один раз.
void moveOldOptions(MySettings& settings) {
    static const struct {
        QString old, operation, option, value;
    } moved[]{
        {u"cbxDrillRetract"_s, u"Drilling"_s, u"retract"_s, u"short"_s},
        {u"cbxProfileSort"_s, u"Profile"_s, u"order"_s, u"parts"_s},
    };
    for(const auto& [old, operation, option, value]: moved) {
        const QString key = u"ScriptOptions/"_s + operation + u'/' + option;
        if(settings.value(old, 0).toInt() == 1 && !settings.contains(key)) settings.QSettings::setValue(key, value);
        settings.remove(old);
    }
}

} // namespace

//------------------------------------------------------------------------------
// PluginTab

QString PluginTab::defaultScriptPath(const QString& gcName) {
    return Paths::scripts() + u'/' + gcName.toLower() + u".js"_s;
}

PluginTab::PluginTab(Plugin* plugin, QWidget* parent)
    : AbstractFileSettings{parent}
    , gcName_{plugin->gcName()} {
    setWindowTitle(gcName_);

    setObjectName(u"tab_"_s + gcName_);

    scroll_ = createScroll(this);
    auto outer = new QVBoxLayout{this};
    outer->setContentsMargins({});
    outer->addWidget(scroll_);
    auto vLayout = static_cast<QVBoxLayout*>(scroll_->widget()->layout());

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

    auto btnEdit = new QPushButton{QApplication::translate("GCodeSettings", "Edit", nullptr), this};
    btnEdit->setObjectName(u"btnEditScript"_s);
    QObject::connect(btnEdit, &QPushButton::clicked, leScript_, [this] {
        auto* editor = ScriptEditor::open(script());
        // Поправили скрипт -- параметры под ним уже другие.
        QObject::disconnect(editor, &ScriptEditor::scriptSaved, this, nullptr);
        QObject::connect(editor, &ScriptEditor::scriptSaved, this, [this] { showOptions(); });
    });
    hLayout->addWidget(btnEdit);

    auto btnDefault = new QPushButton{QApplication::translate("GCodeSettings", "Default", nullptr), this};
    QObject::connect(btnDefault, &QPushButton::clicked, leScript_, [this] {
        leScript_->setText(defaultScriptPath(gcName_));
    });
    hLayout->addWidget(btnDefault);
    vLayout->addLayout(hLayout);

    lblError_ = new QLabel{this};
    lblError_->setObjectName(u"lblScriptError"_s);
    lblError_->setWordWrap(true);
    lblError_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lblError_->setStyleSheet(errorStyle);
    lblError_->hide();
    vLayout->addWidget(lblError_);

    options_ = new OptionsBox{QApplication::translate("GCodeSettings", "Script options", nullptr), this};
    options_->setObjectName(u"grbxScriptOptions"_s);
    vLayout->addWidget(options_);
    vLayout->addStretch();

    QObject::connect(leScript_, &QLineEdit::textChanged, this, [this] {
        if(isVisible()) showOptions();
    });
}

QString PluginTab::script() const {
    const QString path = leScript_->text().trimmed();
    return path.isEmpty() ? defaultScriptPath(gcName_) : path;
}

void PluginTab::showOptions() {
    const ScriptInfo info = Generator::read(script());
    lblError_->setText(info.error);
    lblError_->setVisible(!info.ok());
    options_->showScript(Generator::optionsGroup(gcName_), info.options);
    fitWidth(scroll_);
}

void PluginTab::showEvent(QShowEvent* event) {
    AbstractFileSettings::showEvent(event);
    if(!event->spontaneous()) showOptions();
}

void PluginTab::readSettings(MySettings& settings) {
    settings.beginGroup(u"ScriptPaths"_s);
    QString path = settings.value(leScript_->objectName(), QString{}).toString();
    settings.endGroup();
    path = fromStored(path, defaultScriptPath(gcName_));
    options_->reset();
    leScript_->setText(path);
    App::gcSettings().scriptPaths_[gcName_] = path;
}

bool PluginTab::save(MySettings& settings) {
    settings.beginGroup(u"ScriptPaths"_s);
    const QString path = script();
    settings.QSettings::setValue(leScript_->objectName(), toStored(path, defaultScriptPath(gcName_)));
    settings.endGroup();
    const bool another = std::exchange(App::gcSettings().scriptPaths_[gcName_], path) != path;
    return options_->save() || another;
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

    scrollCommon = createScroll(tabWidget);
    auto tabCommon = scrollCommon->widget();
    tabWidget->addTab(scrollCommon, QApplication::translate("GCodeSettings", "Common Settings", nullptr));

    auto vLayout = static_cast<QVBoxLayout*>(tabCommon->layout());

    // Постпроцессор: диалект станка -- файл scripts/posts/<id>.js.
    vLayout->addWidget(new QLabel{QApplication::translate("GCodeSettings", "Postprocessor (CNC controller dialect):", nullptr), tabCommon});
    {
        auto hLayout = new QHBoxLayout;
        cbxPost = new QComboBox{tabCommon};
        cbxPost->setObjectName(u"cbxPost"_s);
        hLayout->addWidget(cbxPost, 1);
        auto btnEdit = new QPushButton{QApplication::translate("GCodeSettings", "Edit", nullptr), tabCommon};
        btnEdit->setObjectName(u"btnEditPost"_s);
        QObject::connect(btnEdit, &QPushButton::clicked, tabCommon, [this, tabCommon] {
            auto* editor = ScriptEditor::open(Post::postsDir() + u'/' + cbxPost->currentData().toString() + u".js"_s);
            // Поправили пост -- описание и параметры под списком уже другие.
            QObject::disconnect(editor, &ScriptEditor::scriptSaved, tabCommon, nullptr);
            QObject::connect(editor, &ScriptEditor::scriptSaved, tabCommon, [this] {
                fillPosts();
                showPostDescription();
            });
        });
        hLayout->addWidget(btnEdit);
        auto btnFolder = new QPushButton{QApplication::translate("GCodeSettings", "Open scripts folder", nullptr), tabCommon};
        QObject::connect(btnFolder, &QPushButton::clicked, tabCommon, [] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(Paths::scripts()));
        });
        hLayout->addWidget(btnFolder);
        vLayout->addLayout(hLayout);
    }
    lblPostDescription = new QLabel{tabCommon};
    lblPostDescription->setWordWrap(true);
    lblPostDescription->setTextInteractionFlags(Qt::TextSelectableByMouse);
    vLayout->addWidget(lblPostDescription);
    postOptions_ = new OptionsBox{QApplication::translate("GCodeSettings", "Postprocessor options", nullptr), tabCommon};
    postOptions_->setObjectName(u"grbxPostOptions"_s);
    vLayout->addWidget(postOptions_);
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
    lblOffsetWarning->setStyleSheet(errorStyle);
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

    vLayout->addWidget(createSkewGroup(tabCommon));
    vLayout->addStretch();

    // Вкладка на каждый gcode-плагин: скрипт и его параметры.
    for(auto& [type, ptr]: App::gCodePlugins()) {
        if(ptr->gcName().isEmpty()) continue;
        auto tab = new PluginTab{ptr, tabWidget};
        pluginTabs_.push_back(tab);
        tabWidget->addTab(tab, tab->windowTitle());
    }
}

Tab::~Tab() { }

//------------------------------------------------------------------------------
// Перекос осей

QGroupBox* Tab::createSkewGroup(QWidget* parent) {
    auto group = new QGroupBox{QApplication::translate("GCodeSettings", "Machine axes skew", nullptr), parent};
    group->setObjectName(u"grbxSkew"_s);
    auto grid = new QGridLayout{group};
    grid->setContentsMargins(6, 6, 6, 6);

    auto hint = new QLabel{QApplication::translate("GCodeSettings",
                               "Cut a rectangle on the machine and measure both of its diagonals, mm. "
                               "Zero diagonals - no compensation.",
                               nullptr),
        group};
    hint->setWordWrap(true);
    grid->addWidget(hint, 0, 0, 1, 6);

    const QString headers[]{
        QApplication::translate("GCodeSettings", "Side X", nullptr),
        QApplication::translate("GCodeSettings", "Side Y", nullptr),
        QApplication::translate("GCodeSettings", "Diagonal ⟋", nullptr),
        QApplication::translate("GCodeSettings", "Diagonal ⟍", nullptr),
    };
    for(int column = 1; const QString& text: headers)
        grid->addWidget(new QLabel{text, group}, 1, column++);
    grid->setColumnStretch(5, 1);

    auto createRow = [&](SkewRow& row, int line, const QString& name, const QString& text) {
        grid->addWidget(new QLabel{text, group}, line, 0);
        auto spinBox = [&](int column, const char* field, const QString& toolTip) {
            auto box = new QDoubleSpinBox{group};
            box->setObjectName(u"dsbx"_s + name + QLatin1StringView{field});
            box->setDecimals(3);
            box->setRange(0.0, 9999.0);
            box->setSingleStep(0.01);
            box->setToolTip(toolTip);
            grid->addWidget(box, line, column);
            QObject::connect(box, &QDoubleSpinBox::valueChanged, group, [&row] { row.showResult(); });
            return box;
        };
        row.result = new QLabel{group};
        row.result->setObjectName(u"lbl"_s + name);
        row.result->setWordWrap(true);
        const Skew defaults;
        row.width = spinBox(1, "Width", QApplication::translate("GCodeSettings", "Side of the rectangle along X, as it was drawn", nullptr));
        row.height = spinBox(2, "Height", QApplication::translate("GCodeSettings", "Side of the rectangle along Y, as it was drawn", nullptr));
        row.diagonal1 = spinBox(3, "Diagonal1", QApplication::translate("GCodeSettings", "From the near left corner to the far right one, as the part lay on the table", nullptr));
        row.diagonal2 = spinBox(4, "Diagonal2", QApplication::translate("GCodeSettings", "From the near right corner to the far left one, as the part lay on the table", nullptr));
        row.width->setValue(defaults.width);
        row.height->setValue(defaults.height);
        grid->addWidget(row.result, line + 1, 1, 1, 5);
        row.showResult();
    };
    createRow(skewRows_[MillRow], 2, u"SkewMill"_s, QApplication::translate("GCodeSettings", "Mill", nullptr));
    createRow(skewRows_[LaserRow], 4, u"SkewLaser"_s, QApplication::translate("GCodeSettings", "Laser", nullptr));
    return group;
}

Skew Tab::SkewRow::skew() const {
    return {
        .width = width->value(),
        .height = height->value(),
        .diagonal1 = diagonal1->value(),
        .diagonal2 = diagonal2->value(),
    };
}

void Tab::SkewRow::showResult() const {
    const Skew value = skew();
    QString text;
    bool error{};
    switch(value.state()) {
    case Skew::Off:
        text = QApplication::translate("GCodeSettings", "not applied", nullptr);
        break;
    case Skew::Mismatch:
        text = QApplication::translate("GCodeSettings", "not applied: the diagonals do not fit the sides", nullptr);
        error = true;
        break;
    case Skew::TooLarge:
        text = QApplication::translate("GCodeSettings", "not applied: the skew is more than %1°", nullptr).arg(Skew::maxAngle);
        error = true;
        break;
    case Skew::Active:
        text = QApplication::translate("GCodeSettings", "angle %1°, %2 mm per 100 mm", nullptr)
                   .arg(QLocale{}.toString(90.0 - value.angle(), 'f', 3), QLocale{}.toString(std::abs(value.sine()) * 100.0, 'f', 2));
        break;
    }
    result->setText(text);
    result->setStyleSheet(error ? errorStyle : QString{});
}

void Tab::SkewRow::read(const MySettings& settings, const Skew& defaults) const {
    settings.getValue(width, defaults.width);
    settings.getValue(height, defaults.height);
    settings.getValue(diagonal1, defaults.diagonal1);
    settings.getValue(diagonal2, defaults.diagonal2);
}

void Tab::SkewRow::write(MySettings& settings) const {
    for(auto box: {width, height, diagonal1, diagonal2}) settings.setValue(box);
}

//------------------------------------------------------------------------------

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
    postOptions_->showScript(Post::optionsGroup(post.id()), post.options());
    fitWidth(scrollCommon);
}

void Tab::readSettings(MySettings& settings) {
    settings.beginGroup(u"GCode"_s);
    App::gcSettings().info_ = settings.getValue(chbxInfo, App::gcSettings().info_);
    App::gcSettings().sameFolder_ = settings.getValue(chbxSameGFolder, App::gcSettings().sameFolder_);

    // Испорченное значение -- на надёжный способ.
    if(settings.getValue(cbxOffsetMethod, int(Geo::OffsetMethod::Capsules)) < 0)
        cbxOffsetMethod->setCurrentIndex(int(Geo::OffsetMethod::Capsules));
    Geo::setOffsetMethod(Geo::OffsetMethod{cbxOffsetMethod->currentIndex()});

    skewRows_[MillRow].read(settings, Skew{});
    skewRows_[LaserRow].read(settings, Skew{});
    App::gcSettings().millSkew_ = skewRows_[MillRow].skew();
    App::gcSettings().laserSkew_ = skewRows_[LaserRow].skew();

    moveOldOptions(settings);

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
    postOptions_->reset();
    showPostDescription();
    App::gcSettings().post().readOptionValues();

    for(auto tab: pluginTabs_)
        tab->readSettings(settings);

    settings.endGroup();
}

void Tab::writeSettings(MySettings& settings) {
    settings.beginGroup(u"GCode"_s);
    App::gcSettings().info_ = settings.setValue(chbxInfo);
    App::gcSettings().sameFolder_ = settings.setValue(chbxSameGFolder);
    Geo::setOffsetMethod(Geo::OffsetMethod{settings.setValue(cbxOffsetMethod)});

    const QString postId = cbxPost->currentData().toString();
    bool changed = std::exchange(App::gcSettings().postId_, postId) != postId;
    settings.QSettings::setValue(u"Post"_s, postId);
    postOptions_->save();
    changed |= App::gcSettings().post().readOptionValues();

    for(auto tab: pluginTabs_)
        changed |= tab->save(settings);

    for(const SkewRow& row: skewRows_) row.write(settings);
    const Skew mill = skewRows_[MillRow].skew(), laser = skewRows_[LaserRow].skew();
    changed |= mill != App::gcSettings().millSkew_ || laser != App::gcSettings().laserSkew_;
    App::gcSettings().millSkew_ = mill;
    App::gcSettings().laserSkew_ = laser;

    settings.endGroup();

    // Готовые УП -- сразу с новым постом и поправкой, а не после следующей записи.
    if(changed) regenerateGCodeFiles();
}

} // namespace GCode
