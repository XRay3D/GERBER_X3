#include "shapepluginin.h"
#include "app.h"
#include "ft_model.h"
#include "project.h"

#include <QKeyEvent>

namespace Shapes {

void watchField(QWidget* field) {
    struct Filter final : QObject {
        using QObject::QObject;
        bool eventFilter(QObject*, QEvent* event) override {
            switch(event->type()) {
            case QEvent::FocusIn: AbstractShape::newEditSession(); return false;
            // Поле не забирает сочетание -- его получает действие окна. Без
            // шагов оно выключено, и нажатие вернулось бы сюда.
            case QEvent::ShortcutOverride:
            case QEvent::KeyPress        : {
                auto* key = static_cast<QKeyEvent*>(event);
                return key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo);
            }
            default: return false;
            }
        }
    };
    static auto* filter = new Filter{qApp};
    field->installEventFilter(filter);
}

void Plugin::setItem(AbstractShape* shape) {
    item = shape;
    emit drawingChanged();
}

void Plugin::addPoint(const QPointF& point) {
    if(item == nullptr) {
        setItem(createShape(point)); // до дерева: удалённая недорисованная -- не шаг отмены
        App::project().addShape(item);
        // Таблица редактора показывает выделенные фигуры: рисуемая видна в
        // ней сразу и одна.
        selectOnly(item);
    } else if(!item->addPt(point)) {
        finishShape();
    }
}

void Plugin::updPoint(const QPointF& point) {
    if(!item) return;
    item->setPt(point);
    if(auto* e = editor(); e && e->isVisible()) e->geometryChanged(); // числа идут за курсором
}

void Plugin::undoPoint() {
    if(!item) return;
    if(!item->undoPt()) return App::fileModel().removeNode(item); // деструктор снимет item
    if(auto* e = editor(); e && e->isVisible()) e->geometryChanged();
}

void Plugin::selectOnly(AbstractShape* shape) {
    if(auto* scene = shape->scene()) scene->clearSelection();
    shape->setSelected(true);
}

void Plugin::finalizeShape() {
    if(item) {
        item->addPt({std::nan(""), std::nan("")});
        finishShape();
    }
    emit actionUncheck();
}

// Фигура дорисована. Ручки включаются здесь, а не в конструкторе: при
// рисовании они перехватывали бы щелчки, а загрузка проекта ставит
// редактируемость из файла сама.
void Plugin::finishShape() {
    if(App::settings().newShapesEditable()) item->setEditable(true);
    selectOnly(item); // щелчок, прилипший к опоре, выделил и её
    item->pushCreated();
    setItem(nullptr);
}

void Plugin::addNewShape(AbstractShape* shape) {
    App::project().addShape(shape);
    if(App::settings().newShapesEditable()) shape->setEditable(true);
    selectOnly(shape);
    shape->pushCreated();
}

Shapes::Plugin::Plugin() = default;

void Plugin::createMainMenu(QMenu& menu, FileTree::View* tv) {
    menu.addAction(QIcon::fromTheme(u"edit-delete"_s), QObject::tr("&Delete All Shapes"), [tv] {
        if(QMessageBox::question(tv, {}, QObject::tr("Really?"), QMessageBox::Yes, QMessageBox::No) == QMessageBox::Yes)
            tv->closeFiles();
    });
}

QString Plugin::folderName() const { return QObject::tr("Shapes"); }

} // namespace Shapes

#include "moc_shapepluginin.cpp"
