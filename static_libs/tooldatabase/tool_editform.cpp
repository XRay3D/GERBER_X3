/********************************************************************************
 * Author : Damir Bakiev *
 * Version : na *
 * Date : XXXXX XX, 2025 *
 * Website : na *
 * Copyright : Damir Bakiev 2016-2026 *
 * License : *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt *
 ********************************************************************************/
#include "tool_editform.h"
#include "ui_tooleditform.h"
#include "utils.h"

#include "tool_item.h"
#include <QDebug>
#include <QFormLayout>
#include <QSettings>

#define TR QCoreApplication::translate

ToolEditForm::ToolEditForm(QWidget* parent)
    : QWidget{parent}
    , ui{new Ui::ToolEditForm{}} {
    ui->setupUi(this);
    // clang-format AlignArrayOfStructures: Left
    updaters_ = {
        {ui->dsbxAngle,             &ToolEditForm::updateDsbxAngle            },
        {ui->dsbxDiameter,          &ToolEditForm::updateDsbxDiameter         },
        {ui->dsbxMDiam,          &ToolEditForm::updateDsbxHoleDiam         },
        {ui->dsbxFeedRate,          &ToolEditForm::updateDsbxFeedRate         },
        {ui->dsbxLenght,            &ToolEditForm::updateDsbxLenght           },
        {ui->dsbxOneTurnCut,        &ToolEditForm::updateDsbxOneTurnCut       },
        {ui->dsbxOneTurnCutPercent, &ToolEditForm::updateDsbxOneTurnCutPercent},
        {ui->dsbxPlungeRate,        &ToolEditForm::updateDsbxPlungeRate       },
        {ui->dsbxSpindleSpeed,      &ToolEditForm::updateDsbxSpindleSpeed     },
        {ui->dsbxStepover,          &ToolEditForm::updateDsbxStepover         },
        {ui->dsbxStepoverPercent,   &ToolEditForm::updateDsbxStepoverPercent  },
        {ui->dsbxDepth,             &ToolEditForm::updateDsbxPassDepth        },
        {ui->dsbxPass,              &ToolEditForm::updateDsbxPassDepth        },
        {ui->dsbxThreadPitch,       &ToolEditForm::updateDsbxPassDepth        },
    };
    for(auto [dsbx, _]: updaters_)
        connect(dsbx, &QDoubleSpinBox::valueChanged, this, &ToolEditForm::valueChanged);

    connect(ui->dsbxVc, &QDoubleSpinBox::valueChanged, this, [this](double vc) {
        tool_.setCuttingSpeed(vc);
        spindleFromVc();
        setChanged();
    });
    connect(ui->sbxNTeeth, &QSpinBox::valueChanged, this, [this](int flutes) {
        tool_.setFlutes(flutes);
        updateRates();
        setChanged();
    });

    getters_ = {
        std::pair{ui->dsbxAngle,        &Tool::angle       },
        std::pair{ui->dsbxMDiam,     &Tool::angle       },
        std::pair{ui->dsbxDepth,        &Tool::passDepth   },
        std::pair{ui->dsbxDiameter,     &Tool::diameter    },
        std::pair{ui->dsbxFeedRate,     &Tool::feedRate    },
        std::pair{ui->dsbxLenght,       &Tool::lenght      },
        std::pair{ui->dsbxOneTurnCut,   &Tool::oneTurnCut  },
        std::pair{ui->dsbxPass,         &Tool::passDepth   },
        std::pair{ui->dsbxPlungeRate,   &Tool::plungeRate  },
        std::pair{ui->dsbxSpindleSpeed, &Tool::spindleSpeed},
        std::pair{ui->dsbxStepover,     &Tool::stepover    },
        std::pair{ui->dsbxThreadPitch,  &Tool::passDepth   },
    };

    setters_ = {
        std::pair{ui->dsbxAngle,        &Tool::setAngle       },
        std::pair{ui->dsbxMDiam,     &Tool::setAngle       },
        std::pair{ui->dsbxDepth,        &Tool::setPassDepth   },
        std::pair{ui->dsbxDiameter,     &Tool::setDiameter    },
        std::pair{ui->dsbxFeedRate,     &Tool::setFeedRate    },
        std::pair{ui->dsbxLenght,       &Tool::setLenght      },
        std::pair{ui->dsbxOneTurnCut,   &Tool::setOneTurnCut  },
        std::pair{ui->dsbxPass,         &Tool::setPassDepth   },
        std::pair{ui->dsbxPlungeRate,   &Tool::setPlungeRate  },
        std::pair{ui->dsbxSpindleSpeed, &Tool::setSpindleSpeed},
        std::pair{ui->dsbxStepover,     &Tool::setStepover    },
        std::pair{ui->dsbxThreadPitch,  &Tool::setPassDepth   },
    };

    connect(ui->cbxFeedSpeeds, &QComboBox::currentIndexChanged, this, [this](int index) {
        double lastFeed = feed;
        switch(index) {
        case mmPerSec: feed = 1. / 60.; break;   // mm/sec
        case mmPerMin: feed = 1.; break;         // mm/min!!!
        case cmPerMin: feed = 1. / 10.; break;   // cm/min
        case mPerMin : feed = 1. / 1000.; break; // m/min
        default      : break;
        }

        // Запомненное для скрытых полей -- в тех же единицах, что и сами поля.
        for(DoubleSpinBox* dsbx: {ui->dsbxFeedRate, ui->dsbxPlungeRate})
            if(auto lastVal = dsbx->property("lastVal"); lastVal.isValid())
                dsbx->setProperty("lastVal", lastVal.toDouble() / lastFeed * feed);

        bool fl1 = parentWidget()->isWindowModified();
        bool fl2 = ui->pbApply->isEnabled();

        ui->dsbxFeedRate->setSuffix(u" "_s + ui->cbxFeedSpeeds->currentText());
        ui->dsbxFeedRate->setValue((ui->dsbxFeedRate->value() / lastFeed) * feed);

        ui->dsbxPlungeRate->setSuffix(u" "_s + ui->cbxFeedSpeeds->currentText());
        ui->dsbxPlungeRate->setValue((ui->dsbxPlungeRate->value() / lastFeed) * feed);

        parentWidget()->setWindowModified(fl1);
        ui->pbApply->setEnabled(fl2);
    });

    connect(ui->leName, &QLineEdit::textChanged, this, [this](const QString& arg1) { tool_.setName(arg1); setChanged(); });
    connect(ui->leName, &QLineEdit::textEdited, this, [this](const QString& arg1) { tool_.setName(arg1); setChanged(); ui->chbxAutoName->setChecked(false); });
    connect(ui->teNote, &QTextEdit::textChanged, this, [this] { tool_.setNote(ui->teNote->toPlainText()); setChanged(); });
    connect(ui->chbxAutoName, &QCheckBox::toggled, this, [this](bool checked) { tool_.setAutoName(checked); updateName(); setChanged(); });

    ui->cbxUnits->setVisible(false);
    ui->cbxToolType->addItem(QIcon::fromTheme(u"endmill"_s), TR("ToolEditForm", "End Mill", nullptr), Tool::EndMill);
    ui->cbxToolType->addItem(QIcon::fromTheme(u"drill"_s), TR("ToolEditForm", "Drill", nullptr), Tool::Drill);
    ui->cbxToolType->addItem(QIcon::fromTheme(u"engraving"_s), TR("ToolEditForm", "Engraver", nullptr), Tool::Engraver);
    ui->cbxToolType->addItem(QIcon::fromTheme(u"thread_mill"_s), TR("ToolEditForm", "Thread Mill", nullptr), Tool::ThreadMill);
    ui->cbxToolType->addItem(QIcon::fromTheme(u"laser"_s), TR("ToolEditForm", "Laser", nullptr), Tool::Laser);

    connect(ui->cbxToolType, &QComboBox::currentIndexChanged, this, &ToolEditForm::setupToolWidgets);

    ui->lblWarn->setPixmap(QIcon::fromTheme(u"window-close"_s).pixmap({16, 16}));
    ui->lblWarn->setToolTip(QApplication::translate("ToolEditForm",
        "If the offset value is more than 50%, unmilled areas are possible.\nThese errors do not appear in the visualization.",
        "При значении отступа более 50% возможны не отфрезерованные участки. Эти ошибки не отображаются в визуализации."));
    ui->lblWarn->setVisible(false);

    QSettings settings;
    ui->cbxFeedSpeeds->setCurrentIndex(settings.value(u"cbxFeedSpeeds"_s).toInt());
    // ui->cbxUnits->setCurrentIndex(settings.value(u"cbxUnits"_s).toInt());
    setVisibleToolWidgets(false);
    setChanged(false);
}

