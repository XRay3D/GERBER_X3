/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License:                                                                     *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/

#include "dxf_settingstab.h"

#include <QtWidgets>

namespace Dxf {

SettingsTab::SettingsTab(QWidget* parent)
    : AbstractFileSettings{parent} {
    setObjectName(u"tabDxf"_s);
    auto verticalLayout = new QVBoxLayout{this};
    verticalLayout->setObjectName(u"verticalLayout"_s);
    verticalLayout->setContentsMargins(6, 6, 6, 6);

    auto groupBox = new QGroupBox{this};
    groupBox->setObjectName(u"groupBox"_s);

    auto formLayout = new QFormLayout{groupBox};
    formLayout->setObjectName(u"formLayout"_s);
    formLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
    formLayout->setContentsMargins(6, 6, 6, 6);
    // DefaultFont
    auto labelDefaultFont = new QLabel{groupBox};
    labelDefaultFont->setObjectName(u"labelDefaultFont"_s);
    formLayout->setWidget(0, QFormLayout::LabelRole, labelDefaultFont);

    fcbxDxfDefaultFont = new QFontComboBox{groupBox};
    fcbxDxfDefaultFont->setObjectName(u"fcbxDxfDefaultFont"_s);
    formLayout->setWidget(0, QFormLayout::FieldRole, fcbxDxfDefaultFont);
    // Bold Font
    auto labelBoldFont = new QLabel{groupBox};
    labelBoldFont->setObjectName(u"labelBoldFont"_s);
    formLayout->setWidget(1, QFormLayout::LabelRole, labelBoldFont);

    chbxBoldFont = new QCheckBox{u" "_s, groupBox};
    chbxBoldFont->setObjectName(u"chbxBoldFont"_s);
    formLayout->setWidget(1, QFormLayout::FieldRole, chbxBoldFont);
    // Italic Font
    auto labelItalicFont = new QLabel{groupBox};
    labelItalicFont->setObjectName(u"labelItalicFont"_s);
    formLayout->setWidget(2, QFormLayout::LabelRole, labelItalicFont);

    chbxItalicFont = new QCheckBox{u" "_s, groupBox};
    chbxItalicFont->setObjectName(u"chbxItalicFont"_s);
    formLayout->setWidget(2, QFormLayout::FieldRole, chbxItalicFont);
    // Override Fonts
    auto labelOverrideFonts = new QLabel{groupBox};
    labelOverrideFonts->setObjectName(u"labelOverrideFonts"_s);
    formLayout->setWidget(3, QFormLayout::LabelRole, labelOverrideFonts);

    chbxOverrideFonts = new QCheckBox{u" "_s, groupBox};
    chbxOverrideFonts->setObjectName(u"chbxOverrideFonts"_s);
    formLayout->setWidget(3, QFormLayout::FieldRole, chbxOverrideFonts);

    verticalLayout->addWidget(groupBox);

    // 3D-проекции: какие стороны 3D-модели превращать в слои.
    auto groupBoxViews = new QGroupBox{this};
    groupBoxViews->setObjectName(u"groupBoxViews"_s);
    groupBoxViews->setTitle(QApplication::translate("SettingsDialog", "3D projections", nullptr));
    groupBoxViews->setToolTip(QApplication::translate("SettingsDialog",
        "For files with 3D geometry (polyface/polygon mesh, 3DFACE) a layer is created\n"
        "per checked side, containing the silhouette of the model seen from that side.",
        nullptr));

    auto viewsLayout = new QFormLayout{groupBoxViews};
    viewsLayout->setObjectName(u"viewsLayout"_s);
    viewsLayout->setLabelAlignment(Qt::AlignRight | Qt::AlignTrailing | Qt::AlignVCenter);
    viewsLayout->setContentsMargins(6, 6, 6, 6);

    static constexpr const char* viewLabel[]{
        // Строки уходят в translate() через переменную, и без пометки lupdate
        // их не видит.
        QT_TRANSLATE_NOOP("SettingsDialog", "Top:"),
        QT_TRANSLATE_NOOP("SettingsDialog", "Bottom:"),
        QT_TRANSLATE_NOOP("SettingsDialog", "Front:"),
        QT_TRANSLATE_NOOP("SettingsDialog", "Back:"),
        QT_TRANSLATE_NOOP("SettingsDialog", "Right:"),
        QT_TRANSLATE_NOOP("SettingsDialog", "Left:"),
    };
    for(int i{}; i < int(View::Count); ++i) {
        auto label = new QLabel{QApplication::translate("SettingsDialog", viewLabel[i], nullptr), groupBoxViews};
        viewsLayout->setWidget(i, QFormLayout::LabelRole, label);
        chbxView[i] = new QCheckBox{groupBoxViews};
        chbxView[i]->setObjectName(u"chbxView%1"_s.arg(i));
        viewsLayout->setWidget(i, QFormLayout::FieldRole, chbxView[i]);
    }

    verticalLayout->addWidget(groupBoxViews);

    auto groupBoxPoints = new QGroupBox{this};
    groupBoxPoints->setObjectName(u"groupBoxPoints"_s);
    groupBoxPoints->setTitle(QApplication::translate("SettingsDialog", "Points", nullptr));
    auto pointsLayout = new QFormLayout{groupBoxPoints};
    pointsLayout->setContentsMargins(6, 6, 6, 6);
    cbxPointStyle = new QComboBox{groupBoxPoints};
    cbxPointStyle->setObjectName(u"cbxPointStyle"_s);
    cbxPointStyle->addItem(QApplication::translate("SettingsDialog", "Cross", nullptr));
    cbxPointStyle->addItem(QApplication::translate("SettingsDialog", "Filled circle", nullptr));
    cbxPointStyle->setToolTip(QApplication::translate("SettingsDialog",
        "How POINT entities are drawn. The size is $PDSIZE of the drawing, or 1 mm.\n"
        "A filled circle is a stamp and can be drilled.",
        nullptr));
    pointsLayout->addRow(QApplication::translate("SettingsDialog", "Point style:", nullptr), cbxPointStyle);
    verticalLayout->addWidget(groupBoxPoints);

    auto groupBoxDepth = new QGroupBox{this};
    groupBoxDepth->setObjectName(u"groupBoxDepth"_s);
    groupBoxDepth->setTitle(QApplication::translate("SettingsDialog", "Depth of objects", nullptr));
    auto depthLayout = new QFormLayout{groupBoxDepth};
    depthLayout->setContentsMargins(6, 6, 6, 6);
    cbxDepthZero = new QComboBox{groupBoxDepth};
    cbxDepthZero->setObjectName(u"cbxDepthZero"_s);
    cbxDepthZero->addItem(QApplication::translate("SettingsDialog", "Highest point", nullptr));
    cbxDepthZero->addItem(QApplication::translate("SettingsDialog", "Z = 0 of the drawing", nullptr));
    cbxDepthZero->setToolTip(QApplication::translate("SettingsDialog",
        "The surface from which the depth of flat objects and of the 3D model is measured downwards.\n"
        "Objects above the drawing zero have no depth.",
        nullptr));
    depthLayout->addRow(QApplication::translate("SettingsDialog", "Zero depth:", nullptr), cbxDepthZero);
    verticalLayout->addWidget(groupBoxDepth);

    auto verticalSpacer = new QSpacerItem{20, 40, QSizePolicy::Minimum, QSizePolicy::Expanding};
    verticalLayout->addItem(verticalSpacer);

    chbxBoldFont->setText(QString());
    chbxItalicFont->setText(QString());
    chbxOverrideFonts->setText(QString());

    groupBox->setTitle(QApplication::translate("SettingsDialog", "Font", nullptr));

    labelBoldFont->setText(QApplication::translate("SettingsDialog", "Bold:", nullptr));
    labelDefaultFont->setText(QApplication::translate("SettingsDialog", "Default Font:", nullptr));
    labelItalicFont->setText(QApplication::translate("SettingsDialog", "Italic:", nullptr));
    labelOverrideFonts->setText(QApplication::translate("SettingsDialog", "Override declared fonts in DXF:", nullptr));
}

SettingsTab::~SettingsTab() { }

void SettingsTab::readSettings(MySettings& settings) {
    settings.beginGroup(u"Dxf"_s);
    SettingsData data;
    data.defaultFont = settings.getValue(fcbxDxfDefaultFont, u"Arial"_s);
    data.boldFont = settings.getValue(chbxBoldFont, false);
    data.italicFont = settings.getValue(chbxItalicFont, false);
    data.overrideFonts = settings.getValue(chbxOverrideFonts, false);
    data.views = {};
    for(int i{}; i < int(View::Count); ++i)
        if(settings.getValue(chbxView[i], bool(AllViews & viewBit(View(i)))))
            data.views |= viewBit(View(i));
    data.pointStyle = settings.getValue(cbxPointStyle, int(SettingsData::PointCross));
    data.depthZero = settings.getValue(cbxDepthZero, int(SettingsData::ZeroHighest));
    settings.endGroup();
    setData(std::move(data));
}

void SettingsTab::writeSettings(MySettings& settings) {
    settings.beginGroup(u"Dxf"_s);
    SettingsData data;
    data.defaultFont = settings.setValue(fcbxDxfDefaultFont);
    data.boldFont = settings.setValue(chbxBoldFont);
    data.italicFont = settings.setValue(chbxItalicFont);
    data.overrideFonts = settings.setValue(chbxOverrideFonts);
    data.views = {};
    for(int i{}; i < int(View::Count); ++i)
        if(settings.setValue(chbxView[i]))
            data.views |= viewBit(View(i));
    data.pointStyle = settings.setValue(cbxPointStyle);
    data.depthZero = settings.setValue(cbxDepthZero);
    settings.endGroup();
    setData(std::move(data));
}

} // namespace Dxf
