/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "gc_form.h"
#include "gc_plugin.h"
#include "gc_steps_js.h"
#include "toolpath.h"

class ToolSelectorForm;

namespace GCode {
class OptionsView;
}

namespace Toolpath {

class Form : public GCode::Form {
    Q_OBJECT

public:
    explicit Form(GCode::Plugin* plugin);

    void editFile(GCode::File* file) override;

protected:
    void showEvent(QShowEvent* event) override;
    void computePaths() override;
    void updateName() override;
    GCode::FormParams ownParams() override;
    double minDepth() const override { return 0.0; }
    double finishDiameter() const override;
    void applyParams(const Cli::Values& values) override;

private:
    ToolSelectorForm* toolHolder;
    QComboBox* cbxScript;
    QLabel* lblError;
    QGroupBox* grbxSide;
    QGroupBox* grbxDirection;
    QRadioButton* rbOutside;
    QRadioButton* rbInside;
    QRadioButton* rbOn;
    QRadioButton* rbClimb;
    QRadioButton* rbConventional;
    GCode::OptionsView* options;
    QFileSystemWatcher* watcher_{};

    GCode::ScriptInfo info_;
    QString shown_; // сценарий, чьи параметры сейчас в дереве
    size_t fitted_{}; // инструмент, под который сценарий уже подстраивал параметры

    // Спросить у сценария значения под выбранный инструмент (его adjust(p, tool)).
    // all -- подставить все; иначе только те, что стоят по умолчанию.
    void adjustToTool(bool all);

    QString script() const { return cbxScript->currentText(); }
    void listScripts();
    // Показать параметры выбранного сценария; значения -- запомненные.
    void loadScript();
    void rememberValues() const;
};

class GCPluginImpl final : public GCode::Plugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID GCodeInterface_iid FILE "description.json")
    Q_INTERFACES(GCode::Plugin)
    Form form{this};

public:
    QIcon icon() const override { return QIcon::fromTheme(u"script-path"_s); }
    QKeySequence keySequence() const override { return {u"Ctrl+Shift+J"_s}; }
    QWidget* createForm() override { return &form; }
    QString gcName() const override { return u"Toolpath"_s; }
    uint32_t type() const override { return TOOLPATH; }
    AbstractFile* loadFile(std::string_view json) const override { return Serial::load<File>(json); }
    std::string_view typeName() const override { return Serial::typeNameOf<File>(); }
};

} // namespace Toolpath