ToolEditForm::~ToolEditForm() {
    QSettings settings;
    settings.setValue(u"cbxFeedSpeeds"_s, ui->cbxFeedSpeeds->currentIndex());
    // settings.setValue(u"cbxUnits"_s, ui->cbxUnits->currentIndex());
    delete ui;
    ui = nullptr;
}

void ToolEditForm::setItem(ToolItem* item) {
    item_ = item;
    if(item == nullptr) {
        ui->leName->clear();
        ui->teNote->clear();
        setVisibleToolWidgets(false);
        setChanged(false);
        return;
    }
    if(item_->isTool()) {
        setTool(item_->tool());
        setVisibleToolWidgets(true);
    } else {
        ui->leName->setText(item_->name());
        ui->teNote->setText(item_->note());
        setVisibleToolWidgets(false);
    }
    setChanged(false);
}

void ToolEditForm::setTool(const Tool& tool) {
    // qDebug(__FUNCTION__);
    tool_ = tool;

    const std::array dsbxList{
        ui->dsbxAngle,
        ui->dsbxDepth,
        ui->dsbxFeedRate,
        ui->dsbxLenght,
        ui->dsbxMDiam,
        ui->dsbxOneTurnCut,
        ui->dsbxPass,
        ui->dsbxPlungeRate,
        ui->dsbxStepover,
        ui->dsbxThreadPitch,
    };

    for(DoubleSpinBox* dsbx: dsbxList)
        dsbx->setMaximum(std::numeric_limits<double>::max());

    // Инструмент хранит подачи в мм/мин, поля показывают единицы cbxFeedSpeeds.
    for(auto [dsbx, getter]: getters_)
        dsbx->setValue((tool.*getter)() * unitScale(dsbx));

    for(DoubleSpinBox* dsbx: dsbxList)
        dsbx->setProperty("lastVal", qFuzzyIsNull(dsbx->value()) ? QVariant{} : QVariant{dsbx->value()});

    // Угол и размер резьбы M лежат в инструменте в одном поле, так что чужое
    // значение при смене типа восстанавливать нельзя: M120 или сверло в 4°.
    (tool.type() == Tool::ThreadMill ? ui->dsbxAngle : ui->dsbxMDiam)->setProperty("lastVal", QVariant{});

    for(int i{}; i < ui->cbxToolType->count(); ++i) {
        if(ui->cbxToolType->itemData(i).value<Tool::Type>() == tool.type()) {
            if(ui->cbxToolType->currentIndex() == i)
                setupToolWidgets(tool_.type());
            ui->cbxToolType->setCurrentIndex(i);
            break;
        }
    }

    { // Обороты уже стоят: пересчитывать их по Vc при открытии незачем.
        const QSignalBlocker b1{ui->dsbxVc}, b2{ui->sbxNTeeth};
        ui->dsbxVc->setValue(tool.cuttingSpeed());
        ui->sbxNTeeth->setValue(tool.flutes());
    }

    ui->chbxAutoName->setChecked(tool.autoName());
    ui->leName->setText(tool.name());
    ui->teNote->setText(tool.note());
    updateWarn();
}

