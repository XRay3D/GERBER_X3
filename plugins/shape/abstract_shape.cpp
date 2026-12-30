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
#include "abstract_shape.h"
#include "ft_view.h"
#include "graphicsview.h"
#include "qgraphicsscene.h"

#include <QGraphicsSceneMouseEvent>
#include <QMenu>
#include <QPropertyAnimation>
#include <QStyleOptionGraphicsItem>
#include <QTimer>
#include <map>

namespace Shapes {

static constexpr int HandleSize = 20;

void drawPos(QPainter* painter, const QPointF& pos, double scale) {
    auto text = std::format(
        "  X = {0:.6g} {2}\n  Y = {1:.6g} {2}\n",
        pos.x() / App::settings().lenUnit(),
        pos.y() / App::settings().lenUnit(),
        App::settings().isBanana() ? "in" : "mm");

    const QRectF textRect = QFontMetricsF{painter->font()}.boundingRect(QRectF{}, Qt::AlignLeft, QString::fromStdString(text)); // FIXME

    painter->save();
    painter->translate(pos);
    painter->scale(scale, -scale);

    QPainterPath path;

    for(int i{}; auto&& txt: v::split(text, "\n"sv))
        path.addText(
            QPointF{textRect.left(), textRect.height() * 0.25 * ++i},
            painter->font(),
            QString::fromLatin1(txt));
    // TODO цвет текста в соответствии с темой?...
    static const auto zip = v::zip(
        std::array{
            QPen{Qt::black, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin},
            QPen{Qt::NoPen}
    },
        std::array{QBrush{Qt::NoBrush}, QBrush{Qt::white}});
    for(auto&& [pen, brush]: zip) {
        painter->setPen(pen);
        painter->setBrush(brush);
        painter->drawPath(path);
    }

    painter->restore();
}

AbstractShape::AbstractShape(Plugin* plugin)
    : FileTree::Node{FileTree::AbstractShape}
    , plugin{plugin} {
    // paths_.resize(1);
    AbstractShape::updateColors(); // в конструкторе -- без update(): сцены ещё нет
    setFlag(ItemIsSelectable);
    setFlag(ItemIsMovable, false);
    setFlag(ItemSendsGeometryChanges); // перетаскивание двигает и закраску группы
    setAcceptHoverEvents(true);
    setVisible(true);
    // setZValue(std::numeric_limits<double>::max());
}

AbstractShape::~AbstractShape() {
    groupChanged();
    if(App::projectPtr()) App::project().deleteShape(id_);
    // Удалили посреди рисования (Undo, закрытие проекта) -- плагин не должен
    // держать её как «рисуемую».
    if(isDrawing()) plugin->setItem(nullptr);
    plugin->editor()->remove(this);
}

std::vector<AbstractShape*> AbstractShape::shapes() {
    return {std::from_range,
        App::grView().items<AbstractShape>()
            | v::filter(&Gi::Item::isVisible)
            | v::filter(&Gi::Item::isSelected)
            | v::filter(&Gi::Item::isEditable)};
}

namespace {


QColor stateColor(int state) {
    const bool hovered = state & 1, selected = state & 2; // Gi::Item::ColorState
    if(selected) return {255, 0, 0, hovered ? 150 : 100};
    QColor color = App::settings().guiColor(GuiColors::Background).rgb() ^ 0xFFFFFF;
    color.setAlpha(hovered ? 100 : 50);
    return color;
}

// Фигуры той же группы на поле, кроме неё самой.
auto groupMates(const AbstractShape* shape) {
    std::vector<AbstractShape*> mates;
    if(shape->group())
        mates.assign_range(App::project().shapes()
            | v::filter([shape](AbstractShape* s) { return s != shape && s->group() == shape->group() && s->isVisible(); }));
    return mates;
}

// Закраска группы под фигурой, которая ею ведает. Отдельным элементом: войди
// она в boundingRect() фигуры, рамка не взяла бы ту без всей группы. Мышь её
// не видит -- щелчки ловят сами фигуры.
class GroupFill final : public QGraphicsItem {
    AbstractShape* const owner_;
    QPainterPath path_;

public:
    explicit GroupFill(AbstractShape* owner)
        : QGraphicsItem{owner}
        , owner_{owner} {
        setFlag(ItemStacksBehindParent);
        setAcceptedMouseButtons(Qt::NoButton);
    }
    void setPath(QPainterPath path) {
        prepareGeometryChange();
        path_ = std::move(path);
        update();
    }
    QRectF boundingRect() const override { return path_.boundingRect(); }
    QPainterPath shape() const override { return {}; }
    void paint(QPainter* painter, const QStyleOptionGraphicsItem*, QWidget*) override {
        if(owner_->QGraphicsItem::flags().testFlag(ItemIsSelectable)) painter->fillPath(path_, stateColor(owner_->groupState()));
    }
};

// Группы, чья закраска устарела. Перестраиваются разом, событием: правка
// задевает фигуры группы одну за другой.
std::set<int32_t> staleGroups;

} // namespace

void AbstractShape::groupChanged() {
    if(!(group_ || fillGroup_) || !qApp) return;
    if(staleGroups.empty()) QMetaObject::invokeMethod(qApp, &AbstractShape::rebuildGroupFills, Qt::QueuedConnection);
    for(int32_t group: {group_, fillGroup_})
        if(group) staleGroups.insert(group);
}

void AbstractShape::rebuildGroupFills() {
    const auto stale = std::exchange(staleGroups, {});
    if(!App::projectPtr()) return;
    std::map<int32_t, std::vector<AbstractShape*>> groups;
    for(AbstractShape* shape: App::project().shapes()) {
        if(!stale.contains(shape->group_) && !stale.contains(shape->fillGroup_)) continue;
        shape->fillGroup_ = shape->group_;
        if(shape->group_ && shape->isVisible()) groups[shape->group_].push_back(shape);
        else shape->groupFill_.reset(), shape->update();
    }
    for(const auto& [group, shapes]: groups) {
        AbstractShape* const bottom = r::min(shapes, {}, &QGraphicsItem::zValue);
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        for(const AbstractShape* shape: shapes) path.addPath(shape->closedPath().translated(shape->pos() - bottom->pos()));
        for(AbstractShape* shape: shapes) {
            if(shape != bottom) shape->groupFill_.reset();
            shape->update();
        }
        if(!bottom->groupFill_) bottom->groupFill_ = std::make_unique<GroupFill>(bottom);
        static_cast<GroupFill*>(bottom->groupFill_.get())->setPath(std::move(path));
    }
}

// Группа выделена, когда выделены все её фигуры, а наведена -- когда любая.
int AbstractShape::groupState() const {
    int selected = colorState & Selected, hovered = colorState & Hovered;
    for(const AbstractShape* shape: groupMates(this)) selected &= shape->colorState, hovered |= shape->colorState & Hovered;
    return selected | hovered;
}

bool AbstractShape::inGroupFill(const QPointF& point) const {
    if(!closedPath().contains(point)) return false;
    const auto covers = [&](const AbstractShape* shape) { return shape->closedPath().contains(point + pos() - shape->pos()); };
    return r::count_if(groupMates(this), covers) % 2 == 0;
}

void AbstractShape::syncGroup() {
    for(AbstractShape* shape: groupMates(this)) shape->setSelected(isSelected());
}

void AbstractShape::completeGroups() {
    std::set<int32_t> groups;
    const auto all = App::project().shapes();
    for(AbstractShape* shape: all)
        if(shape->group_ && shape->isSelected()) groups.insert(shape->group_);
    if(groups.empty()) return;
    for(AbstractShape* shape: all)
        if(shape->isVisible() && groups.contains(shape->group_)) shape->setSelected(true);
    dropSelectOrder();
}

void AbstractShape::dropSelectOrder() {
    for(QGraphicsItem* item: App::grView().scene()->selectedItems())
        if(auto* gi = dynamic_cast<Gi::Item*>(item)) gi->dropSelectOrder();
}

void AbstractShape::paint(QPainter* painter, const QStyleOptionGraphicsItem* /*option*/, QWidget*) {
    if(App::drawPdf()) [[unlikely]] {
        penColor_ = Qt::black;
        penColor_.setAlpha(255);
        pen_.setColor(penColor_);
    } else [[likely]] {
        penColor_ = brushColor_;
        penColor_.setAlpha(255);
        pen_.setColor(penColor_);
    }
    const QBrush brush = QGraphicsItem::flags().testFlag(ItemIsSelectable)
        ? QBrush{brushColor_}
        : QBrush{Qt::NoBrush};
    painter->setPen(pen_);
    if(fillGroup_) { // закрашивает GroupFill
        painter->setBrush(Qt::NoBrush);
    } else if(hasOpen_) {
        painter->fillPath(fill_, brush);
        painter->setBrush(Qt::NoBrush);
    } else {
        painter->setBrush(brush);
    }
    painter->drawPath(shape_);

    if(!isEditable()) return;

    auto test = [this, painter](const QPointF& p) {
        double k = 10 * scaleFactor();
        // shape_.moveTo(p + QPointF{+k, 0});
        // shape_.lineTo(p + QPointF{-k, 0});
        // shape_.moveTo(p + QPointF{0, +k});
        // shape_.lineTo(p + QPointF{0, -k});
        painter->setPen(pen_);
        painter->setBrush(Qt::NoBrush);
        painter->drawLines({
            QLineF{p + QPointF{+k, 0}, p + QPointF{-k, 0}},
            QLineF{p + QPointF{0, +k}, p + QPointF{0, -k}}
        });
    };
    if(auto it = r::find(handles, Handle::Center, &Handle::type); it != handles.end())
        test(*it);

    if(!isSelected()) return;
#if 0
    painter->setPen({Qt::red, 1.0 * scale()});
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(pPathHandle.boundingRect());
#endif

    const auto hs = HandleSize * 0.5 * scale();
#if 1
    painter->setPen(QPen(Qt::black, 0.0));

    for(auto& handle: handles) {
        auto color = handle.color();
        if(&handle == curHandle) {
            color = Qt::cyan; // не magenta: она занята ручкой-центром дуги
            drawPos(painter, handle, scale());
        }
        color.setAlpha(100);
        painter->setBrush(color);
        painter->drawEllipse(handle, hs, hs);
    }

    // painter->setPen({Qt::white, 0.0});
    // painter->setBrush(Qt::NoBrush);
    // painter->drawPath(pPathHandle);

#else
    QPainterPath pPath{shape_ | pPathHandle};
    // pPath.closeSubpath();
    // pPath.addPath(pPathHandle);
    pPath.setFillRule(Qt::WindingFill);
    painter->setPen({Qt::white, 0.0});
    painter->setBrush(Qt::darkMagenta);
    painter->drawPath(pPath);
#endif
}

QRectF AbstractShape::ownRect() const {
    if(isSelected()) [[unlikely]]
        return pPathHandle.boundingRect().united(shape_.boundingRect());
    return shape_.boundingRect();
}

// Без запаса сцена отсеивала открытую линию раньше, чем доходило до полосы
// linePath(): горизонтальная ловилась только точно по пикселю.
QRectF AbstractShape::boundingRect() const {
    return ownRect().adjusted(-grabMargin_, -grabMargin_, grabMargin_, grabMargin_);
}

// Странице печати и «показать выделенное» запас под мышь ни к чему.
QRectF AbstractShape::contentRect() const { return mapRectToScene(ownRect()); }

void AbstractShape::updateGrabMargins() {
    if(!App::projectPtr() || !App::grViewPtr()) return;
    for(AbstractShape* shape: App::project().shapes()) {
        if(!shape->hasOpen_) continue;
        shape->prepareGeometryChange();
        shape->grabMargin_ = HandleSize * 0.25 * shape->scale();
    }
}

// Открытый контур ловится полосой вдоль линии в полручки шириной на
// экране, замкнутый -- как прежде, всей площадью.
QPainterPath AbstractShape::hitPath() const {
    if(!hasOpen_) return shape_;
    QPainterPath path = linePath();
    path.addPath(fill_);
    path.setFillRule(Qt::WindingFill);
    return path;
}

QPainterPath AbstractShape::linePath() const {
    QPainterPathStroker stroker;
    stroker.setWidth(HandleSize * 0.5 * scale());
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    stroker.setCurveThreshold(stroker.width() * 0.1); // по умолчанию 0.25 -- это четверть миллиметра
    QPainterPath path = stroker.createStroke(shape_);
    path.setFillRule(Qt::WindingFill);
    return path;
}

bool AbstractShape::contains(const QPointF& point) const {
    if(!group_) return Gi::Item::contains(point);
    return (isSelected() && isEditable() && pPathHandle.contains(point)) || inGroupFill(point) || linePath().contains(point);
}

bool AbstractShape::collidesWithPath(const QPainterPath& path, Qt::ItemSelectionMode mode) const {
    if(!group_ || mode != Qt::IntersectsItemShape) return Gi::Item::collidesWithPath(path, mode);
    // Рамка либо пересекает линию, либо вся лежит по одну сторону от неё.
    return (isSelected() && isEditable() && pPathHandle.intersects(path)) || inGroupFill(path.boundingRect().center()) || linePath().intersects(path);
}

QPainterPath AbstractShape::shape() const {
    if(isSelected() && isEditable()) [[unlikely]]
        return pPathHandle | hitPath();
    return hitPath();
}

// Paths AbstractShape::paths(int) const { return paths_; }

void AbstractShape::updateColors() {
    brushColor_ = stateColor(colorState);
    if(!fillGroup_) return;
    if(groupFill_) return groupFill_->update();
    for(AbstractShape* shape: groupMates(this)) // цвет закраски -- общий на группу
        if(shape->groupFill_) shape->groupFill_->update();
}

void AbstractShape::redraw() {
    prepareGeometryChange(); // индекс сцены инвалидируется по СТАРОМУ rect
    rebuild();
    hasOpen_ = !r::all_of(curves_, &Geo::Polyline::closed);
    fill_ = hasOpen_ ? Geo::toPath(curves_ | v::filter(&Geo::Polyline::closed) | r::to<Geo::Polylines>()) : QPainterPath{};
    // Групповое перемещение двигает pos() item'а, а UndoMove потом вносит
    // этот сдвиг в ручки -- сам pos() надо обнулить, иначе сдвиг удвоится.
    if(!pos().isNull()) setPos({});
    updateHandleShape();
    grabMargin_ = hasOpen_ ? HandleSize * 0.25 * scale() : 0.0;
    groupChanged();
    update();
}

QVariant AbstractShape::data(const QModelIndex& index, int role) const {
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::DisplayRole   : return u"%1 (%2)"_s.arg(name()).arg(id_);
        case Qt::CheckStateRole: return isVisible() ? Qt::Checked : Qt::Unchecked;
        case Qt::DecorationRole: return icon();
        case FileTree::Id      : return id_;
        case FileTree::Select  : return isSelected();
        default                : return {};
        }
    case FileTree::Column::ItemsType:
        switch(role) {
        case Qt::CheckStateRole: return isEditable() ? Qt::Checked : Qt::Unchecked;
        case Qt::DisplayRole   : return QObject::tr("Editable");
        default                : return {};
        }
    default: return {};
    }
}

