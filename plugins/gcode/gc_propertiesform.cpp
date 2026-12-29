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
#include "gc_propertiesform.h"
#include "ui_gcodepropertiesform.h"

#include "gc_file.h"
#include "gi_point.h"
#include "project.h"
#include "settings.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>

namespace GCode {

// Безопасная высота/зазор/глубина подвода влияют на уже сгенерированный текст
// G-кода существующих файлов (File::lines_) — пересобираем его сразу же, а не
// ждём следующего явного "Save Toolpath", иначе экспортированный/показанный
// текст останется устаревшим.

PropertiesForm::PropertiesForm(QWidget* parent)
    : QWidget{parent}
    , ui(new Ui::GCodePropertiesForm) {
    ui->setupUi(this);

    connect(ui->dsbxClearence, &QDoubleSpinBox::valueChanged, [this](double value) {
        if(value > ui->dsbxSafeZ->value())
            ui->dsbxSafeZ->setValue(value);
        if(value < ui->dsbxPlunge->value())
            ui->dsbxPlunge->setValue(value);
    });

    connect(ui->dsbxPlunge, &QDoubleSpinBox::valueChanged, [this](double value) {
        if(value > ui->dsbxSafeZ->value())
            ui->dsbxSafeZ->setValue(value);
        if(value > ui->dsbxClearence->value())
            ui->dsbxClearence->setValue(value);
    });

    connect(ui->dsbxHomeX, &QDoubleSpinBox::valueChanged, App::homePtr(), &Gi::Marker::setPosX);
    connect(ui->dsbxHomeY, &QDoubleSpinBox::valueChanged, App::homePtr(), &Gi::Marker::setPosY);
    connect(ui->dsbxZeroX, &QDoubleSpinBox::valueChanged, App::zeroPtr(), &Gi::Marker::setPosX);
    connect(ui->dsbxZeroY, &QDoubleSpinBox::valueChanged, App::zeroPtr(), &Gi::Marker::setPosY);

    connect(ui->dsbxGlue, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setGlue);
    connect(ui->dsbxSpaceX, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setSpaceX);
    connect(ui->dsbxSpaceY, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setSpaceY);
    connect(ui->sbxStepsX, &QSpinBox::valueChanged, App::projectPtr(), &Project::setStepsX);
    connect(ui->sbxStepsY, &QSpinBox::valueChanged, App::projectPtr(), &Project::setStepsY);

    connect(ui->dsbxClearence, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setClearence);
    connect(ui->dsbxPlunge, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setPlunge);
    connect(ui->dsbxSafeZ, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setSafeZ);
    connect(ui->dsbxThickness, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setBoardThickness);

    // connect(ui->dsbxClearence, &QDoubleSpinBox::valueChanged, this, regenerateGCodeFiles);
    // connect(ui->dsbxPlunge, &QDoubleSpinBox::valueChanged, this, regenerateGCodeFiles);
    // connect(ui->dsbxSafeZ, &QDoubleSpinBox::valueChanged, this, regenerateGCodeFiles);

    connect(ui->dsbxCopperThickness, &QDoubleSpinBox::valueChanged, App::projectPtr(), &Project::setCopperThickness);

    connect(ui->dsbxSafeZ, &QDoubleSpinBox::valueChanged, [this](double value) {
        if(value < ui->dsbxClearence->value())
            ui->dsbxClearence->setValue(value);
        if(value < ui->dsbxPlunge->value())
            ui->dsbxPlunge->setValue(value);
    });

    // Проект сообщает об изменении под своим мьютексом: список файлов у него
    // можно спрашивать только потом.
    stockTimer_.setSingleShot(true);
    connect(&stockTimer_, &QTimer::timeout, this, &PropertiesForm::updateStockRows);
    connect(App::projectPtr(), &Project::changed, this, [this] {
        if(isVisible()) stockTimer_.start(0);
    });

    load();

    connect(ui->pbOk, &QPushButton::clicked, [this, parent] {
        if(ui->dsbxThickness->value() > 0.0
            && ui->dsbxCopperThickness->value() > 0.0
            && ui->dsbxClearence->value() > 0.0
            && ui->dsbxSafeZ->value() > 0.0) {
            regenerateGCodeFiles(); // только принятые значения: с нулями УП не пересобираем
            save();
            snapshot_ = takeSnapshot(); // подтверждено — hideEvent'у больше нечего откатывать
            // Панель в доке остаётся на месте: закрой она себя сама, в доке
            // осталось бы пустое место.
            if(parent) parent->close();
            return;
        }
        if(ui->dsbxCopperThickness->value() == 0.0) ui->dsbxCopperThickness->flicker();
        if(ui->dsbxThickness->value() == 0.0) ui->dsbxThickness->flicker();
        if(ui->dsbxClearence->value() == 0.0) ui->dsbxClearence->flicker();
    });

    ui->pbOk->setIcon(QIcon::fromTheme(u"dialog-ok-apply"_s));

    for(auto* button: findChildren<QPushButton*>())
        button->setIconSize({16, 16});

    App::setGCodePropertiesForm(this);
}

PropertiesForm::~PropertiesForm() {
    App::setGCodePropertiesForm(nullptr);
    delete ui;
}

void PropertiesForm::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    if(event->spontaneous()) return; // окно развернули из панели задач
    sync();
    snapshot_ = takeSnapshot();
    stockFiles_.clear(); // файл задания могли поменять, пока панель была закрыта
    updateStockRows();
}

