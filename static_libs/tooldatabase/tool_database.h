/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "tool.h"
#include <QDialog>

namespace Ui {
class ToolDatabase;
}
class ToolItem;

class ToolDatabase : public QDialog {
    Q_OBJECT

    static constexpr std::array all{Tool::Drill, Tool::EndMill, Tool::Engraver, Tool::Laser};

public:
    explicit ToolDatabase(
        QWidget* parent = nullptr,
        std::span<const Tool::Type> types = all);

    ~ToolDatabase() override;

public:
    Tool tool() const;

public slots:
    // OK пишет базу в файл, Cancel (и Esc, и закрытие окна) откатывает
    // правки, спросив, если они были.
    void accept() override;
    void reject() override;

private:
    Ui::ToolDatabase* ui;
    Tool tool_;
    // Своя копия: вызывающие передают временный std::array, а span на него
    // повис бы к моменту exec().
    std::vector<Tool::Type> types_;

protected:
    void keyPressEvent(QKeyEvent* evt) override;
    // QWidget interface
    void showEvent(QShowEvent* event) override;
};