void ToolEditForm::setChanged(bool fl) {
    ui->pbApply->setEnabled(fl);
    parentWidget()->setWindowModified(fl);
}

void ToolEditForm::setVisibleToolWidgets(bool visible) {
    for(auto* w: std::initializer_list<QWidget*>{
            ui->cbxFeedSpeeds,
            ui->cbxToolType,
            ui->cbxUnits,
            ui->chbxAutoName,
            ui->grbxCuttingParameters,
            ui->grbxFeedSpeeds,
            ui->grbxGeometry,
            ui->lblToolType,
            ui->lblUnits,
        })
        w->setVisible(visible);
    setMinimumWidth(width());
}

void ToolEditForm::setupToolWidgets(int) {
    auto currType = ui->cbxToolType->currentData().value<Tool::Type>();
    tool_.setType(currType);

    // строки, которые скрываются/показываются в зависимости от типа инструмента
    const std::array trackedDsbx{
        ui->dsbxAngle,
        ui->dsbxFeedRate,
        ui->dsbxLenght,
        ui->dsbxOneTurnCut,
        ui->dsbxPass,
        ui->dsbxThreadPitch,
        ui->dsbxDepth,
        ui->dsbxPlungeRate,
        ui->dsbxStepover,
        ui->dsbxMDiam,
    };

    // перед скрытием запоминаем значения ещё видимых полей, чтобы восстановить их при возврате к этому типу
    for(auto* dsbx: trackedDsbx)
        if(dsbx->isVisible()) dsbx->setProperty("lastVal", dsbx->value());

    // скрываем все строки во всех формах — дальше покажем только нужные для currType
    for(QFormLayout* form: {ui->formGeometry, ui->formCutParam, ui->formFeedSpeeds})
        for(int row: v::iota(0, form->rowCount()))
            form->setRowVisible(row, false);

    // строки, общие для любого типа инструмента
    ui->formGeometry->setRowVisible(ui->lblUnits, true);
    ui->formGeometry->setRowVisible(ui->dsbxDiameter, true);
    ui->formFeedSpeeds->setRowVisible(ui->dsbxSpindleSpeed, true);
    // Vc и число зубьев -- у всего, что режет; у лазера резания нет.
    ui->formCutParam->setRowVisible(ui->lblVc, currType != Tool::Laser);

    // одиночное поле: виджет сам является и меткой, и полем своей строки формы
    auto show = [](QFormLayout* form, DoubleSpinBox* dsbx, double max, std::optional<double> defVal = {}) {
        dsbx->setMaximum(max);
        if(auto lastVal = dsbx->property("lastVal"); lastVal.isValid()) // восстановить последнее значение
            dsbx->setValue(lastVal.toDouble());
        else if(defVal) // значение по умолчанию
            dsbx->setValue(defVal.value());
        form->setRowVisible(dsbx, true);
    };

    // парное поле: dsbx делит строку формы с процентным дублёром через вложенный QHBoxLayout
    auto showPair = [](QFormLayout* form, QLayout* row, DoubleSpinBox* dsbx, double max) {
        dsbx->setMaximum(max);
        if(auto lastVal = dsbx->property("lastVal"); lastVal.isValid()) // восстановить последнее значение
            dsbx->setValue(lastVal.toDouble());
        form->setRowVisible(row, true);
    };

    const double diameter = ui->dsbxDiameter->value();

    switch(currType) {
    case Tool::Drill:
        show(ui->formCutParam, ui->dsbxPass, 10.);
        show(ui->formGeometry, ui->dsbxAngle, 180., 120.);
        show(ui->formGeometry, ui->dsbxLenght, 100000.);
        showPair(ui->formCutParam, ui->hlayOneTurnCut, ui->dsbxOneTurnCut, diameter);
        show(ui->formFeedSpeeds, ui->dsbxPlungeRate, 100000.);
        break;
    case Tool::EndMill:
        show(ui->formCutParam, ui->dsbxDepth, 10.);
        show(ui->formFeedSpeeds, ui->dsbxFeedRate, 100000.);
        show(ui->formGeometry, ui->dsbxLenght, 100000.);
        showPair(ui->formCutParam, ui->hlayOneTurnCut, ui->dsbxOneTurnCut, diameter);
        show(ui->formFeedSpeeds, ui->dsbxPlungeRate, 100000.);
        showPair(ui->formCutParam, ui->hlayStepover, ui->dsbxStepover, diameter);
        break;
    case Tool::ThreadMill:
        show(ui->formGeometry, ui->dsbxMDiam, 100., 0.);
        show(ui->formCutParam, ui->dsbxThreadPitch, 10.);
        show(ui->formFeedSpeeds, ui->dsbxFeedRate, 100000.);
        show(ui->formGeometry, ui->dsbxLenght, 100000.);
        showPair(ui->formCutParam, ui->hlayOneTurnCut, ui->dsbxOneTurnCut, diameter);
        show(ui->formFeedSpeeds, ui->dsbxPlungeRate, 100000.);
        showPair(ui->formCutParam, ui->hlayStepover, ui->dsbxStepover, diameter);
        break;
    case Tool::Engraver:
        show(ui->formCutParam, ui->dsbxDepth, 10.);
        show(ui->formGeometry, ui->dsbxAngle, 180., 90.);
        show(ui->formFeedSpeeds, ui->dsbxFeedRate, 100000.);
        show(ui->formGeometry, ui->dsbxLenght, 100000.);
        showPair(ui->formCutParam, ui->hlayOneTurnCut, ui->dsbxOneTurnCut, diameter);
        show(ui->formFeedSpeeds, ui->dsbxPlungeRate, 100000.);
        showPair(ui->formCutParam, ui->hlayStepover, ui->dsbxStepover, diameter);
        break;
    case Tool::Laser:
        show(ui->formFeedSpeeds, ui->dsbxFeedRate, 100000.);
        showPair(ui->formCutParam, ui->hlayStepover, ui->dsbxStepover, diameter);
        break;
    default: break;
    }

    setChanged();
    updateName();
}

