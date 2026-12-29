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
    settings.getValue(ui->chbxOneWay);
    settings.getValue(ui->chbxSpotScan);
    readFinishing(settings);
    settings.endGroup();

    showFinishing(true);
    rb_clicked();

    connect(ui->rbClimb, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbConventional, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbInside, &QRadioButton::clicked, this, &Form::rb_clicked);
    connect(ui->rbOutside, &QRadioButton::clicked, this, &Form::rb_clicked);

    connect(ui->toolHolder1, &ToolSelectorForm::updateName, this, &Form::updateName);
    connect(ui->toolHolder1, &ToolSelectorForm::updateName, this, &Form::offerSpotScan);
    connect(ui->rbFast, &QRadioButton::toggled, this, &Form::updateSpotScan);
    connect(ui->rbFast, &QRadioButton::clicked, this, &Form::offerSpotScan);
    connect(ui->chbxSpotScan, &QCheckBox::toggled, this, &Form::updateSpotScan);
    updateSpotScan();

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
    settings.setValue(ui->chbxOneWay);
    settings.setValue(ui->chbxSpotScan);
    writeFinishing(settings);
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
        gcp.params[Creator::OneWay] = ui->chbxOneWay->isChecked();
        if(ui->chbxSpotScan->isChecked())
            if(const auto scan = Creator::spotScan(tool, gcp.mirrored())) {
                gcp.params[Creator::SpotScan] = true;
                gcp.params[Creator::UseAngle] = scan->angle;
            }
        gcp.params[Creator::AccDistance] = (tool.feedRate_mmPerSec() * tool.feedRate_mmPerSec()) / (2 * ui->dsbxAcc->value());
    }

    setFinishing(gcp);

    fileCount = 1;
    emit createToolpath(&gcp);
}

void Form::updateName() {
    const auto& tool{ui->toolHolder1->tool()};
    if(tool.type() != Tool::Laser)
        ui->rbNormal->setChecked(true);
    ui->rbFast->setEnabled(tool.type() == Tool::Laser);
    updateSpotScan();

    setDefaultName(names[side]);
    updateFinishing(); // сюда же приходит и смена инструмента
}

double Form::finishDiameter() const {
    const Tool& tool = ui->toolHolder1->tool();
    return tool.type() == Tool::Laser ? 0.0 : tool.getDiameter(dsbxDepth->value());
}

void Form::updateSpotScan() {
    const auto scan = Creator::spotScan(ui->toolHolder1->tool(), false);
    const bool available = scan && ui->rbFast->isChecked();
    ui->chbxSpotScan->setVisible(available);
    ui->chbxOneWay->setVisible(ui->rbFast->isChecked());
    // Угол программа берёт сама: у платы снизу он другой, а сторона известна
    // только при расчёте.
    ui->dsbxAngle->setEnabled(!available || !ui->chbxSpotScan->isChecked());
}

void Form::offerSpotScan() {
    const Tool& tool = ui->toolHolder1->tool();
    const auto scan = Creator::spotScan(tool, false);
    const QSizeF spot = scan ? QSizeF{tool.diameter(), tool.spotHeight()} : QSizeF{};
    if(editing_ || Cli::active() || !scan || !isVisible() || !ui->rbFast->isChecked()
        || ui->chbxSpotScan->isChecked() || spot == offeredSpot_)
        return;
    offeredSpot_ = spot;
    const bool yes = QMessageBox::question(this, tr("Fast exposure"),
        tr("The laser spot is elongated: %1×%2 mm. Rows running across its long side expose the board %3 times faster: the row spacing becomes %4 mm, and the raster angle follows the spot.\n\n"
           "The exposure dose decreases by the same factor: check the feed rate and the power. The edge is exposed by the profile pass: it will be turned on if it is off.\n\nSet the angle and the stepover for the spot?")
            .arg(tool.diameter()).arg(tool.spotHeight()).arg(scan->gain, 0, 'g', 2).arg(scan->step, 0, 'g', 3)) == QMessageBox::Yes;
    ui->chbxSpotScan->setChecked(yes);
    // Чем шире шаг, тем заметнее ступеньки по краю: без профиля их не закрыть.
    if(yes && ui->cbxPass->currentIndex() == Creator::NoProfilePass)
        ui->cbxPass->setCurrentIndex(Creator::Last);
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

GCode::FormParams Form::ownParams() {
    using namespace GCode::Field;
    GCode::FormParams params{
        tool(ui->toolHolder1),
        choice(u"side"_s, u"clear outside or inside of the selected contours"_s, {{u"outside"_s, ui->rbOutside}, {u"inside"_s, ui->rbInside}}),
        choice(u"direction"_s, u"milling direction"_s, {{u"climb"_s, ui->rbClimb}, {u"conventional"_s, ui->rbConventional}}),
        choice(u"mode"_s, u"milling, or laser exposure row by row"_s, {{u"milling"_s, ui->rbNormal}, {u"hldi"_s, ui->rbFast}}),
        choice(u"profile"_s, u"profile pass along the walls"_s, ui->cbxPass, {u"none"_s, u"first"_s, u"last"_s}),
        number(u"angle"_s, u"angle of the rows, degrees"_s, ui->dsbxAngle),
        number(u"acceleration"_s, u"hldi: acceleration of the machine, mm/s²"_s, ui->dsbxAcc),
        flag(u"one-way"_s, u"hldi: expose in one direction only"_s, ui->chbxOneWay),
        flag(u"spot-angle"_s, u"hldi: angle and stepover by the elongated laser spot"_s, ui->chbxSpotScan),
    };
    params.append_range(finishParams());
    return params;
}


void Form::editFile(GCode::File* file) {
    const QScopedValueRollback editing{editing_, true};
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
        ui->chbxOneWay->setChecked(value(Creator::OneWay).toBool());
        ui->chbxSpotScan->setChecked(value(Creator::SpotScan).toBool());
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
