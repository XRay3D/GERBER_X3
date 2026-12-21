/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 13, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include <QDialog>

class QDialogButtonBox;
class QPushButton;
class QTreeWidget;
class QVBoxLayout;

class DialogAboutPlugins : public QDialog {
    Q_OBJECT

    QDialogButtonBox* buttonBox;
    QTreeWidget* treeWidget;
    QVBoxLayout* verticalLayout;
    QPushButton* pbClose;

    void setupUi(); // setupUi

    void retranslateUi(); // retranslateUi

public:
    DialogAboutPlugins(QWidget* parent = nullptr);
    virtual ~DialogAboutPlugins();
};