void ToolEditForm::valueChanged(double val) {
    if(auto dsbx = qobject_cast<QDoubleSpinBox*>(sender()); dsbx)
        (this->*updaters_[dsbx])(val);
    updateWarn(); // WARNING возможны 'непрорезы'
    updateName();
    setChanged();
}

void ToolEditForm::updateWarn() {
    // qFuzzyCompare гасит всплеск на ровно 50% из-за погрешности double
    const double stepover = ui->dsbxStepover->value();
    const double halfDiam = ui->dsbxDiameter->value() * 0.5;
    ui->lblWarn->setVisible(stepover > halfDiam && !qFuzzyCompare(stepover, halfDiam));
}

void ToolEditForm::on_pbApply_clicked() {
    bool fl{};

    for(auto [dsbx, setter]: setters_)
        if(dsbx->isVisible() && qFuzzyIsNull(dsbx->value()))
            dsbx->flicker(), fl = true;

    if(fl)
        return;

    syncTool();

    if(item_ && tool_.isValid()) {
        item_->setName(tool_.name());
        item_->setNote(tool_.note());
        item_->tool() = tool_;
        emit itemChanged(item_);
        setChanged(false);
    }
}

void ToolEditForm::syncTool() {
    for(auto [dsbx, setter]: setters_)
        if(dsbx->isVisible())
            (tool_.*setter)(dsbx->value() / unitScale(dsbx));
    tool_.setAutoName(ui->chbxAutoName->isChecked());
    tool_.setCuttingSpeed(ui->dsbxVc->value());
    tool_.setFlutes(ui->sbxNTeeth->value());
}

