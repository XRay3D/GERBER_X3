/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 21, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#pragma once

#include "ggcore_export.h"

#include "doublespinbox.h"

#include "tool.h"
#include <QWidget>
#include <array>
#include <flat_map>

namespace Ui {
class ToolEditForm;
}

class ToolItem;

class GGCORE_EXPORT ToolEditForm : public QWidget {
    Q_OBJECT
    friend class ToolEditDialog;

public:
    explicit ToolEditForm(QWidget* parent = nullptr);
    ~ToolEditForm();

    void setItem(ToolItem* item);
    void setTool(const Tool& tool);
    void setDialog();
    // В форме есть правки, ещё не применённые кнопкой Apply.
    bool isChanged() const;
    enum Feeds {
        mmPerSec,
        mmPerMin,
        cmPerMin,
        mPerMin
    };

public slots:
    void on_pbApply_clicked();

signals:
    void itemChanged(ToolItem* item);

private:
    Ui::ToolEditForm* ui;

    void valueChanged(double value);

    ToolItem* item_{nullptr};
    Tool tool_;
    double feed{1.0};

    void updateName();
    void updateWarn();
    void updateRates(); // подачи по съёму на зуб, если они с ним связаны
    // Обороты по скорости резания и диаметру, если Vc задана.
    void spindleFromVc();
    bool spindleFromVc_{}; // обороты ставит spindleFromVc, а не пользователь
    bool loading_{}; // значения ставит setTool: запоминать их за видом незачем
    void setChanged(bool fl = true);
    void setVisibleToolWidgets(bool visible);
    void setupToolWidgets(int type);
    // Значения видимых полей -> tool_ (подачи из единиц поля в мм/мин).
    void syncTool();
    double unitScale(const QDoubleSpinBox* dsbx) const;
    using Key = decltype(&Tool::angle);

    void updateDsbxAngle(double val);
    void updateDsbxHoleDiam(double val);
    void updateDsbxDiameter(double val);
    void updateDsbxFeedRate(double val);
    void updateDsbxOneTurnCut(double val);
    void updateDsbxPassDepth(double val);
    void updateDsbxPlungeRate(double val);
    void updateDsbxSpindleSpeed(double val);
    void updateDsbxStepover(double val);
    void updateDsbxLenght(double val);
    void updateDsbxMajorDiam(double val);
    void keepMajorDiameter();
    void updateDsbxSpotHeight(double val);
    // Круглое пятно держится круглым: высота идёт за шириной.
    void followSpotWidth(double oldWidth, double width);
    // От чего считается шаг в сторону: диаметр, а у лазера -- меньшая сторона
    // пятна, чтобы строки перекрывались при любом его повороте.
    double cutWidth() const;
    void keepStepoverPercent(); // ширина сменилась: процент тот же, мм -- по нему
    // Годится ли значение видимого поля для кнопки Apply.
    bool isAcceptable(const DoubleSpinBox* dsbx) const;
    void updateDsbxOneTurnCutPercent(double val);
    void updateDsbxStepoverPercent(double val);

    std::flat_map<QDoubleSpinBox*, decltype(&ToolEditForm::updateDsbxAngle)> updaters_;
    std::array<std::pair<DoubleSpinBox*, decltype(&Tool::angle)>, 15> getters_;
    std::array<std::pair<DoubleSpinBox*, decltype(&Tool::setAngle)>, 15> setters_;
};
