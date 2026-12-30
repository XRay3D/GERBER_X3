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

#include <QCheckBox>
#include <QComboBox>

namespace Step {

class SettingsTab : public AbstractFileSettings, Settings {
    Q_OBJECT
    // По галочке на сторону: какие виды модели строить.
    std::array<QCheckBox*, size_t(M3d::View::Count)> chbxView_;
    QComboBox* cbxDepthZero_;

public:
    SettingsTab(QWidget* parent = nullptr);
    ~SettingsTab() override = default;
    void readSettings(MySettings& settings) override;
    void writeSettings(MySettings& settings) override;
};

} // namespace Step