double ToolEditForm::unitScale(const QDoubleSpinBox* dsbx) const {
    return dsbx == ui->dsbxFeedRate || dsbx == ui->dsbxPlungeRate ? feed : 1.0;
}

bool ToolEditForm::isChanged() const { return ui->pbApply->isEnabled(); }

void ToolEditForm::setDialog() {
    ui->pbApply->setVisible(false);
    ui->cbxToolType->setEnabled(false);
    setVisibleToolWidgets(true);
}

void ToolEditForm::updateName() {
    if(!ui->chbxAutoName->isChecked())
        return;
    ui->leName->setText([this](auto type) {
        switch(type) {
        case Tool::EndMill   : return tr("End Mill (Ø%1 mm)").arg(ui->dsbxDiameter->value());
        case Tool::Engraver  : return tr("Engrave (%2\302\260 %1 mm tip)").arg(ui->dsbxDiameter->value()).arg(ui->dsbxAngle->value());
        case Tool::Drill     : return tr("Drill (Ø%1 mm)").arg(ui->dsbxDiameter->value());
        case Tool::Laser     : return tr("Laser (Ø%1 mm)").arg(ui->dsbxDiameter->value());
        case Tool::ThreadMill: return tr("Thread (Ø%1 mm)").arg(ui->dsbxDiameter->value());
        case Tool::Group     :
        default              : return QString{};
        }
    }(ui->cbxToolType->currentData().value<Tool::Type>()));
}

void ToolEditForm::updateDsbxAngle(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setAngle(val);
}

