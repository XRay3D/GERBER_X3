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
#include "gc_viewerpane.h"
#include "gc_viewer3d.h"

#include "openglcheck.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>

namespace GCode {

ViewerPane::ViewerPane(bool stock, QWidget* parent)
    : QWidget{parent} {
    auto layout = new QVBoxLayout{this};
    // Без рабочего OpenGL 3D-вид не создаём вовсе: QOpenGLWidget на битом
    // драйвере утащил бы за собой всё приложение.
    if(!OpenGlCheck::available()) {
        auto label = new QLabel{tr("3D preview is unavailable.\n\n%1").arg(OpenGlCheck::howToEnable()), this};
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        layout->addWidget(label);
        return;
    }

    viewer_ = new Viewer3d{this};
    if(stock) viewer_->enableSimulation();
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    toolLayout_ = new QHBoxLayout;
    toolLayout_->setContentsMargins(0, 0, 0, 0);
    auto addButton = [this](const QString& title, auto&& action) {
        auto button = new QPushButton{title, this};
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QPushButton::clicked, viewer_, action);
        toolLayout_->addWidget(button);
    };
    addButton(tr("Fit"), [this] { viewer_->fitToView(); });
    addButton(tr("Iso"), [this] { viewer_->setViewPreset(Viewer3d::Isometric); });
    addButton(tr("Top"), [this] { viewer_->setViewPreset(Viewer3d::Top); });
    addButton(tr("Front"), [this] { viewer_->setViewPreset(Viewer3d::Front); });
    addButton(tr("Left"), [this] { viewer_->setViewPreset(Viewer3d::Left); });

    auto addCheck = [this](const QString& title, bool checked, auto&& action) {
        auto box = new QCheckBox{title, this};
        box->setChecked(checked); // состояние из настроек
        box->setFocusPolicy(Qt::NoFocus);
        connect(box, &QCheckBox::toggled, viewer_, action);
        toolLayout_->addWidget(box);
    };
    addCheck(tr("Rapids"), viewer_->rapidsVisible(), [this](bool checked) { viewer_->setRapidsVisible(checked); });
    addCheck(tr("Perspective"), viewer_->perspective(), [this](bool checked) { viewer_->setPerspective(checked); });
    toolLayout_->addStretch();

    layout->addLayout(toolLayout_);
    layout->addWidget(viewer_, 1);
}

void ViewerPane::addToolWidget(QWidget* widget) {
    if(toolLayout_) toolLayout_->insertWidget(toolLayout_->count() - 1, widget);
    else widget->hide(); // вида нет -- и управлять нечем
}

} // namespace GCode

#include "moc_gc_viewerpane.cpp"
