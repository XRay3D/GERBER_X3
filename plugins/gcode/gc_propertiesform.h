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
#pragma once
#include <QWidget>

namespace Ui {
class GCodePropertiesForm;
}

namespace GCode {

class PropertiesForm : public QWidget {
    Q_OBJECT

    explicit PropertiesForm(QWidget* parent = nullptr);

public:
    static auto create(QWidget* parent = nullptr) {
        return std::unique_ptr<PropertiesForm>(new PropertiesForm{parent});
    }

    ~PropertiesForm() override;

    void updatePosDsbxs();

    // Значения прошлого сеанса -- в проект. Зовётся и при закрытии проекта:
    // следующий, новый, начинает с них, а не с чисел закрытого.
    void load();

protected:
    // Снимок значений делаем при каждом показе панели, а не только в конструкторе,
    // т.к. виджет переиспользуется (живёт в QDockWidget) между открытиями, а
    // проект за это время могли сменить.
    void showEvent(QShowEvent* event) override;
    // Изменённое после последнего "OK" откатываем к снимку: поля применяются
    // "живьём" по valueChanged (Project/маркеры).
    void hideEvent(QHideEvent* event) override;

private slots:
    void on_pbResetHome_clicked();
    void on_pbResetZero_clicked();

private:
    Ui::GCodePropertiesForm* ui;
    struct Snapshot {
        double safeZ{}, clearence{}, plunge{};
        double thickness{}, copperThickness{}, glue{};
        double spaceX{}, spaceY{};
        int stepsX{}, stepsY{};
        double homeX{}, homeY{}, zeroX{}, zeroY{};
    } snapshot_;

    Snapshot takeSnapshot() const;
    void applySnapshot(const Snapshot& s);
    // Показать значения открытого проекта, ничего в него не записывая.
    void sync();
    void save(); // запомнить принятые значения для следующих проектов
};

} // namespace GCode