void ToolEditForm::updateDsbxHoleDiam(double val) {
    tool_.setAngle(val);
}

void ToolEditForm::updateDsbxDiameter(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setDiameter(val);
    // Набор "0.5" проходит через 0: процентов от нуля нет, ждём продолжения.
    if(val <= 0.) return;

    // Шаг и съём -- доля диаметра, она и сохраняется. Сигналы полей молчат:
    // иначе на каждой набранной цифре процент пересчитывался бы из
    // округлённых и зажатых максимумом миллиметров ("10" идёт через "1").
    auto keepPercent = [val](DoubleSpinBox* dsbx, QDoubleSpinBox* percentDsbx, double defVal) {
        const double percent = qFuzzyIsNull(percentDsbx->value()) ? defVal : percentDsbx->value();
        const QSignalBlocker b1{dsbx}, b2{percentDsbx};
        dsbx->setMaximum(val);
        dsbx->setValue(val * percent * 0.01);
        percentDsbx->setValue(percent);
        return dsbx->value();
    };
    tool_.setStepover(keepPercent(ui->dsbxStepover, ui->dsbxStepoverPercent, 50.));
    tool_.setOneTurnCut(keepPercent(ui->dsbxOneTurnCut, ui->dsbxOneTurnCutPercent, 10.));
    spindleFromVc(); // скорость резания та же -- меньшей фрезе нужны большие обороты
    updateRates();
}

void ToolEditForm::spindleFromVc() {
    if(tool_.cuttingSpeed() <= 0. || tool_.diameter() <= 0.) return;
    const QScopedValueRollback guard{spindleFromVc_, true};
    ui->dsbxSpindleSpeed->setValue(1000. * tool_.cuttingSpeed() / (std::numbers::pi * tool_.diameter()));
}

void ToolEditForm::updateRates() {
    // Съём -- на зуб: подача fz·z·n. При одном зубе -- прежнее «съём за оборот».
    const double rate = tool_.oneTurnCut() * tool_.flutes() * tool_.spindleSpeed() * feed;
    if(ui->chbxFeedRate->isChecked())
        ui->dsbxFeedRate->setValue(rate);
    if(ui->chbxPlungeRate->isChecked())
        ui->dsbxPlungeRate->setValue(rate);
}

void ToolEditForm::updateDsbxFeedRate(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setFeedRate(val / feed);
}

void ToolEditForm::updateDsbxOneTurnCut(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setOneTurnCut(val);
    ui->dsbxOneTurnCutPercent->setValue(tool_.diameter() > 0. ? val / (tool_.diameter() * 0.01) : 0.);
    updateRates();
}

void ToolEditForm::updateDsbxPassDepth(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setPassDepth(val);
}

void ToolEditForm::updateDsbxPlungeRate(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setPlungeRate(val / feed);
}

void ToolEditForm::updateDsbxSpindleSpeed(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setSpindleSpeed(val); /*rpm*/
    // Обороты сменили руками -- Vc вслед за ними, иначе смена диаметра
    // вернула бы прежние обороты.
    if(!spindleFromVc_ && tool_.cuttingSpeed() > 0. && tool_.diameter() > 0.) {
        const QSignalBlocker blocker{ui->dsbxVc};
        ui->dsbxVc->setValue(std::numbers::pi * tool_.diameter() * val / 1000.);
        tool_.setCuttingSpeed(ui->dsbxVc->value());
    }
    updateRates();
}

void ToolEditForm::updateDsbxStepover(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setStepover(val);
    ui->dsbxStepoverPercent->setValue(tool_.diameter() > 0. ? val / (tool_.diameter() * 0.01) : 0.);
}

void ToolEditForm::updateDsbxLenght(double val) {
    // qDebug() << __FUNCTION__ << val;
    tool_.setLenght(val);
}

void ToolEditForm::updateDsbxOneTurnCutPercent(double val) {
    // qDebug() << __FUNCTION__ << val;
    ui->dsbxOneTurnCut->setValue(val * (tool_.diameter() * 0.01));
}

void ToolEditForm::updateDsbxStepoverPercent(double val) {
    // qDebug() << __FUNCTION__ << val;
    ui->dsbxStepover->setValue(val * (tool_.diameter() * 0.01));
}

#include "moc_tool_editform.cpp"