bool AbstractShape::setData(const QModelIndex& index, const QVariant& value, int role) {
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
        switch(role) {
        case Qt::CheckStateRole: return setVisible(value.value<Qt::CheckState>() == Qt::Checked), true;
        case FileTree::Id      : return id_ = value.toInt(), true;
        case FileTree::Select  : return setSelected(value.toBool()), true;
        }
        break;
    case FileTree::Column::ItemsType:
        if(role == Qt::CheckStateRole)
            return setEditable(value.value<Qt::CheckState>() == Qt::Checked), true;
        break;
    default: break;
    }
    return false;
}

Qt::ItemFlags AbstractShape::flags(const QModelIndex& index) const {
    Qt::ItemFlags itemFlag = Qt::ItemIsEnabled | Qt::ItemNeverHasChildren | Qt::ItemIsSelectable;
    switch(FileTree::Column(index.column())) {
    case FileTree::Column::NameColorVisible:
    case FileTree::Column::ItemsType       : return itemFlag | Qt::ItemIsUserCheckable;
    case FileTree::Column::Side            : return itemFlag;
    default                                : return itemFlag;
    }
}

// FileTree::Node interface ////////////////////////////////////////////////////

void AbstractShape::menu(QMenu& menu, FileTree::View* /*tv*/) {

    auto addAction = [&menu](const QString& icon, const QString& text,
                         const QKeySequence& ks, auto&& func, auto... fl) {
        [[maybe_unused]] auto action = menu.addAction(
            QIcon::fromTheme(icon), text, ks, std::move(func));
        ((action->setCheckable(sizeof...(fl)), action->setChecked(fl)), ...);
    };

    addAction(
        u"edit-delete"_s, QObject::tr(R"(&Delete "%1")").arg(name()), {},
        [this] {
            // menu.exec() крутится внутри contextMenuEvent самого айтема:
            // удалить его здесь синхронно -- оставить сцену с висячим
            // указателем. Откладываем в следующий проход цикла событий.
            QTimer::singleShot(0, [this] {
                App::fileModel().removeRow(row(), index().parent());
            });
        });

    addAction(
        u"hint"_s, QObject::tr(R"(&Visible "%1")").arg(name()), {},
        [this](bool fl) { setVisible(fl); }, isVisible());

    addAction(
        u"gnumeric-column-hide-symbolic"_s, QObject::tr("&Hide"), {},
        [] {
            for(auto* gi:
                App::grView().items<AbstractShape>()
                    | v::filter(&Gi::Item::isSelected))
                gi->setVisible(false);
        });

    addAction(
        {}, QObject::tr(R"(&Editable "%1")").arg(name()), {},
        [this](bool fl) { setEditable(fl), AbstractShape::redraw(); }, isEditable());

    addAction(
        u"document-edit"_s, QObject::tr("Edit Selected"), {},
        [this] { App::shapePlugin(type())->requestEditor(); });
}

