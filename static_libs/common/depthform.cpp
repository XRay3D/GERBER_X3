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
#include "depthform.h"
#include "app.h"
#include "doublespinbox.h"
#include "project.h"
#include "settings.h"
#include <QtWidgets>

DepthForm::DepthForm(QString&& groupName_, QWidget* parent)
    : QWidget{parent}
    , groupName{std::move(groupName_)} {
    setupUi(this);
    retranslateUi(this);

    connect(dsbx, &QDoubleSpinBox::valueChanged, this, &DepthForm::valueChanged);
    connect(dsbx, &QDoubleSpinBox::valueChanged, [this](double value) {
        if(dsbx->isEnabled()) value_ = value;
    });
    connect(rbCustom, &QRadioButton::toggled, [this](bool checked) {
        if(checked) {
            dsbx->setEnabled(true);
            dsbx->setValue(value_);
        }
    });
    connect(rbCopper, &QRadioButton::toggled, [this](bool checked) {
        if(checked) {
            dsbx->setEnabled(false);
            dsbx->setValue(App::project().copperThickness());
        }
    });
    connect(rbBoard, &QRadioButton::toggled, [this](bool checked) {
        if(checked) {
            dsbx->setEnabled(false);
            dsbx->setValue(App::project().boardThickness());
        }
    });

    // Толщины правят и при открытой форме -- в свойствах проекта.
    connect(&App::project(), &Project::changed, this, &DepthForm::updateThickness);

    MySettings settings;
    settings.beginGroup(groupName);
    settings.getValue("dsbxDepth", value_);
    settings.getValue(rbBoard);
    settings.getValue(rbCopper);
    settings.getValue(rbCustom, true);
    settings.endGroup();
}

DepthForm::~DepthForm() {
    MySettings settings;
    settings.beginGroup(groupName);
    settings.setValue("dsbxDepth", value_);
    settings.setValue(rbBoard);
    settings.setValue(rbCopper);
    settings.setValue(rbCustom);
    settings.endGroup();
}

void DepthForm::updateThickness() {
    if(rbCopper->isChecked())
        dsbx->setValue(App::project().copperThickness());
    else if(rbBoard->isChecked())
        dsbx->setValue(App::project().boardThickness());
}

void DepthForm::showEvent(QShowEvent* event) {
    updateThickness();
    QWidget::showEvent(event);
}

double DepthForm::value() const { return dsbx->value(); }

void DepthForm::setValue(double value) {
    rbCustom->setChecked(true);
    dsbx->setValue(value);
}

void DepthForm::setSource(Source source) {
    (source == Copper ? rbCopper : rbBoard)->setChecked(true);
    updateThickness();
}

void DepthForm::setupUi(QWidget* Form) {
    if(Form->objectName().isEmpty())
        Form->setObjectName(u"Form"_s);

    QHBoxLayout* horizontalLayout = new QHBoxLayout{Form};
    horizontalLayout->setObjectName(u"horizontalLayout"_s);
    horizontalLayout->setContentsMargins(0, 0, 0, 0);
    horizontalLayout->setSpacing(2);

    {
        label = new QLabel{Form};
        label->setObjectName(u"label"_s);

        QFontMetrics fm(font());
        label->setMinimumWidth(std::max(
            fm.horizontalAdvance(QCoreApplication::translate("ToolSelectorForm", "Tool:", nullptr)),
            fm.horizontalAdvance(QCoreApplication::translate("DepthForm", "Depth:", nullptr))));
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        horizontalLayout->addWidget(label);
    }

    horizontalLayout->addSpacing(6);

    {
        QSizePolicy sizePolicy{QSizePolicy::Fixed, QSizePolicy::Fixed};
        sizePolicy.setHorizontalStretch(0);
        sizePolicy.setVerticalStretch(0);

        rbCopper = new QRadioButton{Form};
        rbCopper->setObjectName(u"rbCopper"_s);
        sizePolicy.setHeightForWidth(rbCopper->sizePolicy().hasHeightForWidth());
        rbCopper->setSizePolicy(sizePolicy);
        horizontalLayout->addWidget(rbCopper);

        rbBoard = new QRadioButton{Form};
        rbBoard->setObjectName(u"rbBoard"_s);
        sizePolicy.setHeightForWidth(rbBoard->sizePolicy().hasHeightForWidth());
        rbBoard->setSizePolicy(sizePolicy);
        horizontalLayout->addWidget(rbBoard);

        rbCustom = new QRadioButton{Form};
        rbCustom->setObjectName(u"rbCustom"_s);
        sizePolicy.setHeightForWidth(rbCustom->sizePolicy().hasHeightForWidth());
        rbCustom->setSizePolicy(sizePolicy);
        horizontalLayout->addWidget(rbCustom);
    }

    {
        dsbx = new DoubleSpinBox{Form};
        dsbx->setObjectName(u"dsbx"_s);
        dsbx->setDecimals(3);
        dsbx->setMaximum(100.0);
        dsbx->setSingleStep(0.005);
        dsbx->setMinimumWidth(QFontMetrics(font()).boundingRect(u"10.000 mmm"_s).width());
        horizontalLayout->addWidget(dsbx);
        horizontalLayout->setStretchFactor(dsbx, 1);
    }

    retranslateUi(Form);
    QMetaObject::connectSlotsByName(Form);
}

void DepthForm::retranslateUi(QWidget* Form) {
    Form->setWindowTitle(QApplication::translate("DepthForm", "Form", nullptr));
    Form->setToolTip(QApplication::translate("DepthForm", "Cutting depth", nullptr));

    dsbx->setSuffix(QApplication::translate("DepthForm", " mm", nullptr));
    dsbx->setToolTip(QApplication::translate("DepthForm", "Cutting depth", nullptr));

    label->setText(QCoreApplication::translate("DepthForm", "Depth:", nullptr));

    rbBoard->setText(QApplication::translate("DepthForm", "B", nullptr));
    rbBoard->setToolTip(QApplication::translate("DepthForm", "Board", nullptr));

    rbCopper->setText(QApplication::translate("DepthForm", "C", nullptr));
    rbCopper->setToolTip(QApplication::translate("DepthForm", "Copper", nullptr));

    rbCustom->setText(QApplication::translate("DepthForm", "U", nullptr));
    rbCustom->setToolTip(QApplication::translate("DepthForm", "User", nullptr));
}

#include "moc_depthform.cpp"
