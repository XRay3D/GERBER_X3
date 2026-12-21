/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once
#include "ex_types.h"
#include "plugintypes.h"
#include <QDialog>

namespace Ui {
class ExcellonDialog;
}

namespace Excellon {
class File;

class FormatDialog : public QDialog {
    Q_OBJECT
    static inline bool showed_;
    bool accepted{};

public:
    explicit FormatDialog(Excellon::File* file);
    ~FormatDialog() override;

    static bool showed() { return showed_; }

private slots:
    void on_pushButton_clicked();
    void on_pbSetAsDefault_clicked();

private:
    Ui::ExcellonDialog* ui;
    Excellon::File* file_;
    const Excellon::Format format_;
    Excellon::Format tmpFormat_;
    const Transform transform_; // до окна: «Отмена» возвращает и сдвиг

    void updateFormat();

    void acceptFormat();
    void rejectFormat();

    void resetFormat();

    // QWidget interface
protected:
    void closeEvent(QCloseEvent* event) override;
    void hideEvent(QHideEvent* event) override;
};

} // namespace Excellon