void PropertiesForm::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    if(event->spontaneous()) return;
    applySnapshot(snapshot_);
}

PropertiesForm::Snapshot PropertiesForm::takeSnapshot() const {
    return {
        .safeZ = ui->dsbxSafeZ->value(),
        .clearence = ui->dsbxClearence->value(),
        .plunge = ui->dsbxPlunge->value(),
        .thickness = ui->dsbxThickness->value(),
        .copperThickness = ui->dsbxCopperThickness->value(),
        .glue = ui->dsbxGlue->value(),
        .spaceX = ui->dsbxSpaceX->value(),
        .spaceY = ui->dsbxSpaceY->value(),
        .stepsX = ui->sbxStepsX->value(),
        .stepsY = ui->sbxStepsY->value(),
        .homeX = ui->dsbxHomeX->value(),
        .homeY = ui->dsbxHomeY->value(),
        .zeroX = ui->dsbxZeroX->value(),
        .zeroY = ui->dsbxZeroY->value(),
    };
}

void PropertiesForm::applySnapshot(const Snapshot& s) {
    // Порядок важен: safeZ/clearence/plunge подтягивают друг друга через свои
    // valueChanged-обработчики, поэтому восстанавливаем их последними в этой тройке
    // друг за другом, чтобы финальным значением осталось именно значение снимка.
    ui->dsbxThickness->setValue(s.thickness);
    ui->dsbxCopperThickness->setValue(s.copperThickness);
    ui->dsbxGlue->setValue(s.glue);
    ui->dsbxSpaceX->setValue(s.spaceX);
    ui->dsbxSpaceY->setValue(s.spaceY);
    ui->sbxStepsX->setValue(s.stepsX);
    ui->sbxStepsY->setValue(s.stepsY);
    ui->dsbxHomeX->setValue(s.homeX);
    ui->dsbxHomeY->setValue(s.homeY);
    ui->dsbxZeroX->setValue(s.zeroX);
    ui->dsbxZeroY->setValue(s.zeroY);
    ui->dsbxSafeZ->setValue(s.safeZ);
    ui->dsbxClearence->setValue(s.clearence);
    ui->dsbxPlunge->setValue(s.plunge);
}

// Поле меняется вслед за проектом: без сигналов, иначе округлённое полем число
// ушло бы обратно, а связанные высоты принялись бы подтягивать друг друга.
static void setSilently(auto* sbx, auto value) {
    const QSignalBlocker blocker{sbx};
    sbx->setValue(value);
}

void PropertiesForm::updatePosDsbxs() {
    const QPointF home{App::home().pos()}, zero{App::zero().pos()};
    setSilently(ui->dsbxHomeX, home.x());
    setSilently(ui->dsbxHomeY, home.y());
    setSilently(ui->dsbxZeroX, zero.x());
    setSilently(ui->dsbxZeroY, zero.y());
    // Метки сдвинули на сцене, а не здесь: закрытие панели их не возвращает.
    snapshot_.homeX = ui->dsbxHomeX->value();
    snapshot_.homeY = ui->dsbxHomeY->value();
    snapshot_.zeroX = ui->dsbxZeroX->value();
    snapshot_.zeroY = ui->dsbxZeroY->value();
}

void PropertiesForm::sync() {
    if(!App::projectPtr()) return;
    const Project& project = App::project();
    setSilently(ui->dsbxSpaceX, project.spaceX());
    setSilently(ui->dsbxSpaceY, project.spaceY());
    setSilently(ui->sbxStepsX, int(project.stepsX()));
    setSilently(ui->sbxStepsY, int(project.stepsY()));
    setSilently(ui->dsbxSafeZ, project.safeZ());
    setSilently(ui->dsbxClearence, project.clearence());
    setSilently(ui->dsbxPlunge, project.plunge());
    setSilently(ui->dsbxThickness, project.boardThickness());
    setSilently(ui->dsbxCopperThickness, project.copperThickness());
    setSilently(ui->dsbxGlue, project.glue());
    if(App::homePtr() && App::zeroPtr()) updatePosDsbxs();
}

