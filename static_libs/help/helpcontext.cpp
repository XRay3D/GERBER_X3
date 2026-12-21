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
#include "help.h"
#include "helpregistry.h"
#include "helpwindow.h"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPointer>
#include <QShortcut>
#include <QTimer>
#include <QToolButton>
#include <vector>

using namespace Qt::Literals;

namespace Help {

namespace {

constexpr auto TopicProperty = "helpTopic";

std::vector<Resolver>& resolvers() {
    static std::vector<Resolver> list;
    return list;
}

// Указатель «?»: перехватывает первый щелчок во всём приложении.
class PointerMode final : public QObject {
public:
    static PointerMode& instance() {
        static auto* mode = new PointerMode{qApp};
        return *mode;
    }
    bool active() const { return active_; }

    void enter() {
        if(active_) return;
        active_ = true;
        qApp->installEventFilter(this);
        QApplication::setOverrideCursor(Qt::WhatsThisCursor);
    }
    void leave() {
        if(!active_) return;
        active_ = false;
        QApplication::restoreOverrideCursor();
        // Отпускание кнопки после щелчка ещё придёт: его тоже съедаем.
        QTimer::singleShot(0, this, [this] { if(!active_) qApp->removeEventFilter(this); });
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        switch(event->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick: {
            if(!watched->isWidgetType()) return false; // то же событие придёт виджету
            if(!active_) return true;
            auto* mouse = static_cast<QMouseEvent*>(event);
            auto* widget = static_cast<QWidget*>(watched);
            if(mouse->button() != Qt::LeftButton) {
                leave();
                return true;
            }
            // Меню в строке меню открываются: справка -- о пункте меню.
            if(qobject_cast<QMenuBar*>(widget)) return false;
            const QPoint pos = mouse->globalPosition().toPoint();
            QWidget* target = QApplication::widgetAt(pos);
            if(!target) target = widget;
            const QString topic = topicAt(target, pos);
            QPointer<QWidget> window = target->window();
            leave();
            if(auto* popup = QApplication::activePopupWidget()) popup->close();
            QTimer::singleShot(0, qApp, [topic, window] { show(topic, window); });
            return true;
        }
        case QEvent::MouseButtonRelease:
            return watched->isWidgetType();
        case QEvent::KeyPress:
            if(active_ && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
                leave();
                return true;
            }
            return false;
        case QEvent::ContextMenu:
            return active_;
        default:
            return false;
        }
    }

private:
    using QObject::QObject;
    bool active_{};
};

// Класс виджета для привязок: "Profile::Form", "GraphicsView".
QString className(const QObject* object) { return QString::fromLatin1(object->metaObject()->className()); }

} // namespace

void setLanguage(const QString& language) { Registry::instance().setLanguage(language); }
void setTitle(const QString& title) { Window::title = title; }
void setStartTopic(const QString& topic) { Window::startTopic = topic; }
void addSearchPath(const QString& path) { Registry::instance().addSearchPath(path); }

void show(const QString& topic, QWidget* parent) {
    Window* window = Window::instance(parent);
    window->open(topic);
    if(window->isMinimized()) window->showNormal();
    else window->show();
    window->raise();
    window->activateWindow();
}

void setTopic(QObject* object, const QString& topic) {
    if(object) object->setProperty(TopicProperty, topic);
}

QString topic(const QObject* object) { return object ? object->property(TopicProperty).toString() : QString{}; }

void addResolver(Resolver resolver) { resolvers().push_back(std::move(resolver)); }

QString topicAt(QWidget* widget, QPoint globalPos) {
    if(!widget) return {};
    for(const Resolver& resolver: resolvers())
        if(QString t = resolver(widget, globalPos); !t.isEmpty()) return t;

    // Пункт меню и кнопка с действием -- тема самого действия.
    const QAction* action{};
    if(auto* menu = qobject_cast<QMenu*>(widget)) action = menu->actionAt(menu->mapFromGlobal(globalPos));
    else if(auto* button = qobject_cast<QToolButton*>(widget)) action = button->defaultAction();
    if(QString t = topic(action); !t.isEmpty()) return t;

    for(QWidget* w = widget; w; w = w->parentWidget())
        if(QString t = topic(w); !t.isEmpty()) return t;

    // Привязки из справки -- ближайшая вверх по родителям: у каждого виджета
    // сначала "<Класс предка>/<objectName>", потом форма целиком -- "<Класс>".
    // Поле формы без своей привязки берёт раздел формы, а не панели, в
    // которой форма лежит (у той тоже может быть привязка по имени).
    const auto& bindings = Registry::instance().bindings();
    if(bindings.isEmpty()) return {};
    auto byName = [&bindings](const QWidget* w, const QString& name) -> QString {
        if(name.isEmpty()) return {};
        for(const QWidget* a = w; a; a = a->parentWidget())
            if(auto it = bindings.find(className(a) + u'/' + name); it != bindings.end()) return *it;
        return {};
    };
    if(action)
        if(QString t = byName(widget, action->objectName()); !t.isEmpty()) return t;
    for(QWidget* w = widget; w; w = w->parentWidget()) {
        if(QString t = byName(w->parentWidget(), w->objectName()); !t.isEmpty()) return t;
        if(auto it = bindings.find(className(w)); it != bindings.end()) return *it;
    }
    return {};
}

void showFor(QWidget* widget, QPoint globalPos) { show(topicAt(widget, globalPos), widget ? widget->window() : nullptr); }

void installShortcuts(QWidget* mainWindow) {
    auto* f1 = new QShortcut{QKeySequence::HelpContents, mainWindow};
    f1->setContext(Qt::ApplicationShortcut);
    QObject::connect(f1, &QShortcut::activated, mainWindow, [mainWindow] {
        QWidget* focus = QApplication::focusWidget();
        // В самом окне справки F1 -- не «справка о справке».
        if(focus && qobject_cast<Window*>(focus->window())) return;
        if(!focus) focus = QApplication::activeWindow();
        show(topicAt(focus, focus ? focus->mapToGlobal(focus->rect().center()) : QPoint{}), focus ? focus->window() : mainWindow);
    });
    auto* shiftF1 = new QShortcut{QKeySequence::WhatsThis, mainWindow};
    shiftF1->setContext(Qt::ApplicationShortcut);
    QObject::connect(shiftF1, &QShortcut::activated, mainWindow, &enterPointerMode);
}

void enterPointerMode() { PointerMode::instance().enter(); }
bool inPointerMode() { return PointerMode::instance().active(); }

QAction* whatsThisAction(QObject* parent) {
    auto* action = new QAction{QIcon::fromTheme(u"help-whatsthis"_s, QIcon::fromTheme(u"help-contextual"_s)), QCoreApplication::translate("Help", "What's This?"), parent};
    action->setShortcut(QKeySequence::WhatsThis);
    action->setShortcutContext(Qt::WidgetShortcut); // само сочетание -- у installShortcuts
    action->setToolTip(QCoreApplication::translate("Help", "Click an element to open its help"));
    QObject::connect(action, &QAction::triggered, &enterPointerMode);
    return action;
}

} // namespace Help
