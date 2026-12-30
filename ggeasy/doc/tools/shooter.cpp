// LD_PRELOAD-библиотека: снимает окна, панели и диалоги GGEasy для справки
// модулей (doc/ru/images). Запускается из make-screenshots.sh; код программы
// не меняется. Шаги идут по таймеру; шаг, вернувший false, повторяется на
// следующем тике (ждёт загрузки файлов, расчёта УП, появления окна), но не
// дольше своего предела -- тогда снимок пропускается с пометкой в выводе.
// В конце процесс завершается без сохранения.
//
// Окружение:
//   SHOT_OUT   -- каталог снимков;
//   SHOT_PHASE -- board (плата Gerber со сверловкой Excellon, файлы переданы
//                 программе в командной строке), x3 (Gerber X3 с атрибутами
//                 %TO: компоненты, цепи), lines (чертёж lines.dxf с открытыми
//                 линиями) или dxf (плоский чертёж и чертёж с 3D-сетью);
//   SHOT_DATA  -- каталог файлов платы: их правка вызывает окно перезагрузки;
//   SHOT_ONLY  -- снимать только эти имена (через запятую), для отладки.
#include "abstract_file.h"
#include "codeeditor.h"
#include "gi.h"
#include "graphicsview.h"
#include "helpwindow.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QGraphicsSceneContextMenuEvent>
#include <QGroupBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QSpinBox>
#include <QStyleHints>
#include <QTabWidget>
#include <QTableView>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QTreeView>
#include <QTreeWidget>
#include <cstdio>
#include <functional>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

constexpr int MaxTries = 60; // тиков на шаг: 60 * 500 мс = 30 с

// Язык снимков (SHOT_LANG): подписи, по которым ищутся кнопки и строки дерева,
// и имена УП, которые вписывает сценарий.
QString tr(const QString& ru, const QString& en) {
    static const bool english = qEnvironmentVariable("SHOT_LANG") == u"en"_s;
    return english ? en : ru;
}

void log(const QString& text) { fprintf(stderr, "SHOT %s\n", qPrintable(text)); }

QMainWindow* mw() {
    for(auto w: QApplication::topLevelWidgets())
        if(w->objectName() == u"MainWindow"_s) return static_cast<QMainWindow*>(w);
    return nullptr;
}
// Видимое окно верхнего уровня класса cls (с пространством имён) или с таким objectName.
QWidget* topLevel(const char* cls) {
    for(auto w: QApplication::topLevelWidgets())
        if(w->isVisible() && (w->inherits(cls) || w->objectName() == QLatin1StringView{cls})) return w;
    return nullptr;
}
// Окно верхнего уровня с дочерним виджетом name (у классов без Q_OBJECT).
// Окно с видимым виджетом name. Диалог может быть дочерним окном (родитель --
// дерево главного окна), поэтому по самому виджету, а не по окнам верхнего уровня.
QWidget* windowWith(const QString& name) {
    for(auto w: QApplication::allWidgets())
        if(w->objectName() == name && w->isVisible()) return w->window();
    return nullptr;
}
QMainWindow* helpWindow() {
    for(auto w: QApplication::allWidgets())
        if(w->objectName() == u"HelpWindow"_s) return static_cast<QMainWindow*>(w);
    return nullptr;
}
GraphicsView* view() { return mw()->findChild<GraphicsView*>(u"grView"_s); }
QTreeView* tree() { return mw()->findChild<QTreeView*>(u"treeView"_s); }
QDockWidget* treeDock() { return mw()->findChild<QDockWidget*>(u"treeDockWidget"_s); }
QDockWidget* dock() { return mw()->findChild<QDockWidget*>(u"dwCreatePath"_s); }
QWidget* dockForm() { return dock()->widget(); }
QWidget* modal() { return QApplication::activeModalWidget(); }

// Снимать ли name: SHOT_ONLY пуст или его называет.
bool wanted(const QString& name) {
    static const QStringList only = qEnvironmentVariable("SHOT_ONLY").split(u',', Qt::SkipEmptyParts);
    return only.isEmpty() || only.contains(name);
}

// Снимок виджета. overlays -- окна поверх него (меню, диалоги): дорисовываются,
// и снимок обрезается до них с полем справа и снизу; crop -- явная область.
void save(const QString& name, QWidget* base, const QList<QWidget*>& overlays = {}, QRect crop = {}) {
    if(!wanted(name)) return;
    if(!base) return log(u"no widget for "_s + name);
    QPixmap pix = base->grab();
    const qreal dpr = pix.devicePixelRatio();
    QPainter p{&pix};
    const QPoint origin = base->mapToGlobal(QPoint{});
    for(auto w: overlays) {
        if(!w) continue;
        const QRect r{w->mapToGlobal(QPoint{}) - origin, w->size()};
        p.drawPixmap(r.topLeft(), w->grab());
        // Без заданной обрезки -- от угла основы до окна; с ней -- обрезка плюс окно.
        crop = crop.isNull() ? QRect{QPoint{}, r.bottomRight() + QPoint{60, 30}} : crop.united(r.adjusted(0, 0, 60, 30));
    }
    p.end();
    if(!crop.isNull()) {
        const QRect physical{crop.topLeft() * dpr, crop.size() * dpr};
        pix = pix.copy(physical.intersected(QRect{QPoint{}, pix.size()}));
        pix.setDevicePixelRatio(dpr);
    }
    pix.save(qEnvironmentVariable("SHOT_OUT") + u'/' + name + u".png"_s);
    log(u"%1 %2x%3"_s.arg(name).arg(pix.width()).arg(pix.height()));
}
// Снимок модального окна и его закрытие.
bool shotModal(const QString& name) {
    auto w = modal();
    if(!w) return false;
    save(name, w);
    if(auto d = qobject_cast<QDialog*>(w)) d->reject();
    return true;
}
void reject() {
    if(auto d = qobject_cast<QDialog*>(modal())) d->reject();
}

QString plain(QString text) { return text.remove(u'&'); }
QAction* action(const QString& text) {
    // Действия плагинов названы по их метаданным -- имя можно дать
    // по-английски, как в CMakeLists.txt плагина.
    const QString translated = QCoreApplication::translate("PluginData", text.toUtf8().constData());
    for(auto a: mw()->findChildren<QAction*>())
        if(const QString t = plain(a->text()); t == text || t == translated) return a;
    log(u"no action "_s + text);
    return nullptr;
}
void trigger(QAction* a) {
    if(a) QMetaObject::invokeMethod(a, &QAction::trigger, Qt::QueuedConnection);
}
void trigger(const QString& text) { trigger(action(text)); }
void click(QAbstractButton* b) {
    if(b) QMetaObject::invokeMethod(b, &QAbstractButton::click, Qt::QueuedConnection);
}
template <class T = QWidget>
T* child(QObject* parent, const QString& name) {
    auto w = parent ? parent->findChild<T*>(name) : nullptr;
    if(!w) log(u"no child "_s + name);
    return w;
}