double AbstractShape::scale() const { return 1 / App::grView().getScale(); }

bool AbstractShape::inHandle(const QPointF& point) {
    curHandle = {};
    const auto hSize = HandleSize * 0.5 * scale();
    for(auto& var: handles)
        if(Geo::distance(point, var) <= hSize)
            return curHandle = &var, true;
    return false;
}

bool AbstractShape::isDrawing() const { return plugin->item == this; }

void AbstractShape::updateHandleShape() {
    handleScale_ = scale();
    const auto hs = HandleSize * 0.5 * handleScale_;
    // QRectF rect{-hs, -hs, hs * 2, hs * 2};
    pPathHandle.clear();
    auto addEllipse
        = std::bind(qOverload<const QPointF&, qreal, qreal>(&QPainterPath::addEllipse),
            &pPathHandle, _1, hs, hs);
    r::for_each(handles, addEllipse);
}

void AbstractShape::notifyEditor() const {
    if(auto* editor = plugin->editor(); editor && editor->isVisible()) editor->geometryChanged();
}

// QGraphicsItem interface /////////////////////////////////////////////////////

void AbstractShape::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) {
    QGraphicsItem::mouseDoubleClickEvent(event);
    if(isEditable() && inHandle(event->pos()) && handleDoubleClick(*curHandle)) return commitEdit(), App::project().setChanged();
    App::shapePlugin(type())->requestEditor();
}

