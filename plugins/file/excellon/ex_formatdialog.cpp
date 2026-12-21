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
#include "ex_formatdialog.h"
#include "ui_excellondialog.h"

#include "ex_file.h"
#include "gi.h"
#include "graphicsview.h"
#include "project.h"
#include <QMessageBox>
#include <cmath>

#include "ex_settingstab.h"

namespace Excellon {

FormatDialog::FormatDialog(Excellon::File* file)
    : ui(new Ui::ExcellonDialog)
    , file_(file)
    , format_(file->format())
    , tmpFormat_(file->format())
    , transform_(file->transform()) {
    showed_ = true;

    ui->setupUi(this);
    setObjectName(u"ExcellonDialog"_s);

    setWindowFlag(Qt::WindowStaysOnTopHint);
    setWindowTitle(file->shortName());

    ui->sbxInteger->setValue(format_.integer);
    ui->sbxDecimal->setValue(format_.decimal);

    ui->rbInches->setChecked(!format_.unitMode);
    ui->rbMillimeters->setChecked(format_.unitMode);

    connect(ui->buttonBox, &QDialogButtonBox::rejected, this, &FormatDialog::rejectFormat);
    connect(ui->buttonBox, &QDialogButtonBox::accepted, this, &FormatDialog::acceptFormat);

    connect(ui->sbxInteger, qOverload<int>(&QSpinBox::valueChanged), [&] { updateFormat(); });
    connect(ui->sbxDecimal, qOverload<int>(&QSpinBox::valueChanged), [&] { updateFormat(); });

    connect(ui->rbInches, &QRadioButton::toggled, [&] { updateFormat(); });
    connect(ui->rbLeading, &QRadioButton::toggled, [&] { updateFormat(); });
    connect(ui->rbMillimeters, &QRadioButton::toggled, [&] { updateFormat(); });
    connect(ui->rbTrailing, &QRadioButton::toggled, [&] { updateFormat(); });

    ui->rbLeading->setChecked(!format_.zeroMode);
    ui->rbTrailing->setChecked(format_.zeroMode);
}

FormatDialog::~FormatDialog() {
    showed_ = false;
    resetFormat();
    delete ui;
}

// Сдвиг файла так, чтобы выделенное отверстие встало в центр выделенной
// площадки (или другого элемента не из этого файла). Сдвиг -- в translate
// преобразования файла: он применяется последним, поэтому разница центров на
// сцене прибавляется к нему как есть, и поворот файла не мешает.
void FormatDialog::on_pushButton_clicked() {
    const QGraphicsItem* hole{};
    const QGraphicsItem* target{};
    int holes{}, targets{};
    for(const QGraphicsItem* item: App::grView().selectedItems()) {
        const auto* gi = dynamic_cast<const Gi::Item*>(item);
        if(item->type() == Gi::Type::Drill && gi && gi->file() == file_)
            hole = item, ++holes;
        else if(!gi || gi->file() != file_)
            target = item, ++targets;
    }
    if(holes != 1 || targets != 1) {
        QMessageBox::information(this, windowTitle(),
            tr("Select one hole of this file and one pad of another file, then press the button again."));
        return;
    }
    const QPointF delta = target->sceneBoundingRect().center() - hole->sceneBoundingRect().center();
    if(QLineF{{}, delta}.length() < 0.001) return; // 1 мкм
    Transform transform = file_->transform();
    transform.translate += delta;
    file_->setTransform(transform);
}

void FormatDialog::updateFormat() {
    tmpFormat_.integer = ui->sbxInteger->value();
    tmpFormat_.decimal = ui->sbxDecimal->value();

    tmpFormat_.unitMode = static_cast<UnitMode>(ui->rbMillimeters->isChecked());
    tmpFormat_.zeroMode = static_cast<ZeroMode>(ui->rbTrailing->isChecked());

    file_->setFormat(tmpFormat_);
    App::grView().zoomFit();
}

void FormatDialog::acceptFormat() {
    accepted = true;
    if(file_->transform().translate != transform_.translate) App::project().setChanged();
    App::grView().zoomFit();
}

void FormatDialog::rejectFormat() { deleteLater(); }

void FormatDialog::resetFormat() {
    if(accepted)
        return;
    file_->setFormat(format_);
    file_->setTransform(transform_);
    App::grView().zoomFit();
}

void FormatDialog::closeEvent(QCloseEvent* /*event*/) { deleteLater(); }

void FormatDialog::hideEvent(QHideEvent* /*event*/) { deleteLater(); }

void FormatDialog::on_pbSetAsDefault_clicked() {
    QSettings settings;
    settings.beginGroup(u"Excellon"_s);

    settings.setValue(u"rbInches"_s, tmpFormat_.unitMode == Inches);
    settings.setValue(u"rbMillimeters"_s, tmpFormat_.unitMode == Millimeters);

    settings.setValue(u"rbLeading"_s, tmpFormat_.zeroMode == LeadingZeros);
    settings.setValue(u"rbTrailing"_s, tmpFormat_.zeroMode == TrailingZeros);

    settings.setValue(u"sbxDecimal"_s, tmpFormat_.decimal);
    settings.setValue(u"sbxInteger"_s, tmpFormat_.integer);
    settings.endGroup();

    Settings::setformat(tmpFormat_);
}

} // namespace Excellon

// #include "moc_ex_formatdialog.cpp"