QMenu* popupTop(const QString& title) {
    auto bar = mw()->menuBar();
    for(auto a: bar->actions())
        if(plain(a->text()) == title) {
            bar->setActiveAction(a);
            return a->menu();
        }
    log(u"no menu "_s + title);
    return nullptr;
}
void closeMenus() {
    while(auto m = QApplication::activePopupWidget()) m->close();
    mw()->menuBar()->setActiveAction(nullptr);
}
QMenu* openMenu() { return qobject_cast<QMenu*>(QApplication::activePopupWidget()); }
// Пункт открытого контекстного меню (по началу текста, любой из вариантов --
// переведённый или нет): выбрать, меню закрыть.
bool menuPick(const QStringList& starts) {
    auto m = openMenu();
    if(!m) return false;
    for(auto a: m->actions())
        for(const QString& start: starts)
            if(plain(a->text()).startsWith(start)) {
                // Как с клавиатуры: меню живёт на стеке своего exec(), и действие
                // должно сработать, пока оно не закрыто и не удалено.
                m->setActiveAction(a);
                QCoreApplication::postEvent(m, new QKeyEvent{QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier});
                return true;
            }
    QStringList items;
    for(auto a: m->actions()) items << plain(a->text());
    log(u"no menu item %1 in [%2]"_s.arg(starts.join(u" / "_s), items.join(u", "_s)));
    m->close();
    return true;
}

// Строка дерева файлов, текст которой содержит part.
QModelIndex row(const QString& part, const QModelIndex& parent = {}) {
    auto model = tree()->model();
    for(int r = 0; r < model->rowCount(parent); ++r) {
        const QModelIndex i = model->index(r, 0, parent);
        if(i.data().toString().contains(part)) return i;
        if(auto c = row(part, i); c.isValid()) return c;
    }
    return {};
}
// Контекстное меню строки -- через очередь: меню модальное (exec), шаг его не ждёт.
void contextMenu(const QModelIndex& index) {
    if(!index.isValid()) return log(u"no row for menu"_s);
    tree()->setCurrentIndex(index);
    const QPoint pos = tree()->visualRect(index).center();
    QCoreApplication::postEvent(tree()->viewport(),
        new QContextMenuEvent{QContextMenuEvent::Mouse, pos, tree()->viewport()->mapToGlobal(pos)});
}
// Видны только файлы, в имени которых есть part (пусто -- все).
void showOnly(const QString& part) {
    auto model = tree()->model();
    std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& p) {
        for(int r = 0; r < model->rowCount(p); ++r) {
            const QModelIndex i = model->index(r, 0, p);
            if(p.isValid() && (model->flags(i) & Qt::ItemIsUserCheckable))
                model->setData(i, part.isEmpty() || i.data().toString().contains(part) ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
            walk(i);
        }
    };
    walk({});
}
// Вид слоя Gerber (столбец «Тип»): 0 -- обычный, 1 -- пути апертур, 2 -- компоненты.
void setItemsType(const QString& part, int type) {
    const QModelIndex i = row(part);
    tree()->model()->setData(i.siblingAtColumn(2), type, Qt::EditRole);
}

// Предметы сцены файлов, в имени которых есть part.
QList<Gi::Item*> fileItems(const QString& part) {
    QList<Gi::Item*> items;
    for(auto* i: view()->scene()->items())
        if(auto* gi = dynamic_cast<Gi::Item*>(i); gi && gi->file() && gi->file()->shortName().contains(part))
            items += gi;
    return items;
}
void select(const QString& part) {
    view()->scene()->clearSelection();
    for(auto* gi: fileItems(part)) gi->setSelected(true);
}
QRectF bounds(const QString& part) {
    QRectF r;
    for(auto* gi: fileItems(part)) r |= gi->sceneBoundingRect();
    return r;
}
void fit(QRectF r, qreal margin = 0.05) {
    const qreal m = std::max(r.width(), r.height()) * margin;
    view()->updateSceneRectToContents(); // фигура, нарисованная только что, -- ещё за краем
    view()->fitInView(r.adjusted(-m, -m, m, m), false); // без своих полей вида (по 20 %)
}
// Плата целиком: «Вписать» программы захватывает ещё и рамку раскладки.
QRectF board() {
    const QRectF r = bounds(u"OUTLINES"_s);
    return r.isEmpty() ? bounds(u"Edge_Cuts"_s) : r;
}
void fitBoard() { fit(board()); }
// Снимок поля с вписыванием прямо перед ним: вид меняет размер, когда
// открываются и закрываются панели, и вписанное шагом раньше уезжает. Обрезан
// по вписанной области -- без пустого поля по длинной стороне вида.
void saveFit(const QString& name, QRectF r, qreal margin = 0.05) {
    fit(r, margin);
    QApplication::processEvents();
    fit(r, margin);
    QApplication::processEvents();
    const qreal m = std::max(r.width(), r.height()) * margin;
    auto vp = view()->viewport();
    QRect crop = view()->viewportTransform().mapRect(r.adjusted(-m, -m, m, m)).toAlignedRect();
    crop.translate(vp->mapTo(view(), QPoint{}));
    save(name, view(), {}, crop & view()->rect());
}
// Выбор файла в списке формы (сверловка, резьба).
void pickFile(const QString& part) {
    if(auto c = child<QComboBox>(dockForm(), u"cbxFile"_s))
        for(int i = 0; i < c->count(); ++i)
            if(c->itemText(i).contains(part)) c->setCurrentIndex(i);
}

// Мышь на поле в координатах сцены -- как пользователь.
void mouse(QEvent::Type type, QPointF scene, Qt::MouseButton button = Qt::LeftButton) {
    auto vp = view()->viewport();
    const QPointF pos = view()->mapFromScene(scene);
    QMouseEvent e{type, pos, vp->mapToGlobal(pos), button,
        type == QEvent::MouseButtonRelease || type == QEvent::MouseMove ? Qt::NoButton : button, Qt::NoModifier};
    QApplication::sendEvent(vp, &e);
}
void clickAt(QPointF scene, Qt::MouseButton button = Qt::LeftButton) {
    mouse(QEvent::MouseMove, scene);
    mouse(QEvent::MouseButtonPress, scene, button);
    mouse(QEvent::MouseButtonRelease, scene, button);
}
void moveTo(QPointF scene) { mouse(QEvent::MouseMove, scene); }
// Контекстное меню предмета на поле.
void sceneMenu(QPointF scene) {
    const QPoint pos = view()->mapFromScene(scene).toPoint();
    QCoreApplication::postEvent(view()->viewport(),
        new QContextMenuEvent{QContextMenuEvent::Mouse, pos, view()->viewport()->mapToGlobal(pos)});
}