void AbstractShape::mousePressEvent(QGraphicsSceneMouseEvent* event) {
    // QPointF pos = snappedPos(event);
    const bool alone = isSelected() && r::none_of(groupMates(this), &AbstractShape::isSelected);
    QGraphicsItem::mousePressEvent(event);
    if(isEditable()) {
        // Ручки строились под прежний зум -- перестроить, иначе попадание мимо.
        if(scale() != handleScale_) AbstractShape::redraw();
        moveFlag = (!inHandle(event->pos())) ? +1 : -1; // +1 групповое перемещение
    }
    // Ручка липнет к прочему выделенному; сама фигура меняется вслед за ней.
    // Если рисуют, опора уже выбрана.
    if(auto& view = App::grView(); moveFlag < 0 && !view.isSnapping())
        view.snapTo({std::from_range, view.selectedItems<Gi::Item>() | v::filter([this](const Gi::Item* item) { return item != this; })}, true);
    solo_ = alone && moveFlag < 0;
    if(!solo_) syncGroup();
}

void AbstractShape::mouseReleaseEvent(QGraphicsSceneMouseEvent* event) {
    QGraphicsItem::mouseReleaseEvent(event); // щелчок без сдвига снимает выделение с прочих
    if(!std::exchange(solo_, false)) syncGroup();
    if(moveFlag > +1) {
        // Группу таскали за pos(): сдвиг -- в ручки, redraw обнуляет pos().
        const auto moved = shapes();
        for(AbstractShape* shape: moved) {
            for(Handle& handle: shape->handles) handle += shape->pos();
            shape->redraw();
        }
        commitEdits(moved);
        for(AbstractShape* shape: moved) shape->notifyEditor();
    } else if(moveFlag < -1) {
        commitEdit();
        curHandle = {};
    }
    moveFlag = 0;
}

