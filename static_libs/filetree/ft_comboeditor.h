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
#pragma once

#include "ggcore_export.h"

#include <QComboBox>
#include <QElapsedTimer>

namespace FileTree {

// Выпадающий список в ячейке: раскрывается сам, как только вид поставит его на
// место, и живёт, пока раскрыт. Закрыли без выбора -- closed(): поле, которое
// осталось бы в ячейке, пришлось бы раскрывать ещё одним щелчком.
class GGCORE_EXPORT ComboEditor : public QComboBox {
    Q_OBJECT

public:
    explicit ComboEditor(QWidget* parent);
    void showPopup() override;

signals:
    void closed();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    // Щелчок, которым список открыт, продолжается уже над ним: отпускание
    // кнопки или вторая половина двойного щелчка выбрали бы пункт под
    // указателем либо закрыли бы список.
    QElapsedTimer opened_;
    bool pressed_{}; // кнопку нажали уже в списке
};

} // namespace FileTree
