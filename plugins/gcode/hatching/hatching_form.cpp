/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/

#include "hatching_form.h"
#include "graphicsview.h"
#include "settings.h"
#include "ui_hatchingform.h"
#include <QMessageBox>

namespace CrossHatch {

Form::Form(GCode::Plugin* plugin)
    : GCode::Form{plugin, new Creator}
    , ui(new Ui::HatchingForm)
    , names{tr("Raster On"), tr("Hatching Outside"), tr("Hatching Inside")}
    , pixmaps{
          u"pock_rast_climb"_s,
          u"pock_rast_conv"_s,
      } {
    ui->setupUi(content);

    setWindowTitle(tr("CrossHatch Toolpath"));

    MySettings settings;
    settings.beginGroup(u"HatchingForm"_s);
    settings.getValue(ui->cbxPass);
    settings.getValue(ui->dsbxAngle);
    settings.getValue(ui->dsbxHathStep);
    settings.getValue(ui->rbClimb);
    settings.getValue(ui->rbConventional);
    settings.getValue(ui->rbInside);
    settings.getValue(ui->rbOutside);
    readFinishing(settings);
    settings.endGroup();

    showFinishing(true);
    rb_clicked();

    connect(ui->rbClimb, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbConventional, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbInside, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbOutside, &QRadioButton::clicked, this, &Form::rb_clicked);

    connect(ui->toolHolder, &ToolSelectorForm::updateName, this, &Form::updateName);


    //
}

Form::~Form() {

    MySettings settings;
    settings.beginGroup(u"HatchingForm"_s);
    settings.setValue(ui->cbxPass);
    settings.setValue(ui->dsbxAngle);
    settings.setValue(ui->dsbxHathStep);
    settings.setValue(ui->rbClimb);
    settings.setValue(ui->rbConventional);
    settings.setValue(ui->rbInside);
    settings.setValue(ui->rbOutside);
    writeFinishing(settings);
    settings.endGroup();
    delete ui;
}

void Form::computePaths() {
    const auto tool{ui->toolHolder->tool()};

    if(!tool.isValid()) {
        tool.errorMessageBox(this);
        return;
    }

    if(!getNewGcpWithGi()) return;

    gcp.setConvent(ui->rbConventional->isChecked());
    gcp.setSide(side);
    gcp.tools.push_back(tool);

    gcp.params[GCode::Params::Depth] = dsbxDepth->value();
    gcp.params[Creator::HathStep] = ui->dsbxHathStep->value();
    gcp.params[Creator::Pass] = ui->cbxPass->currentIndex();
    gcp.params[Creator::UseAngle] = ui->dsbxAngle->value();
    // if (ui->rbFast->isChecked()) {
    // gcp.params[GCode::Params::Fast] = true;
    // gcp.params[GCode::Params::AccDistance] = (tool.feedRateMmS() * tool.feedRateMmS()) / (2 * ui->dsbxAcc->value());
    // }

    setFinishing(gcp);

    fileCount = 1;
    emit createToolpath(&gcp);
}

void Form::updateName() {
    // const auto& tool { ui->toolHolder->tool() };
    // if (tool.type() != Tool::Laser)
    // ui->rbNormal->setChecked(true);
    // ui->rbFast->setEnabled(tool.type() == Tool::Laser);
    ui->dsbxHathStep->setMinimum(ui->toolHolder->tool().diameter());
    setDefaultName(names[side]);
    updateFinishing(); // сюда же приходит и смена инструмента
}

double Form::finishDiameter() const {
    const Tool& tool = ui->toolHolder->tool();
    return tool.type() == Tool::Laser ? 0.0 : tool.getDiameter(dsbxDepth->value());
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
    updatePixmap();
    updateButtonIconSize();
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

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    // Меньше диаметра фрезы шаг не бывает, и умолчания у него нет: он и есть
    // смысл обработки.
    GCode::FormParam step = number(u"step"_s, u"distance between the lines, mm; at least the tool diameter"_s, ui->dsbxHathStep);
    step.value = u"<mm>"_s;
    step.byDefault.clear();
    step.required = true;
    step.reset = nullptr;
    GCode::FormParams params{
        tool(ui->toolHolder),
        choice(u"side"_s, u"clear outside or inside of the selected contours"_s, {{u"outside"_s, ui->rbOutside}, {u"inside"_s, ui->rbInside}}),
        choice(u"direction"_s, u"milling direction"_s, {{u"climb"_s, ui->rbClimb}, {u"conventional"_s, ui->rbConventional}}),
        std::move(step),
        number(u"angle"_s, u"angle of the lines, degrees"_s, ui->dsbxAngle),
        choice(u"profile"_s, u"profile pass along the walls"_s, ui->cbxPass, {u"none"_s, u"first"_s, u"last"_s}),
    };
    params.append_range(finishParams());
    return params;
}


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
    if(!gcp.tools.empty()) ui->toolHolder->setTool(gcp.tool());
    rb_clicked(); // setChecked не шлёт clicked: сторону и направление снимаем сами

    // Шаг -- после инструмента: updateName() поднимает минимум шага до диаметра.
    if(gcp.params.contains(Creator::HathStep)) ui->dsbxHathStep->setValue(value(Creator::HathStep).toDouble());
    if(gcp.params.contains(Creator::Pass)) ui->cbxPass->setCurrentIndex(static_cast<int>(value(Creator::Pass).toInt()));
    if(gcp.params.contains(Creator::UseAngle)) ui->dsbxAngle->setValue(value(Creator::UseAngle).toDouble());

    GCode::Form::editFile(file);
}

} // namespace CrossHatch

#include "moc_hatching_form.cpp"
