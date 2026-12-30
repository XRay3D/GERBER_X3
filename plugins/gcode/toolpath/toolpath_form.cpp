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
#include "toolpath_form.h"

#include "gc_options.h"
#include "paths.h"
#include "scripteditor.h"
#include "settings.h"
#include "tool_selectorform.h"

#include <QDesktopServices>
#include <QFileSystemWatcher>

namespace Toolpath {

namespace {

QString valuesGroup(const QString& script) { return u"GCode/Toolpaths/"_s + script; }

} // namespace

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, new Creator} {
    setWindowTitle(tr("Scripted Toolpath"));

    // По имени родителя ToolSelectorForm называет файл выбранного инструмента.
    content->setObjectName(u"ToolpathForm"_s);
    toolHolder = new ToolSelectorForm{content};
    toolHolder->setObjectName(u"toolHolder"_s);

    cbxScript = new QComboBox{content};
    cbxScript->setObjectName(u"cbxScript"_s);
    cbxScript->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred); // растёт до высоты кнопок

    auto button = [this](const QString& icon, const QString& tip) {
        auto pb = new QToolButton{content};
        pb->setIcon(QIcon::fromTheme(icon));
        pb->setIconSize({24, 24}); // как в окне фигуры-скрипта: кнопка высотой со список
        pb->setToolTip(tip);
        return pb;
    };
    auto pbReload = button(u"view-refresh"_s, tr("Read the script again"));
    auto pbEdit = button(u"document-edit"_s, tr("Edit the script"));
    auto pbFolder = button(u"folder"_s, tr("Open the folder of toolpath scripts"));
    // Имена -- литералами: по ним справка привязывает страницу к виджету.
    pbReload->setObjectName(u"pbReload"_s);
    pbEdit->setObjectName(u"pbEdit"_s);
    pbFolder->setObjectName(u"pbFolder"_s);

    lblError = new QLabel{content};
    lblError->setObjectName(u"lblError"_s);
    lblError->setWordWrap(true);
    lblError->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QPalette red;
    red.setColor(QPalette::WindowText, Qt::red);
    lblError->setPalette(red);
    lblError->hide();

    grbxSide = new QGroupBox{tr("Side"), content};
    grbxSide->setObjectName(u"grbxSide"_s);
    rbOutside = new QRadioButton{tr("Outside"), grbxSide};
    rbInside = new QRadioButton{tr("Inside"), grbxSide};
    rbOn = new QRadioButton{tr("On"), grbxSide};
    rbOutside->setObjectName(u"rbOutside"_s);
    rbInside->setObjectName(u"rbInside"_s);
    rbOn->setObjectName(u"rbOn"_s);
    rbOutside->setChecked(true);
    auto sideLayout = new QHBoxLayout{grbxSide};
    sideLayout->setContentsMargins(6, 2, 6, 2); // строка переключателей, а не панель: без воздуха стиля
    sideLayout->addWidget(rbOutside);
    sideLayout->addWidget(rbInside);
    sideLayout->addWidget(rbOn);

    grbxDirection = new QGroupBox{tr("Direction"), content};
    grbxDirection->setObjectName(u"grbxDirection"_s);
    rbClimb = new QRadioButton{tr("Climb"), grbxDirection};
    rbConventional = new QRadioButton{tr("Conventional"), grbxDirection};
    rbClimb->setObjectName(u"rbClimb"_s);
    rbConventional->setObjectName(u"rbConventional"_s);
    rbClimb->setChecked(true);
    auto directionLayout = new QHBoxLayout{grbxDirection};
    directionLayout->setContentsMargins(6, 2, 6, 2);
    directionLayout->addWidget(rbClimb);
    directionLayout->addWidget(rbConventional);

    options = new GCode::OptionsView{content};
    options->setObjectName(u"scriptOptions"_s);

    auto scriptRow = new QHBoxLayout;
    scriptRow->addWidget(new QLabel{tr("Script:"), content});
    scriptRow->addWidget(cbxScript, 1);
    scriptRow->addWidget(pbEdit);
    scriptRow->addWidget(pbReload);
    scriptRow->addWidget(pbFolder);

    auto layout = new QVBoxLayout{content};
    layout->setContentsMargins({});
    layout->addWidget(toolHolder);
    layout->addLayout(scriptRow);
    layout->addWidget(lblError);
    layout->addWidget(grbxSide);
    layout->addWidget(grbxDirection);
    layout->addWidget(options);
    layout->addStretch(1);

    GCode::File::ensureDefaultScripts();
    QDir{}.mkpath(GCode::toolpathsDir());
    listScripts();

    MySettings settings;
    settings.beginGroup(u"ToolpathForm"_s);
    if(const int at = cbxScript->findText(settings.value(u"script"_s).toString()); at >= 0) cbxScript->setCurrentIndex(at);
    settings.getValue(rbOutside);
    settings.getValue(rbInside);
    settings.getValue(rbOn);
    settings.getValue(rbClimb);
    settings.getValue(rbConventional);
    readFinishing(settings);
    settings.endGroup();
    loadScript();

    connect(cbxScript, &QComboBox::currentIndexChanged, this, &Form::loadScript);
    connect(pbReload, &QToolButton::clicked, this, &Form::loadScript);
    connect(pbEdit, &QToolButton::clicked, this, [this] {
        const QString name = cbxScript->currentText();
        ScriptEditor::open(name.isEmpty() ? QString{} : GCode::toolpathsDir() + u'/' + name + u".js"_s);
    });
    connect(pbFolder, &QToolButton::clicked, this, [] { QDesktopServices::openUrl(QUrl::fromLocalFile(GCode::toolpathsDir())); });
    connect(toolHolder, &ToolSelectorForm::updateName, this, &Form::updateName);
    connect(toolHolder, &ToolSelectorForm::updateName, this, &Form::updateFinishing);
    updateFinishing();
    // Другой инструмент -- сценарий подставляет под него свои параметры.
    fitted_ = toolHolder->tool().hash();
    connect(toolHolder, &ToolSelectorForm::updateName, this, [this] {
        const size_t tool = toolHolder->tool().hash();
        if(tool != std::exchange(fitted_, tool)) adjustToTool(true);
    });

    // Сценарий правят в редакторе рядом: список и параметры идут за файлами.
    watcher_ = new QFileSystemWatcher{this};
    watcher_->addPath(GCode::toolpathsDir());
    auto later = [this] {
        QTimer::singleShot(150, this, [this] {
            listScripts();
            loadScript();
        });
    };
    connect(watcher_, &QFileSystemWatcher::directoryChanged, this, later);
    connect(watcher_, &QFileSystemWatcher::fileChanged, this, later);

    // Форма -- поле плагина и переживает программу: настройки пишутся, пока та жива.
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        delete std::exchange(watcher_, nullptr);
        if(Cli::active()) return;
        rememberValues();
        MySettings settings;
        settings.beginGroup(u"ToolpathForm"_s);
        settings.QSettings::setValue(u"script"_s, script());
        settings.setValue(rbOutside);
        settings.setValue(rbInside);
        settings.setValue(rbOn);
        settings.setValue(rbClimb);
        settings.setValue(rbConventional);
        writeFinishing(settings);
        settings.endGroup();
    });
}

