/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 30, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "abstract_fileplugin.h"
#include "step_types.h"

#include <QObject>

namespace Step {

struct Model;

class Plugin : public AbstractFilePlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID ParserInterface_iid FILE "description.json")
    Q_INTERFACES(AbstractFilePlugin)

public:
    explicit Plugin(QObject* parent = nullptr);

    // AbstractFilePlugin interface
    bool thisIsIt(const QString& fileName) override;
    uint32_t type() const override { return STEP; }
    QString folderName() const override { return StepObj::tr("STEP Models"); }
    AbstractFile* loadFile(std::string_view json) const override;
    std::string_view typeName() const override;
    QIcon icon() const override;
    AbstractFileSettings* createSettingsTab(QWidget* parent) override;
    void updateFileModel(AbstractFile* file) override;
    [[nodiscard]] std::vector<Cli::Command> commands() override;
    AbstractFile* parseFile(const QString& fileName, uint32_t type) override;
    [[nodiscard]] QString extension() const override { return u"STEP (*.step *.stp)"_s; }

private:
    std::shared_ptr<const Model> readModel(const QString& fileName);
};

} // namespace Step