// Область главного окна от его левого верхнего угла до нижней правой точки w.
QRect upTo(QWidget* w) {
    const QPoint br = w->mapTo(mw(), w->rect().bottomRight());
    return QRect{QPoint{}, QPoint{mw()->width() - 1, br.y() + 4}};
}

struct Step {
    std::function<bool()> run;
    int maxTries = MaxTries;
};
std::vector<Step> steps;
size_t stepIndex{};
int tries{};
int msgCount{};

template <class F>
Step once(F f) { return {[f] { f(); return true; }}; }
Step pause(int ticks) {
    return {[ticks, n = 0]() mutable { return ++n >= ticks; }};
}
// Окно, которое может и не появиться (быстрая загрузка): ждём недолго.
template <class F>
Step maybe(int ticks, F f) { return {f, ticks}; }

void runSteps() {
    auto timer = new QTimer{qApp};
    timer->setInterval(500);
    QObject::connect(timer, &QTimer::timeout, [] {
        // Неожиданное сообщение: снимок для разбора и закрытие.
        if(auto box = qobject_cast<QMessageBox*>(modal())) {
            save(u"msg_%1"_s.arg(++msgCount), box);
            log(u"message: "_s + box->text());
            box->reject();
            return;
        }
        if(stepIndex >= steps.size()) {
            fflush(stderr);
            _exit(0);
        }
        auto& step = steps[stepIndex];
        if(step.run() || ++tries >= step.maxTries) {
            if(tries >= step.maxTries) {
                QStringList windows;
                for(auto w: QApplication::topLevelWidgets())
                    if(w->isVisible()) {
                        windows << QString::fromLatin1(w->metaObject()->className()) + u'/' + w->objectName();
                        if(auto* box = qobject_cast<QMessageBox*>(w)) windows.last() += u" «"_s + box->text() + u'»';
                    }
                log(u"step %1 timed out; windows: %2"_s.arg(stepIndex).arg(windows.join(u' ')));
            }
            ++stepIndex;
            tries = 0;
        }
    });
    timer->start();
}

// Форма обработки по кнопке плагина.
Step openForm(const QString& actionText, const char* formClass) {
    return {[actionText, formClass, sent = false]() mutable {
        if(!sent) {
            trigger(actionText);
            sent = true;
            return false;
        }
        return dockForm() && QByteArray{dockForm()->metaObject()->className()} == formClass;
    }};
}
// Сколько всего листьев в дереве файлов: новая УП -- новый лист.
int leaves() {
    auto model = tree()->model();
    int n{};
    std::function<void(const QModelIndex&)> count = [&](const QModelIndex& p) {
        for(int r = 0; r < model->rowCount(p); ++r) {
            const QModelIndex i = model->index(r, 0, p);
            if(model->rowCount(i) == 0) ++n;
            count(i);
        }
    };
    count({});
    return n;
}
// «Создать» в форме и ожидание новой УП в дереве.
Step create() {
    return {[sent = false, before = 0]() mutable {
        if(!sent) {
            before = leaves();
            click(child<QAbstractButton>(dockForm(), u"pbCreate"_s));
            sent = true;
            return false;
        }
        return leaves() > before;
    }, 240};
}
void setName(const QString& name) {
    if(auto e = child<QLineEdit>(dockForm(), u"leName"_s)) e->setText(name);
}
// Первая УП в дереве (папка «G-код»).
QModelIndex firstToolpath() {
    const QModelIndex folder = row(tr(u"G-код"_s, u"GCode"_s));
    auto model = tree()->model();
    QModelIndex i = folder;
    while(i.isValid() && model->rowCount(i)) i = model->index(0, 0, i);
    return i == folder ? QModelIndex{} : i;
}
void check(const QString& name) {
    // click(), а не setChecked(): формы меняют имя УП и рисунок по clicked.
    if(auto b = child<QAbstractButton>(dockForm(), name); b && !b->isChecked()) b->click();
}
// Правая панель с формой -- по высоте формы, без пустоты под ней.
void saveDock(const QString& name) {
    auto form = dockForm();
    const int h = form->mapTo(dock(), QPoint{0, std::max(form->sizeHint().height(), form->minimumSizeHint().height())}).y();
    save(name, dock(), {}, QRect{0, 0, dock()->width(), std::min(h + 6, dock()->height())});
}
void saveTree(const QString& name) {
    tree()->expandAll();
    tree()->resizeColumnToContents(0);
    save(name, treeDock());
}
// Модальное окно, открытое из контекстного меню строки дерева.
std::vector<Step> fromTreeMenu(const QString& rowPart, const QStringList& item) {
    return {
        once([rowPart] { contextMenu(row(rowPart)); }),
        {[item] { return menuPick(item); }},
    };
}
void append(std::vector<Step> more) { std::ranges::move(more, std::back_inserter(steps)); }

void layout() {
    mw()->resize(1440, 860);
    mw()->move(0, 0);
    // Журнал отладочной сборки -- не для снимков; дерево шире: имена файлов целиком.
    if(auto log = mw()->findChild<QDockWidget*>(u"loggingDockWidget"_s)) log->close();
    mw()->resizeDocks({treeDock()}, {380}, Qt::Horizontal);
}