void Form::listScripts() {
    const QString current = script();
    const QSignalBlocker blocker{cbxScript};
    cbxScript->clear();
    cbxScript->addItems(QDir{GCode::toolpathsDir()}.entryList({u"*.js"_s}, QDir::Files | QDir::Readable, QDir::Name));
    if(const int at = cbxScript->findText(current); at >= 0) cbxScript->setCurrentIndex(at);
}

void Form::rememberValues() const {
    if(shown_.isEmpty()) return;
    QSettings settings;
    settings.beginGroup(valuesGroup(shown_));
    settings.remove(QString{});
    const QVariantMap values = options->values();
    for(const GCode::Option& option: options->options())
        if(const QVariant value = values.value(option.name); value != option.byDefault) settings.setValue(option.name, value);
}

void Form::loadScript() {
    if(!Cli::active()) rememberValues();
    shown_.clear();
    const QString name = script();
    const QString path = GCode::toolpathsDir() + u'/' + name;
    if(name.isEmpty()) {
        info_ = {};
        info_.error = tr("There are no scripts in %1").arg(GCode::toolpathsDir());
    } else {
        info_ = GCode::ScriptInfo::read(path);
        if(info_.ok() && !info_.functions.contains(u"build"_s)) info_.error = name + u": no build(p, tp) function"_s;
        if(watcher_ && !watcher_->files().contains(path)) watcher_->addPath(path);
    }
    lblError->setText(info_.error);
    lblError->setVisible(!info_.ok());
    pbCreate->setEnabled(info_.ok());

    // Сторону, направление и чистовой показываем тем сценариям, которые о них спросили.
    grbxSide->setVisible(info_.uses.contains(u"side"_s));
    grbxDirection->setVisible(info_.uses.contains(u"direction"_s));
    grbxFinish->setVisible(info_.uses.contains(u"finish"_s));

    QVariantMap stored;
    if(!Cli::active() && info_.ok()) {
        QSettings settings;
        settings.beginGroup(valuesGroup(name));
        for(const QString& key: settings.childKeys()) stored[key] = settings.value(key);
    }
    options->setOptions(info_.options, GCode::optionValues(info_.options, stored));
    options->setVisible(!info_.options.empty());
    if(info_.ok()) shown_ = name;
    adjustToTool(false);
    updateName();
}

