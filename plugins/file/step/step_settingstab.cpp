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
#include "step_settingstab.h"

#include "settings.h"

#include <QtWidgets>

namespace Step {

SettingsTab::SettingsTab(QWidget* parent)
    : AbstractFileSettings{parent} {
    setObjectName(u"tabStep"_s);
    auto* layout = new QVBoxLayout{this};
    layout->setContentsMargins(6, 6, 6, 6);

    auto* views = new QGroupBox{tr("Views"), this};
    views->setObjectName(u"groupBoxStepViews"_s);
    views->setToolTip(tr("A layer is created per checked side, with the outline of the model\n"
                         "seen from that side, its visible edges and the areas at each depth."));
    auto* viewsLayout = new QFormLayout{views};
    viewsLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
    viewsLayout->setContentsMargins(6, 6, 6, 6);
    const QString labels[]{tr("Top:"), tr("Bottom:"), tr("Front:"), tr("Back:"), tr("Right:"), tr("Left:")};
    for(size_t i{}; i < chbxView_.size(); ++i) {
        chbxView_[i] = new QCheckBox{views};
        chbxView_[i]->setObjectName(u"chbxStepView%1"_s.arg(i)); // он же ключ настройки
        viewsLayout->addRow(labels[i], chbxView_[i]);
    }
    layout->addWidget(views);

    auto* depth = new QGroupBox{tr("Depth of objects"), this};
    depth->setObjectName(u"groupBoxStepDepth"_s);
    auto* depthLayout = new QFormLayout{depth};
    depthLayout->setContentsMargins(6, 6, 6, 6);
    cbxDepthZero_ = new QComboBox{depth};
    cbxDepthZero_->setObjectName(u"cbxStepDepthZero"_s);
    cbxDepthZero_->addItems({tr("Highest point"), tr("Z = 0 of the model")});
    cbxDepthZero_->setToolTip(tr("The surface from which the depth in the top view is measured downwards.\n"
                                 "In the other views it is always the nearest point of the model."));
    depthLayout->addRow(tr("Zero depth:"), cbxDepthZero_);
    layout->addWidget(depth);
    layout->addStretch();
}

void SettingsTab::readSettings(MySettings& settings) {
    settings.beginGroup(u"Step"_s);
    SettingsData data{.views = 0};
    for(size_t i{}; i < chbxView_.size(); ++i)
        if(settings.getValue(chbxView_[i], true)) data.views |= M3d::viewBit(M3d::View(i));
    data.depthZero = settings.getValue(cbxDepthZero_, int(SettingsData::ZeroHighest));
    settings.endGroup();
    setData(data);
}

void SettingsTab::writeSettings(MySettings& settings) {
    settings.beginGroup(u"Step"_s);
    SettingsData data{.views = 0};
    for(size_t i{}; i < chbxView_.size(); ++i)
        if(settings.setValue(chbxView_[i])) data.views |= M3d::viewBit(M3d::View(i));
    data.depthZero = settings.setValue(cbxDepthZero_);
    settings.endGroup();
    setData(data);
}

} // namespace Step

#include "moc_step_settingstab.cpp"