void AbstractShape::mouseMoveEvent(QGraphicsSceneMouseEvent* event) {
    if(moveFlag > 0) { // групповое перемещение
        QGraphicsItem::mouseMoveEvent(event);
        ++moveFlag;
    } else if(moveFlag < 0) {
        --moveFlag;
        if(curHandle && isEditable()) {
            *curHandle = event->pos();
            AbstractShape::redraw();
        }
    }
    // Пока фигуру таскают целиком, ручки прежние: сдвиг вносит UndoMove.
    if(moveFlag < 0) notifyEditor();
}

void AbstractShape::hoverEnterEvent(QGraphicsSceneHoverEvent* event) {
    Gi::Item::hoverEnterEvent(event); // подсветка
    if(scale() == handleScale_) return;
    prepareGeometryChange(); // ручки входят в boundingRect()
    updateHandleShape();
    update();
}

QVariant AbstractShape::itemChange(GraphicsItemChange change, const QVariant& value) {
    // Сцена ищет фигуру в индексе по boundingRect(), а с выделением он меняется
    // на ручки. Предупредить её до смены, иначе после удаления фигуры в индексе
    // останется висячий указатель.
    if(change == ItemSelectedChange) prepareGeometryChange();
    auto value_ = Gi::Item::itemChange(change, value);
    if(change == ItemSelectedHasChanged) {
        // boundingRect()/shape() зависят от isSelected() (объединение с ручками)
        prepareGeometryChange();
        updateHandleShape();
        newEditSession();
        if(value.toBool()) plugin->editor()->updateData();
    } else if(change == ItemPositionHasChanged || change == ItemVisibleHasChanged || change == ItemZValueHasChanged || change == ItemSceneHasChanged)
        groupChanged();
    return value_;
}