void Form::adjustToTool(bool all) {
    if(!info_.ok() || !info_.functions.contains(u"adjust"_s)) return;
    const Tool tool{toolHolder->tool()};
    if(!tool.isValid()) return;

    QString error;
    const QVariantMap current = options->values();
    const QVariantMap advised = GCode::adjustOptions(GCode::toolpathsDir() + u'/' + script(), info_.options, current, tool, error);
    if(!error.isEmpty()) {
        info_.error = error;
        lblError->setText(error);
        lblError->setVisible(true);
        pbCreate->setEnabled(false);
        return;
    }
    for(const GCode::Option& option: info_.options)
        if(const auto value = advised.constFind(option.name); value != advised.cend())
            if(all || current.value(option.name) == option.byDefault) options->setValue(option.name, *value);
}

double Form::finishDiameter() const {
    const Tool tool{toolHolder->tool()};
    return tool.isValid() && tool.type() != Tool::Laser ? tool.getDiameter(dsbxDepth->value()) : 0.0;
}

void Form::showEvent(QShowEvent* event) {
    if(!event->spontaneous() && !isBusy()) {
        listScripts();
        if(shown_ != script()) loadScript();
    }
    GCode::Form::showEvent(event);
}

void Form::computePaths() {
    const Tool tool{toolHolder->tool()};
    if(!tool.isValid()) {
        tool.errorMessageBox(this);
        return;
    }
    if(!info_.ok()) return;
    if(!getNewGcpWithGi()) return;

    // Сценарию, который о стороне и направлении не спрашивал, -- обычные.
    side = !info_.uses.contains(u"side"_s) ? GCode::Outer : rbOn->isChecked() ? GCode::On
        : rbInside->isChecked()                                                 ? GCode::Inner
                                                                                : GCode::Outer;
    gcp.setConvent(info_.uses.contains(u"direction"_s) && rbConventional->isChecked());
    gcp.setSide(side);
    gcp.tools.push_back(tool);
    gcp.params[GCode::Params::Depth] = dsbxDepth->value();
    setFinishing(gcp);
    gcp.params[Creator::Script] = script();
    GCode::storeOptions(gcp, Creator::Script, options->values());

    fileCount = 1;
    emit createToolpath(&gcp);
}

