/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/

#include "pocketraster_form.h"
#include "gi_dbg.h"
#include "ui_pocketrasterform.h"

#include "graphicsview.h"
#include "settings.h"
#include <QMessageBox>

namespace PocketRaster {

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, new Creator}
    , ui(new Ui::PocketRasterForm)
    , names{tr("Raster On"), tr("Raster Outside"), tr("Raster Inside")} {
    ui->setupUi(content);

    setWindowTitle(tr("Pocket Raster Toolpath"));

    MySettings settings;
    settings.beginGroup(u"PocketRasterForm"_s);
    settings.getValue(ui->cbxPass);
    settings.getValue(ui->dsbxAcc);
    settings.getValue(ui->dsbxAngle);
    settings.getValue(ui->rbClimb);
    settings.getValue(ui->rbConventional);
    settings.getValue(ui->rbFast);
    settings.getValue(ui->rbInside);
    settings.getValue(ui->rbNormal);
    settings.getValue(ui->rbOutside);
    settings.endGroup();

    rb_clicked();

    connect(ui->rbClimb, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbConventional, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbInside, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbOutside, &QRadioButton::clicked, this, &Form::rb_clicked);

    connect(ui->toolHolder1, &ToolSelectorForm::updateName, this, &Form::updateName);

    connect(leName, &QLineEdit::textChanged, this, &Form::onNameTextChanged);

    //
}

Form::~Form() {

    MySettings settings;
    settings.beginGroup(u"PocketRasterForm"_s);
    settings.setValue(ui->cbxPass);
    settings.setValue(ui->dsbxAcc);
    settings.setValue(ui->dsbxAngle);
    settings.setValue(ui->rbClimb);
    settings.setValue(ui->rbConventional);
    settings.setValue(ui->rbFast);
    settings.setValue(ui->rbInside);
    settings.setValue(ui->rbNormal);
    settings.setValue(ui->rbOutside);
    settings.endGroup();
    delete ui;
}

void Form::computePaths() {
    const auto tool{ui->toolHolder1->tool()};

    if(!tool.isValid()) {
        tool.errorMessageBox(this);
        return;
    }

    if(!getNewGcpWithGi()) return;

    gcp.setConvent(ui->rbConventional->isChecked());
    gcp.setSide(side);
    gcp.tools.push_back(tool);

    gcp.params[Creator::UseAngle] = ui->dsbxAngle->value();
    gcp.params[GCode::Params::Depth] = dsbxDepth->value();
    gcp.params[Creator::Pass] = ui->cbxPass->currentIndex();
    if(ui->rbFast->isChecked()) {
        gcp.params[Creator::Fast] = true;
        gcp.params[Creator::AccDistance] = (tool.feedRate_mmPerSec() * tool.feedRate_mmPerSec()) / (2 * ui->dsbxAcc->value());
    }

    fileCount = 1;
    emit createToolpath(&gcp);
}

void Form::updateName() {
    const auto& tool{ui->toolHolder1->tool()};
    if(tool.type() != Tool::Laser)
        ui->rbNormal->setChecked(true);
    ui->rbFast->setEnabled(tool.type() == Tool::Laser);

    leName->setText(names[side]);
}

void Form::updatePixmap() {
    ui->lblPixmap->setPixmap(QIcon::fromTheme(pixmaps[direction]).pixmap(QSize(150, 150)));
}

void Form::rb_clicked() {

    if(ui->rbOutside->isChecked())
        side = GCode::Outer;
    else if(ui->rbInside->isChecked())
        side = GCode::Inner;

    if(ui->rbClimb->isChecked())
        direction = GCode::Climb;
    else if(ui->rbConventional->isChecked())
        direction = GCode::Conventional;

    updateName();
    updateButtonIconSize();

    updatePixmap();
}

void Form::resizeEvent(QResizeEvent* event) {
    updatePixmap();
    QWidget::resizeEvent(event);
}

void Form::showEvent(QShowEvent* event) {
    updatePixmap();
    // Базовая, а не QWidget: в GCode::Form::showEvent сбрасывается режим правки.
    GCode::Form::showEvent(event);
}

void Form::onNameTextChanged(const QString& arg1) { fileName_ = arg1; }

void Form::editFile(GCode::File* file) {
    const GCode::Params& gcp = file->params();
    auto value = [&gcp](const QString& key) {
        auto it = gcp.params.find(key);
        return it == gcp.params.end() ? GCode::Variant{} : it->second;
    };

    // Радиокнопки и инструмент первыми: rb_clicked() зовёт updateName() и
    // перебил бы имя. Базовая ставит имя после этого.
    if(gcp.params.contains(GCode::Params::Side))
        (gcp.side() == GCode::Inner ? ui->rbInside : ui->rbOutside)->setChecked(true);
    if(gcp.params.contains(GCode::Params::Convent))
        (gcp.convent() ? ui->rbConventional : ui->rbClimb)->setChecked(true);
    // Инструмент -- копия, снятая при расчёте: в базе его могло уже не остаться.
    if(!gcp.tools.empty()) ui->toolHolder1->setTool(gcp.tool());
    rb_clicked(); // setChecked не шлёт clicked: сторону и направление снимаем сами

    if(gcp.params.contains(Creator::UseAngle)) ui->dsbxAngle->setValue(value(Creator::UseAngle).toDouble());
    if(gcp.params.contains(Creator::Pass)) ui->cbxPass->setCurrentIndex(static_cast<int>(value(Creator::Pass).toInt()));
    if(value(Creator::Fast).toBool()) {
        ui->rbFast->setChecked(true);
        // AccDistance = v^2 / (2a) -- обратно к ускорению a = v^2 / (2 AccDistance).
        if(const double dist = value(Creator::AccDistance).toDouble(); dist > 0.0 && !gcp.tools.empty()) {
            const double v = gcp.tool().feedRate_mmPerSec();
            ui->dsbxAcc->setValue(v * v / (2.0 * dist));
        }
    } else
        ui->rbNormal->setChecked(true);

    GCode::Form::editFile(file);
}

} // namespace PocketRaster

#include "moc_pocketraster_form.cpp"