void AbstractShape::contextMenuEvent(QGraphicsSceneContextMenuEvent* event) {
    class Dialog final : public QDialog {
        AbstractShape* as;
        // redraw() может вставлять/удалять ручки и переехать вектор,
        // сырой curHandle к этому моменту повиснет — держим индекс.
        size_t idx;

    public:
        Dialog(AbstractShape* as_, const QPoint& screenPos)
            : as{as_}, idx(as_->curHandle - as_->handles.data()) {
            move(screenPos);
            setWindowFlags(Qt::Popup);
            setModal(false);
            auto dsbx = [this](auto get, auto set, MergeKey key) {
                auto ds = new DoubleSpinBox{this};
                ds->setDecimals(3);
                ds->setRange(-1000, +1000);
                ds->setSuffix(QObject::tr(" mm"));
                ds->setValue((as->handles[idx].*get)());
                connect(ds, &QDoubleSpinBox::valueChanged, [this, set, key](auto val) {
                    if(idx >= as->handles.size()) return;
                    (as->handles[idx].*set)(val);
                    as->curHandle = as->handles.data() + idx;
                    as->redraw();
                    // Средняя ручка полилинии делит сегмент, и правим мы уже
                    // новый угол: прежний номер -- у новой средней ручки, и
                    // каждая следующая цифра добавляла бы ещё по углу.
                    if(as->curHandle) idx = as->curHandle - as->handles.data();
                    as->commitEdit(key); // цифры одного поля -- один шаг
                    as->notifyEditor();
                    App::project().setChanged();
                });
                return ds;
            };
            auto gl = new QFormLayout{this};
            gl->addRow(new QLabel{u"X:"_s, this}, dsbx(&Handle::x, &Handle::setX, MergeHandleX));
            gl->addRow(new QLabel{u"Y:"_s, this}, dsbx(&Handle::y, &Handle::setY, MergeHandleY));
            gl->setContentsMargins(6, 6, 6, 6);
        }
        ~Dialog() override = default;
        void leaveEvent(QEvent* event) override {
            event->accept(), reject();
        };
    };

    if(isEditable() && inHandle(event->pos())) {
        newEditSession();
        Dialog{this, event->screenPos()}.exec();
    } else {
        QMenu menu;
        AbstractShape::menu(menu, App::fileTreeViewPtr());
        menu.exec(event->screenPos());
    }
}

} // namespace Shapes