void Form::updateName() {
    // isolation.js -> «Isolation»
    QString name = QFileInfo{script()}.completeBaseName();
    if(!name.isEmpty()) name[0] = name[0].toUpper();
    setDefaultName(name.isEmpty() ? tr("Scripted") : name);
}

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    GCode::FormParam scriptParam{
        {.name = u"script"_s, .value = u"<file>"_s, .help = u"script from scripts/toolpaths, with or without .js"_s, .required = true}
    };
    scriptParam.set = [this](const QStringList& values) {
        listScripts();
        QString name = values.last();
        if(!name.endsWith(u".js"_s)) name += u".js"_s;
        const int at = cbxScript->findText(name);
        if(at < 0) {
            QStringList names;
            for(int i{}; i < cbxScript->count(); ++i) names << cbxScript->itemText(i);
            throw Cli::UsageError{u"there is no script \"%1\"; there are: %2"_s.arg(name, names.join(u", "_s))};
        }
        cbxScript->setCurrentIndex(at);
        loadScript(); // и когда сценарий тот же: параметры -- в его умолчания
        if(!info_.ok()) throw Cli::Error{info_.error};
    };
    GCode::FormParams params{
        tool(toolHolder),
        std::move(scriptParam),
        choice(u"side"_s, u"side of the selected contours, for the scripts that use it"_s, {{u"outside"_s, rbOutside}, {u"inside"_s, rbInside}, {u"on"_s, rbOn}}),
        choice(u"direction"_s, u"milling direction, for the scripts that use it"_s, {{u"climb"_s, rbClimb}, {u"conventional"_s, rbConventional}}),
        // Свои параметры сценария -- какие он объявил; разбирает applyParams.
        GCode::FormParam{{.name = u"<option>"_s, .value = u"<value>"_s, .help = u"an option declared by the script, its name with dashes: step-over=0.4"_s}},
    };
    params.append_range(finishParams());
    return params;
}

void Form::applyParams(const Cli::Values& values) {
    const GCode::FormParams& known = commandParams();
    // Молча без чистового -- не то, что просили.
    if(grbxFinish->isChecked() && !info_.uses.contains(u"finish"_s))
        throw Cli::UsageError{u"the script %1 has no finishing pass"_s.arg(script())};
    for(const auto& [name, text]: values.items) {
        if(name.startsWith(u"hook-") || r::contains(known, name, &GCode::FormParam::name)) continue;
        const auto& declared = options->options();
        const auto option = r::find(declared, name, [](const GCode::Option& option) { return GCode::kebab(option.name); });
        if(option == declared.end()) throw Cli::UsageError{u"the script %1 has no option %2"_s.arg(script(), name)};
        options->setValue(option->name, GCode::optionValue(*option, name, text));
    }
}

void Form::editFile(GCode::File* file) {
    const GCode::Params& params = file->params();
    auto text = [&params](const QString& key) {
        const auto it = params.params.find(key);
        return it == params.params.end() ? QString{} : it->second.toString();
    };

    // Инструмент -- копия, снятая при расчёте: в базе его могло уже не остаться.
    // Ставится первым и без подстройки: значения придут из самой УП.
    if(!params.tools.empty()) {
        fitted_ = params.tool().hash();
        toolHolder->setTool(params.tool());
    }

    listScripts();
    if(const int at = cbxScript->findText(text(Creator::Script)); at >= 0) cbxScript->setCurrentIndex(at);
    loadScript();
    // Значения -- те, с которыми УП считали, а не запомненные последними.
    if(shown_ == text(Creator::Script))
        for(const auto& [name, value]: GCode::loadOptions(params, Creator::Script).asKeyValueRange()) options->setValue(name, value);

    if(params.params.contains(GCode::Params::Side))
        (params.side() == GCode::On ? rbOn : params.side() == GCode::Inner ? rbInside
                                                                           : rbOutside)
            ->setChecked(true);
    if(params.params.contains(GCode::Params::Convent))
        (params.convent() ? rbConventional : rbClimb)->setChecked(true);
    GCode::Form::editFile(file);
}

} // namespace Toolpath

#include "moc_toolpath_form.cpp"