// Плата: окно, меню, обработки, настройки, база инструментов, файлы Gerber и
// Excellon, фигуры, справка, служебные окна.
void boardSteps() {
    const QString top = u"COPPER-TOP"_s, bottom = u"COPPER-BOTTOM"_s, outline = u"OUTLINES"_s;
    const QString drills = u"DRILLS-PTH"_s, pnp = u"PnP-TOP"_s;
    append({
        once(layout),
        // Окно загрузки -- если файлы грузятся дольше его задержки.
        maybe(8, [] {
            auto w = topLevel("LoadProgressDialog");
            if(w) save(u"ggeasy-loading"_s, w);
            return w != nullptr;
        }),
        {[] { return row(u"PnP-TOP"_s).isValid() && row(u"DRILLS-PTH"_s).isValid() && row(u"OUTLINES"_s).isValid(); }},
        // «Новая версия» -- по выдуманному выпуску (GGEASY_UPDATE_URL), окно не модальное.
        maybe(10, [] {
            for(auto w: QApplication::topLevelWidgets())
                if(auto box = qobject_cast<QMessageBox*>(w); box && box->isVisible()) {
                    save(u"ggeasy-newversion"_s, box);
                    box->close();
                    return true;
                }
            return false;
        }),
        pause(2),
        once([] { saveTree(u"ggeasy-filetree"_s); saveTree(u"gerber-tree"_s); fitBoard(); }),
        pause(1),

        // Меню и панели
        once([] {
            auto m = popupTop(tr(u"Файл"_s, u"File"_s));
            auto bar = mw()->menuBar();
            m->popup(bar->mapToGlobal(bar->actionGeometry(m->menuAction()).bottomLeft()));
        }),
        once([] { save(u"ggeasy-menu-file"_s, mw(), {popupTop(tr(u"Файл"_s, u"File"_s))}); closeMenus(); }),
        // Кнопки панелей на обычной ширине окна не помещаются все.
        once([] { mw()->resize(1760, 860); }),
        pause(1),
        once([] {
            QWidget* lowest{};
            for(auto tb: mw()->findChildren<QToolBar*>())
                if(mw()->toolBarArea(tb) == Qt::TopToolBarArea && tb->isVisible()
                    && (!lowest || tb->geometry().bottom() > lowest->geometry().bottom()))
                    lowest = tb;
            save(u"ggeasy-toolbars"_s, mw(), {}, upTo(lowest));
        }),
        once([] { layout(); }),
        pause(1),

        // Линейка: от угла платы к противоположному
        once([] { trigger(tr(u"Линейка"_s, u"Ruler"_s)); }),
        once([] {
            const QRectF b = board();
            clickAt(b.bottomLeft());
            moveTo(b.topRight());
        }),
        pause(1),
        once([] { save(u"ggeasy-ruler"_s, view()); clickAt(board().topRight()); trigger(tr(u"Линейка"_s, u"Ruler"_s)); }),

        // Профиль по контуру платы, с мостиками
        once([outline] { select(outline); }),
        openForm(u"Profile"_s, "Profile::Form"),
        once([] { check(u"rbOutside"_s); check(u"rbClimb"_s); setName(tr(u"Вырезка платы"_s, u"Board cutout"_s)); }),
        once([] { click(child<QAbstractButton>(dockForm(), u"pbAddBridge"_s)); }),
        pause(2),
        once([] { saveDock(u"profile-form"_s); saveDock(u"gcode-form"_s); }),
        once([] { child<QGroupBox>(dockForm(), u"grbxFinish"_s)->setChecked(true); }),
        pause(1),
        once([] {
            auto group = child<QGroupBox>(dockForm(), u"grbxFinish"_s);
            save(u"gcode-finish"_s, group);
            group->setChecked(false);
        }),
        pause(1),
        once([] { save(u"gcode-create"_s, mw()); }),
        once([] { save(u"tooldatabase-selector"_s, child(dockForm(), u"toolHolder"_s)); }),
        once([outline] {
            const QRectF b = bounds(outline);
            fit(QRectF{b.left(), b.top(), b.width() / 2, b.height() / 2}, 0.15); // угол платы крупно
        }),
        pause(1),
        once([] { save(u"profile-bridges"_s, view()); fitBoard(); }),
        create(),
        pause(2),
        once([] { view()->scene()->clearSelection(); fitBoard(); }),
        pause(1),
        once([] { save(u"ggeasy-main"_s, mw()); save(u"ggeasy-window"_s, mw()); save(u"ggeasy-view"_s, view()); }),
        once([] { saveTree(u"gcode-tree"_s); }),

    });
    // Просмотр G-кода
    append({
        once([] { contextMenu(firstToolpath()); }),
        {[] { return menuPick({u"Показать источник"_s, u"Show source"_s}); }},
    });
    append({
        {[] {
            auto w = topLevel("GCode::Dialog");
            if(!w) return false;
            w->resize(1100, 700);
            return true;
        }},
        pause(2),
        once([] {
            // 3D-вида offscreen нет (без OpenGL) -- снимок в editorSteps.
            if(auto w = topLevel("GCode::Dialog")) {
                w->close();
            }
        }),

        // Карманы
        openForm(u"Pocket Offset"_s, "PocketOffset::Form"),
        once([] {
            if(auto s = child<QSpinBox>(dockForm(), u"sbxToolQty"_s)) s->setValue(2);
            check(u"rbOutside"_s);
            check(u"rbClimb"_s);
        }),
        pause(1),
        once([] { saveDock(u"pocketoffset-form"_s); }),
        openForm(u"Pocket Raster"_s, "PocketRaster::Form"),
        once([] {
            check(u"rbInside"_s);
            if(auto s = child<QAbstractSpinBox>(dockForm(), u"dsbxAngle"_s)) s->setProperty("value", 45.0);
        }),
        pause(1),
        once([] { saveDock(u"pocketraster-form"_s); }),

        // Сверловка: инструменты подобраны из базы
        openForm(u"Drill"_s, "Drilling::Form"),
        pause(2),
        once([drills] { pickFile(drills); }),
        pause(1),
        once([] { click(child<QAbstractButton>(dockForm(), u"pbPickUpTools"_s)); }),
        pause(2),
        once([] { saveDock(u"gcdrill-form"_s); }),
        once([drills] { const QRectF b = bounds(drills); saveFit(u"gcdrill-scene"_s, QRectF{b.center(), b.size() / 3}.translated(-b.width() / 6, -b.height() / 6), 0.1); }),

        // Термоизоляция: форма сама отмечает все площадки
        openForm(u"Thermal"_s, "Thermal::Form"),
        pause(2),
        once([] {
            if(auto t = child<QTreeView>(dockForm(), u"treeView"_s)) t->expandToDepth(0);
        }),
        pause(2),
        once([] { saveDock(u"gcthermal-form"_s); }),
        once([top] { const QRectF b = bounds(top); saveFit(u"gcthermal-scene"_s, QRectF{b.center(), b.size() / 4}, 0.1); }),

        // Штриховка по контуру платы
        once([outline] { fitBoard(); select(outline); }),
        openForm(u"Crosshatch"_s, "CrossHatch::Form"),
        pause(1),
        once([] { setName(tr(u"Штриховка"_s, u"Crosshatch"_s)); saveDock(u"gchatching-form"_s); }),
        create(),
        once([] { view()->scene()->clearSelection(); showOnly(tr(u"Штриховка"_s, u"Crosshatch"_s)); }),
        pause(1),
        once([] { saveFit(u"gchatching-result"_s, board()); showOnly({}); }),

        // Вороной по меди
        once([top] { select(top); }),
        openForm(u"Voronoi"_s, "Voronoi::Form"),
        pause(1),
        once([] { setName(tr(u"Вороной"_s, u"Voronoi"_s)); saveDock(u"gcvoroni-form"_s); }),
        create(),
        once([] { view()->scene()->clearSelection(); showOnly(tr(u"Вороной"_s, u"Voronoi"_s)); }),
        pause(1),
        once([] { saveFit(u"gcvoroni-result"_s, board()); showOnly({}); }),

        // По сценарию: форма с параметрами фаски, результат -- изоляция вокруг меди
        once([top] { select(top); }),
        openForm(u"Scripted"_s, "Toolpath::Form"),
        pause(1),
        once([] {
            if(auto box = child<QComboBox>(dockForm(), u"cbxScript"_s)) box->setCurrentText(u"chamfer.js"_s);
        }),
        pause(1),
        once([] { saveDock(u"gctoolpath-form"_s); }),
        once([] {
            if(auto box = child<QComboBox>(dockForm(), u"cbxScript"_s)) box->setCurrentText(u"isolation.js"_s);
        }),
        pause(1),
        once([] { setName(u"Isolation"_s); }),
        create(),
        once([] { view()->scene()->clearSelection(); showOnly(u"Isolation"_s); }),
        pause(1),
        once([] { saveFit(u"gctoolpath-result"_s, board()); showOnly({}); }),

        openForm(u"Thread"_s, "Threading::Form"),
        pause(2),
        once([drills] { pickFile(drills); }),
        pause(2),
        once([] { saveDock(u"gcthread-form"_s); }),

        // Свойства G-кода
        once([] { trigger(tr(u"Параметры G-кода"_s, u"G-Code Properties"_s)); }),
        pause(2),
        once([] { saveDock(u"gcode-properties"_s); }),

        // Настройки: вкладки программы и плагинов
        once([] { trigger(tr(u"Параметры"_s, u"Settings"_s)); }),
        {[] { return modal() != nullptr; }},
        once([] { if(modal()) modal()->adjustSize(); }),
    });
    for(auto [tab, name]: {std::pair{"tabGui", "ggeasy-settings-ui"}, {"tabUtils", "ggeasy-settings-utils"},
            {"tabGCode", "gcode-settings"}, {"tabGerber", "gerber-settings"}, {"tabExcellon", "excellon-settings"},
            {"tabDxf", "dxf-settings"}}) {
        append({
            once([tab] {
                if(!modal()) return;
                auto tabs = modal()->findChild<QTabWidget*>(u"tabwMain"_s);
                tabs->setCurrentWidget(modal()->findChild<QWidget*>(QString::fromLatin1(tab)));
            }),
            once([name] { save(QString::fromLatin1(name), modal()); }),
        });
        if(QByteArray{tab} == "tabGCode")
            append({
                once([] {
                    if(auto post = modal() ? modal()->findChild<QComboBox*>(u"cbxPost"_s) : nullptr)
                        for(int i = 0; i < post->count(); ++i)
                            if(post->itemText(i).contains(u"grbl"_s, Qt::CaseInsensitive)) post->setCurrentIndex(i);
                }),
                once([] { save(u"gcode-post"_s, modal()); }),
            });
    }
    append({
        once(reject),

        // База инструментов: выбрана концевая фреза
        once([] { trigger(tr(u"База инструментов"_s, u"Tool Base"_s)); }),
        {[] { return modal() != nullptr; }},
        once([] {
            if(!modal()) return;
            modal()->resize(1000, 700);
            auto t = modal()->findChild<QTreeView*>(u"treeView"_s);
            t->expandAll();
            std::function<QModelIndex(const QModelIndex&)> find = [&](const QModelIndex& p) -> QModelIndex {
                for(int r = 0; r < t->model()->rowCount(p); ++r) {
                    const QModelIndex i = t->model()->index(r, 0, p);
                    if(t->model()->rowCount(i) == 0) {
                        const QString text = i.data().toString() + i.data(Qt::ToolTipRole).toString();
                        if(text.contains(u"End"_s, Qt::CaseInsensitive) || text.contains(u"Концев"_s, Qt::CaseInsensitive)) return i;
                    }
                    if(auto c = find(i); c.isValid()) return c;
                }
                return {};
            };
            if(auto i = find({}); i.isValid()) t->setCurrentIndex(i);
        }),
        pause(1),
        once([] { save(u"tooldatabase-window"_s, modal()); }),
        once([] { save(u"tooldatabase-form-endmill"_s, modal() ? modal()->findChild<QWidget*>(u"toolEdit"_s) : nullptr); }),
        // Та же форма у лазера с вытянутым пятном; правка не сохраняется
        once([] {
            auto form = modal() ? modal()->findChild<QWidget*>(u"toolEdit"_s) : nullptr;
            if(!form) return;
            auto type = form->findChild<QComboBox*>(u"cbxToolType"_s);
            type->setCurrentIndex(type->findText(tr(u"Лазер"_s, u"Laser"_s)));
            for(auto [name, value]: {std::pair{"dsbxDiameter", 0.1}, {"dsbxSpotHeight", 0.3}, {"dsbxSpotAngle", 30.}})
                form->findChild<QDoubleSpinBox*>(QString::fromLatin1(name))->setValue(value);
        }),
        pause(1),
        once([] { save(u"tooldatabase-form-laser"_s, modal() ? modal()->findChild<QWidget*>(u"toolEdit"_s) : nullptr); }),
        // И у гравёра: вместо длины кромки -- большой диаметр конуса
        once([] {
            auto form = modal() ? modal()->findChild<QWidget*>(u"toolEdit"_s) : nullptr;
            if(!form) return;
            auto type = form->findChild<QComboBox*>(u"cbxToolType"_s);
            type->setCurrentIndex(type->findText(tr(u"Гравёр"_s, u"Engraver"_s)));
            for(auto [name, value]: {std::pair{"dsbxDiameter", 0.2}, {"dsbxAngle", 30.}, {"dsbxMajorDiam", 3.175}})
                form->findChild<QDoubleSpinBox*>(QString::fromLatin1(name))->setValue(value);
        }),
        pause(1),
        once([] {
            save(u"tooldatabase-form-engraver"_s, modal() ? modal()->findChild<QWidget*>(u"toolEdit"_s) : nullptr);
            // «Отбросить изменения?» -- ответ до следующего шага, иначе окно закроет runSteps
            QTimer::singleShot(200, qApp, [] {
                if(auto box = qobject_cast<QMessageBox*>(modal())) click(box->button(QMessageBox::Yes));
            });
            reject();
        }),
        // Правка инструмента из формы обработки
        openForm(u"Profile"_s, "Profile::Form"),
        once([] { click(child<QAbstractButton>(child(dockForm(), u"toolHolder"_s), u"pbEdit"_s)); }),
        {[] { return shotModal(u"tooldatabase-localedit"_s); }},
        once([] { click(child<QAbstractButton>(dockForm(), u"pbClose"_s)); }),

    });
    append({
        // Excellon: файл на поле, окно формата
        once([drills] { showOnly(drills); }),
        pause(1),
        once([] { fitBoard(); QApplication::processEvents(); fitBoard(); QApplication::processEvents(); save(u"excellon-scene"_s, mw()); }),
    });
    append(fromTreeMenu(drills, {u"Изменить формат"_s, u"Edit Format"_s}));
    append({
        {[] { return topLevel("Excellon::FormatDialog") != nullptr; }},
        pause(1),
        once([] {
            auto d = topLevel("Excellon::FormatDialog");
            if(d) d->move(mw()->mapToGlobal(QPoint{mw()->width() / 2 - d->width() / 2, 120}));
        }),
        pause(1),
        once([] {
            auto d = topLevel("Excellon::FormatDialog");
            if(!d) return;
            if(!wanted(u"excellon-format"_s)) return void(d->close());
            QPixmap pix = mw()->grab();
            QPainter p{&pix};
            p.drawPixmap(d->mapToGlobal(QPoint{}) - mw()->mapToGlobal(QPoint{}), d->grab());
            p.end();
            pix.save(qEnvironmentVariable("SHOT_OUT") + u"/excellon-format.png"_s);
            log(u"excellon-format"_s);
            d->close();
        }),
        once([] { showOnly({}); fitBoard(); }),
    });
    append(fromTreeMenu(bottom, {u"Преобразование"_s, u"Transform"_s}));
    append({
        {[] { return shotModal(u"ggeasy-transform"_s); }},

        // Файлы изменились на диске
        once([] {
            for(auto name: {u"COPPER-TOP"_s, u"COPPER-BOTTOM"_s})
                for(const QString& f: QDir{qEnvironmentVariable("SHOT_DATA")}.entryList({u"*"_s + name + u"*"_s}))
                    if(QFile file{qEnvironmentVariable("SHOT_DATA") + u'/' + f}; file.open(QIODevice::Append)) file.write("G04 edited*\n");
        }),
        {[] {
            auto w = topLevel("ReloadRequestDialog");
            if(!w) return false;
            save(u"ggeasy-reload"_s, w);
            if(auto d = qobject_cast<QDialog*>(w)) d->reject();
            return true;
        }},
        pause(2),
    });

    // Фигуры -- справа от платы
    auto place = [](qreal x, qreal y) {
        const QRectF b = board();
        return QPointF{b.right() + b.width() * x, b.top() + b.height() * y};
    };
    // Поле фигур с краем платы слева.
    auto shapes = [place] { return QRectF{place(-0.15, -0.05), place(1.0, 1.05)}.normalized(); };
    append({
        once([shapes] { fit(shapes()); }),
        pause(1),
        once([] { trigger(u"Rectangle"_s); }),
        once([place] { clickAt(place(0.1, 0.1)); moveTo(place(0.45, 0.4)); }),
        pause(1),
        once([shapes] { saveFit(u"shape-drawing"_s, shapes()); }),
        once([place] { clickAt(place(0.45, 0.4)); }),
        pause(1),
        once([] { saveDock(u"shrectangle-editor"_s); }),
        once([] { trigger(u"Circle"_s); }),
        once([place] { clickAt(place(0.75, 0.25)); clickAt(place(0.9, 0.25)); }),
        pause(1),
        once([] {
            saveDock(u"shcircle-editor"_s);
            saveDock(u"shape-editor-dock"_s);
        }),
        once([] { mw()->resize(1760, 860); }),
        pause(1),
        once([] { for(auto tb: mw()->findChildren<QToolBar*>(u"GraphicsItemsToolBar"_s)) save(u"shape-toolbar"_s, tb); }),
        once([] { layout(); }),
        pause(1),
        // Меню окружности: внутри неё, мимо ручек -- на ручке вместо меню поле координат.
        once([shapes] { fit(shapes()); }),
        pause(1),
        once([place] { sceneMenu(place(0.8, 0.3)); }),
        {[] { return openMenu() != nullptr; }},
        once([] {
            // Меню выходит за вид -- снимок с окна, по виду и меню.
            save(u"shape-context-menu"_s, mw(), {openMenu()}, QRect{view()->mapTo(mw(), QPoint{}), view()->size()});
            closeMenus();
        }),
        once([] { trigger(u"Poly Line"_s); }),
        once([place] {
            for(auto [x, y]: {std::pair{0.1, 0.55}, {0.35, 0.95}, {0.6, 0.6}, {0.9, 0.95}}) clickAt(place(x, y));
            clickAt(place(0.9, 0.95), Qt::RightButton);
        }),
        pause(1),
        once([] { saveDock(u"shpolyline-editor"_s); }),
        // Ручки видны у редактируемой выделенной фигуры.
        once([] {
            const QModelIndex i = row(tr(u"Ломаная"_s, u"Line"_s));
            tree()->model()->setData(i.siblingAtColumn(2), Qt::Checked, Qt::CheckStateRole);
            tree()->setCurrentIndex(i);
        }),
        pause(1),
        once([place] {
            const QRectF r = QRectF{place(0.05, 0.4), place(0.95, 1.05)}.normalized();
            saveFit(u"shpolyline-handles"_s, r, 0.08);
            saveFit(u"shape-handles"_s, r, 0.08);
        }),
        once([shapes] { fit(shapes()); }),
        once([] { trigger(u"Circle Arc"_s); }),
        once([place] { clickAt(place(0.55, 0.1)); clickAt(place(0.95, 0.1)); moveTo(place(0.75, 0.3)); }),
        pause(1),
        once([shapes] { saveFit(u"shcirclearc-drawing"_s, shapes()); }),
        once([place] { clickAt(place(0.75, 0.3)); clickAt(place(0.75, 0.3), Qt::RightButton); }),
        pause(1),
        once([] { saveDock(u"shcirclearc-editor"_s); }),
        once([] { trigger(u"Text"_s); }),
        once([place] { clickAt(place(0.1, 0.45)); }),
        pause(1),
        once([] { saveDock(u"shtext-editor"_s); }),
        once([] { trigger(u"Script Shape"_s); }),
        once([place] { clickAt(place(0.6, 0.45)); }),
        pause(2),
        once([] {
            if(auto c = dockForm()->findChild<QComboBox*>())
                for(int i = 0; i < c->count(); ++i)
                    if(c->itemText(i).contains(u"gear"_s)) c->setCurrentIndex(i);
        }),
        pause(2),
        once([] { saveDock(u"shscript-editor"_s); }),
        once([] { click(dockForm()->findChild<QAbstractButton*>(u"pbClose"_s)); }),
        once([] { saveTree(u"shape-tree"_s); }),
        once([] {
            view()->scene()->clearSelection();
            tree()->clearSelection();
            for(const QString& name: {tr(u"Прямоугольник"_s, u"Rectangle"_s), tr(u"Окружность"_s, u"Circle"_s)})
                tree()->selectionModel()->select(row(name), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }),
        pause(1),
        once([] { trigger(tr(u"Сгруппировать"_s, u"Group"_s)); }),
        pause(1),
        once([] { saveTree(u"shape-group"_s); }),
        once([] { trigger(tr(u"Разгруппировать"_s, u"Ungroup"_s)); }),

        // Окно справки: страница с содержанием, затем поиск
        once([] { trigger(tr(u"Справка GGEasy"_s, u"GGEasy Help"_s)); }),
        {[] { return helpWindow() && helpWindow()->isVisible(); }},
        once([] {
            auto help = helpWindow();
            help->resize(1100, 720);
            help->findChild<QTextBrowser*>()->setSource(QUrl{u"help:gcprofile/index.md"_s});
        }),
        pause(1),
        once([] { save(u"ggeasy-help"_s, helpWindow()); }),
        once([] { static_cast<Help::Window*>(helpWindow())->search(tr(u"мостик"_s, u"bridge"_s)); }), // первый результат откроется сам
        pause(1),
        once([] { save(u"ggeasy-help-search"_s, helpWindow()); helpWindow()->close(); }),

        // О программе, плагины
        once([] { trigger(tr(u"О программе"_s, u"About"_s)); }),
        {[] { return shotModal(u"ggeasy-about"_s); }},
        once([] { trigger(tr(u"О плагинах…"_s, u"About Plugins…"_s)); }),
        {[] { if(modal()) modal()->resize(800, 600); return shotModal(u"ggeasy-plugins"_s); }},
    });
}

// Gerber X3 с атрибутами %TO (компоненты, цепи): виды слоя, окно компонентов,
// панель цепей. Файлы -- медь, контур и слой компонентов.
void x3Steps() {
    const QString top = u"F_Cu"_s, pnp = u"pnp_top"_s;
    append({
        once(layout),
        {[] { return row(u"pnp_top"_s).isValid() && row(u"F_Cu"_s).isValid() && row(u"Edge_Cuts"_s).isValid(); }},
        pause(2),
        // Gerber: виды слоя компонентов, компоненты, цепи
        once([pnp] { showOnly(pnp); }),
    });
    for(int type: {0, 1, 2})
        append({
            once([pnp, type] { setItemsType(pnp, type); }),
            pause(2),
            once([type] { saveFit(u"gerber-type-%1"_s.arg(type), board()); }),
        });
    append({
        once([] {
            // Три вида одного слоя -- в ряд, одним снимком.
            const QString out = qEnvironmentVariable("SHOT_OUT");
            QList<QImage> parts;
            for(int type: {0, 1, 2})
                if(QImage im{out + u"/gerber-type-%1.png"_s.arg(type)}; !im.isNull()) parts += im, QFile::remove(out + u"/gerber-type-%1.png"_s.arg(type));
            if(parts.size() != 3) return;
            QImage all{parts[0].width() * 3 + 40, parts[0].height(), QImage::Format_RGB32};
            all.fill(Qt::white);
            QPainter p{&all};
            for(int k = 0; k < 3; ++k) p.drawImage(k * (parts[0].width() + 20), 0, parts[k]);
            p.end();
            all.save(out + u"/gerber-types.png"_s);
            log(u"gerber-types"_s);
        }),
        once([pnp] { const QRectF b = bounds(pnp); fit(QRectF{b.center(), b.size() / 3}, 0.1); }),
        pause(2),
        once([] { save(u"gerber-components-scene"_s, view()); }),
    });
    append(fromTreeMenu(pnp, {u"Показать компоненты"_s, u"Show Components"_s}));
    append({
        {[] { return modal() != nullptr; }},
        once([] {
            if(!modal()) return;
            modal()->resize(1100, 650);
            if(auto t = modal()->findChild<QAbstractItemView*>(); t && t->model()->rowCount())
                t->setCurrentIndex(t->model()->index(std::min(3, t->model()->rowCount() - 1), 0));
        }),
        pause(2),
        {[] { return shotModal(u"gerber-components-dialog"_s); }},
        once([pnp] { setItemsType(pnp, 0); showOnly({}); fitBoard(); }),
    });
    append(fromTreeMenu(top, {u"Показать цепи"_s, u"Show Netlist"_s}));
    append({
        pause(2),
        once([] {
            // Две цепи выделены -- подсвечены на поле.
            for(auto d: mw()->findChildren<QDockWidget*>())
                if(d->isVisible() && d->widget() && QByteArray{d->widget()->metaObject()->className()}.contains("Net"))
                    if(auto v = d->widget()->findChild<QAbstractItemView*>(); v && v->model()->rowCount() > 4) {
                        v->selectionModel()->select(v->model()->index(2, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
                        v->selectionModel()->select(v->model()->index(4, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
                    }
        }),
        pause(2),
        once([] { save(u"gerber-netlist"_s, mw()); }),
        once([] {
            for(auto d: mw()->findChildren<QDockWidget*>())
                if(d->isVisible() && d->widget() && QByteArray{d->widget()->metaObject()->className()}.contains("Net")) d->close();
        }),

    });
}

// Профиль открытых линий с одной стороны: метки хода и готовая траектория.
void linesSteps() {
    const QString lines = u"lines"_s;
    append({
        once(layout),
        {[lines] { return !fileItems(lines).empty(); }},
        pause(2),
        once([lines] { select(lines); }),
        openForm(u"Profile"_s, "Profile::Form"),
        once([] {
            check(u"rbOutside"_s);
            check(u"rbClimb"_s);
            if(auto c = child<QComboBox>(dockForm(), u"cbxOpenSide"_s)) c->setCurrentIndex(1);
        }),
        create(),
        pause(2),
        once([lines] { saveFit(u"profile-openside"_s, bounds(lines), 0.12); }),
    });
}

// DXF: плоский чертёж со слоями и чертёж с 3D-сетью (второй файл).
void dxfSteps() {
    append({
        once(layout),
        maybe(8, [] {
            auto w = topLevel("LoadProgressDialog");
            if(w) save(u"ggeasy-loading"_s, w);
            return w != nullptr;
        }),
        {[] { return tree()->model()->rowCount() > 0 && !topLevel("LoadProgressDialog"); }, 240},
        pause(4),
        once([] { view()->zoomFit(); }),
        once([] {
            // Раскрыт первый чертёж, слои видны.
            auto model = tree()->model();
            const QModelIndex folder = model->index(0, 0);
            tree()->expand(folder);
            if(model->rowCount(folder)) tree()->expand(model->index(0, 0, folder));
            tree()->resizeColumnToContents(0);
        }),
        pause(1),
        once([] { save(u"dxf-tree"_s, treeDock()); }),
        once([] {
            auto model = tree()->model();
            contextMenu(model->index(0, 0, model->index(0, 0)));
        }),
        {[] { return menuPick({u"Слои"_s, u"Layers"_s}); }},
        {[] { return windowWith(u"pushButtonColorize"_s) != nullptr; }},
        pause(1),
        once([] {
            if(auto d = windowWith(u"pushButtonColorize"_s)) {
                save(u"dxf-layers"_s, d);
                d->close();
            }
        }),
        // Только 3D-чертёж: проекции слоями
        once([] {
            auto model = tree()->model();
            const QModelIndex folder = model->index(0, 0);
            for(int r = 0; r < model->rowCount(folder); ++r) {
                const QModelIndex i = model->index(r, 0, folder);
                const bool is3d = i.data().toString().contains(u"3D"_s);
                model->setData(i, is3d ? Qt::Checked : Qt::Unchecked, Qt::CheckStateRole);
                if(is3d) {
                    tree()->expand(i);
                    tree()->expand(row(tr(u"3D сверху"_s, u"3D Top"_s), i)); // площадки по глубинам
                    QRectF r3;
                    for(auto* gi: fileItems(i.data().toString().left(12))) r3 |= gi->sceneBoundingRect();
                    if(!r3.isEmpty()) fit(r3);
                } else {
                    tree()->collapse(i);
                }
            }
        }),
        pause(2),
        once([] { save(u"dxf-projections"_s, mw()); }),
    });
}

// STEP: сборка, из которой взята одна деталь, и вкладка настроек.
void stepSteps() {
    static const auto bodies = [] { return row(tr(u"Тела"_s, u"Bodies"_s)); };
    static const auto top = [] { return row(tr(u"3D сверху"_s, u"3D Top"_s)); };
    static const auto idle = [] { return tree()->model()->rowCount() > 0 && !topLevel("LoadProgressDialog"); };
    append({
        once(layout),
        {idle, 240},
        pause(2),
        once([] {
            tree()->expand(tree()->model()->index(0, 0));
            tree()->expand(tree()->model()->index(0, 0, tree()->model()->index(0, 0)));
            tree()->expand(bodies());
            auto model = tree()->model();
            for(int r = 1; r < model->rowCount(bodies()); ++r)
                model->setData(model->index(r, 0, bodies()), Qt::Unchecked, Qt::CheckStateRole);
        }),
        pause(5), // счёт начинается через полсекунды
        {idle, 240},
        once([] {
            tree()->expand(top());
            tree()->resizeColumnToContents(0);
            QRectF r;
            for(auto* item: view()->scene()->items())
                if(auto* gi = dynamic_cast<Gi::Item*>(item); gi && gi->isVisible()) r |= gi->sceneBoundingRect();
            fit(r);
        }),
        pause(2),
        once([] { save(u"step-model"_s, mw()); }),
        once([] { save(u"step-tree"_s, treeDock()); }),
        once([] { trigger(tr(u"Параметры"_s, u"Settings"_s)); }),
        {[] { return modal() != nullptr; }},
        once([] {
            if(!modal()) return;
            modal()->adjustSize();
            modal()->findChild<QTabWidget*>(u"tabwMain"_s)->setCurrentWidget(modal()->findChild<QWidget*>(u"tabStep"_s));
        }),
        once([] { save(u"step-settings"_s, modal()); }),
        once(reject),
    });
}

// Готовая УП в просмотре (только с OpenGL: SHOT_QPA=xcb) и редактор скриптов --
// с подсказками и на остановке отладчика.
void editorSteps() {
    static const auto window = [] { return topLevel("ScriptEditor"); };
    static const auto text = [] { return window()->findChild<CodeEditor*>(u"scriptText"_s); };
    static const auto open = [](const QString& name) {
        auto* scripts = window()->findChild<QTreeWidget*>(u"scripts"_s);
        for(QTreeWidgetItemIterator it{scripts}; *it; ++it)
            if((*it)->data(0, Qt::UserRole).toString().endsWith(name)) return scripts->setCurrentItem(*it);
        log(u"no script "_s + name);
    };
    // Путь временного каталога -- на обычный.
    static const auto shoot = [](const QString& name, const QList<QWidget*>& overlays = {}) {
        for(auto* label: window()->findChildren<QLabel*>())
            if(const qsizetype at = label->text().indexOf(u"/scripts/"); at > 0) label->setText(u"~/.local/share/XrSoft/GGEasy"_s + label->text().sliced(at));
        save(name, window(), overlays, window()->rect());
    };
    static const auto lineOf = [](const QString& part) { return text()->document()->find(part).blockNumber(); };
    append({
        once(layout),
        {[] { return firstToolpath().isValid() && !topLevel("LoadProgressDialog"); }, 240},
        pause(2),
    });
    if(QGuiApplication::platformName() != u"offscreen") append({
        once([] { contextMenu(firstToolpath()); }),
        {[] { return menuPick({u"Показать источник"_s, u"Show source"_s}); }},
        {[] {
            auto* w = topLevel("GCode::Dialog");
            if(w) w->resize(1200, 700);
            return w != nullptr;
        }},
        pause(3),
        once([] {
            auto* w = topLevel("GCode::Dialog");
            auto* program = w ? w->findChild<CodeEditor*>() : nullptr;
            if(!program) return;
            // Самый заметный рез: первый проход по наружному контуру.
            const auto* text = program->document();
            program->goTo(text->blockCount() * 3 / 5);
            for(auto* b: w->findChildren<QAbstractButton*>())
                if(plain(b->text()) == tr(u"Вписать"_s, u"Fit"_s)) b->click(); // строка увела вид к своему месту
        }),
        pause(3),
        once([] { save(u"gcode-viewer"_s, topLevel("GCode::Dialog")); }),
    });
    else append({
        once([] { trigger(tr(u"Редактор скриптов"_s, u"Script Editor"_s)); }),
        {[] { return window() != nullptr; }},
        once([] {
            window()->resize(1100, 700);
            open(u"/toolpaths/profile.js"_s);
            text()->goTo(lineOf(u"// offset() takes"_s) - 1);
            for(const QChar c: u"    var inner = source."_s) QCoreApplication::postEvent(text(), new QKeyEvent{QEvent::KeyPress, 0, Qt::NoModifier, QString{c}});
        }),
        pause(2),
        once([] {
            QWidget* names{};
            for(auto* w: QApplication::allWidgets())
                if(w->objectName() == u"scriptNames") names = w;
            shoot(u"scripting-editor"_s, {names});
            names->hide();
            while(text()->document()->isModified()) text()->undo();
            open(u"/posts/generic.js"_s);
            text()->toggleBreakpoint(lineOf(u"var lines ="_s));
            // Очередью: на остановке крутится свой цикл событий.
            const auto actions = window()->findChild<QToolBar*>()->actions();
            for(auto* a: actions)
                if(a->shortcut() == QKeySequence{Qt::CTRL | Qt::Key_F5}) trigger(a);
        }),
        pause(3),
        once([] {
            for(auto* a: window()->findChild<QToolBar*>()->actions())
                if(a->shortcut() == QKeySequence{Qt::Key_F10}) trigger(a);
        }),
        pause(3),
        once([] { shoot(u"scripting-debugger"_s); }),
    });
}

void setup() {
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light);
    const QString phase = qEnvironmentVariable("SHOT_PHASE");
    if(phase == u"dxf"_s) dxfSteps();
    else if(phase == u"step"_s) stepSteps();
    else if(phase == u"x3"_s) x3Steps();
    else if(phase == u"lines"_s) linesSteps();
    else if(phase == u"editor"_s) editorSteps();
    else boardSteps();
    QTimer::singleShot(1500, qApp, runSteps);
}

} // namespace

Q_COREAPP_STARTUP_FUNCTION(setup)
