/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  1.0.0                                                           *
 * Date      :  December 29, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 ********************************************************************************/
#include "ft_comboeditor.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QMouseEvent>

namespace FileTree {

ComboEditor::ComboEditor(QWidget* parent)
    : QComboBox{parent} {
    // Отложенно -- чтобы вид успел поставить редактор.
    QMetaObject::invokeMethod(this, &ComboEditor::showPopup, Qt::QueuedConnection);
}

void ComboEditor::showPopup() {
    opened_.start();
    pressed_ = false;
    QComboBox::showPopup();
    // Щелчок мимо списка приходит его окну, по пункту -- области просмотра.
    for(QObject* target: {static_cast<QObject*>(view()->window()), static_cast<QObject*>(view()->viewport())}) {
        target->removeEventFilter(this);
        target->installEventFilter(this);
    }
}

bool ComboEditor::eventFilter(QObject* watched, QEvent* event) {
    switch(event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonDblClick: {
        const QPoint pos = mapFromGlobal(static_cast<QMouseEvent*>(event)->globalPosition().toPoint());
        if(!pressed_ && rect().contains(pos) && opened_.elapsed() < QApplication::doubleClickInterval()) return true;
        pressed_ = true;
        break;
    }
    case QEvent::MouseButtonRelease:
        if(!pressed_) return true;
        break;
    case QEvent::Hide:
        // Выбор приходит следом за закрытием, поэтому отложенно; редактор,
        // отдавший выбор, к тому времени уже убран.
        if(watched == view()->window())
            QMetaObject::invokeMethod(this, [this] { if(isVisible()) emit closed(); }, Qt::QueuedConnection);
        break;
    default: break;
    }
    return QComboBox::eventFilter(watched, event);
}

} // namespace FileTree

#include "moc_ft_comboeditor.cpp"