void PropertiesForm::updateStockRows() {
    if(!App::projectPtr()) return;
    const auto files = App::project().files();
    auto ids = files | v::transform(&AbstractFile::id) | r::to<std::vector>();
    if(ids == stockFiles_ && !ids.empty()) return showStockRows(); // поменялось не это
    stockFiles_ = std::move(ids);

    auto* form = static_cast<QFormLayout*>(ui->groupBox_4->layout());
    for(const StockRow& row: stockRows_) form->removeRow(row.widget);
    stockRows_.clear();

    for(const AbstractFile* file: files) {
        auto stock = file->stock();
        // То, что в поле не войдёт, не толщина: сборка или модель на боку.
        if(stock.board < 0.001 || stock.board > ui->dsbxThickness->maximum()) stock.board = 0;
        if(stock.copper < 0.001 || stock.copper > ui->dsbxCopperThickness->maximum()) stock.copper = 0;
        if(!stock.board && !stock.copper) continue;
        if(r::any_of(stockRows_, [&stock](const StockRow& row) {
               return row.stock.board == stock.board && row.stock.copper == stock.copper;
           })) continue; // слои одной платы

        QStringList parts;
        if(stock.board) parts << tr("%1 mm").arg(stock.board, 0, 'f', 3);
        if(stock.copper) parts << tr("copper %1 mm").arg(stock.copper, 0, 'f', 3);

        auto* widget = new QWidget{ui->groupBox_4};
        auto* layout = new QHBoxLayout{widget};
        layout->setContentsMargins({});
        auto* label = new QLabel{widget};
        label->setTextFormat(Qt::PlainText);
        label->setText(parts.join(u", "_s) + u'\n' + label->fontMetrics().elidedText(stock.source, Qt::ElideMiddle, 180));
        label->setToolTip(tr("Thickness according to the file %1").arg(stock.source));
        auto* button = new QPushButton{tr("Take"), widget};
        button->setToolTip(tr("Put this thickness into the fields above"));
        layout->addWidget(label, 1);
        layout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, stock] {
            if(stock.board) ui->dsbxThickness->setValue(stock.board);
            if(stock.copper) ui->dsbxCopperThickness->setValue(stock.copper);
        });
        form->addRow(widget);
        stockRows_.emplace_back(std::move(stock), widget);
    }
    showStockRows();
}

void PropertiesForm::showStockRows() {
    auto same = [](double value, const QDoubleSpinBox* field) { return !value || std::abs(value - field->value()) < 6e-4; };
    auto* form = static_cast<QFormLayout*>(ui->groupBox_4->layout());
    for(const auto& [stock, widget]: stockRows_)
        form->setRowVisible(widget, !same(stock.board, ui->dsbxThickness) || !same(stock.copper, ui->dsbxCopperThickness));
}

void PropertiesForm::load() {
    MySettings settings;
    settings.beginGroup(u"PropertiesForm"_s);
    {
        const std::array sbxs{ui->dsbxSafeZ, ui->dsbxClearence, ui->dsbxPlunge,
            ui->dsbxThickness, ui->dsbxCopperThickness, ui->dsbxGlue};
        for(auto* sbx: sbxs) sbx->blockSignals(true);
        settings.getValue(ui->dsbxSafeZ, 20);
        settings.getValue(ui->dsbxClearence, 10);
        settings.getValue(ui->dsbxPlunge, 2);
        settings.getValue(ui->dsbxThickness, 1);
        settings.getValue(ui->dsbxCopperThickness, 0.03);
        settings.getValue(ui->dsbxGlue, 0.05);
        for(auto* sbx: sbxs) sbx->blockSignals(false);
    }
    settings.endGroup();

    Project& project = App::project();
    project.setSafeZ(ui->dsbxSafeZ->value());
    project.setClearence(ui->dsbxClearence->value());
    project.setPlunge(ui->dsbxPlunge->value());
    project.setBoardThickness(ui->dsbxThickness->value());
    project.setCopperThickness(ui->dsbxCopperThickness->value());
    project.setGlue(ui->dsbxGlue->value());

    sync();
    snapshot_ = takeSnapshot();
}

void PropertiesForm::save() {
    MySettings settings;
    settings.beginGroup(u"PropertiesForm"_s);
    settings.setValue(ui->dsbxSafeZ);
    settings.setValue(ui->dsbxClearence);
    settings.setValue(ui->dsbxPlunge);
    settings.setValue(ui->dsbxThickness);
    settings.setValue(ui->dsbxCopperThickness);
    settings.setValue(ui->dsbxGlue);
    settings.endGroup();
}

void PropertiesForm::on_pbResetHome_clicked() {
    ui->dsbxHomeX->setValue(0);
    ui->dsbxHomeY->setValue(0);
}

void PropertiesForm::on_pbResetZero_clicked() {
    ui->dsbxZeroX->setValue(0);
    ui->dsbxZeroY->setValue(0);
}

} // namespace GCode

#include "moc_gc_propertiesform.cpp"
