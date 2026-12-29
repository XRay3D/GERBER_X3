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

#include "gi.h"
#include "serial.h"
#include "shapepluginin.h"
#include <QModelIndex>
#include <optional>
#include <ft_node.h>

using namespace std::placeholders;

namespace Shapes {

// Объявление, а не включение: shapepluginin.h включает этот заголовок, и при
// входе в цепочку с его стороны Plugin иначе оказывается ещё неизвестен.
class Plugin;

struct Handle final : QPointF {
    enum Type : int {
        Adder,
        Center,
        Corner,
        Center2,
        Null,
    } type_{Null};

    using QPointF::operator=;

    Handle(const QPointF& p, Type t)
        : QPointF{p}, type_{t} { }
    Handle(const QPointF& p)
        : Handle{p, Corner} { }
    Handle()
        : Handle{{}, Corner} { }

    QColor color() const noexcept {
        static const QColor colors[]{
            Qt::yellow,  // Adder
            Qt::red,     // Center
            Qt::green,   // Corner
            Qt::magenta, // Center2
            Qt::gray,    // Null
        };
        return colors[type_];
    };

    operator bool() const noexcept { return type_ != Null; }

    void setType(Type type) noexcept { type_ = type; }
    Type type() const noexcept { return type_; }

    bool operator==(Type type) const noexcept { return type_ == type; }
};

// Ключи слияния правок для commitEdits: подряд идущие с одним ключом --
// один шаг отмены, пока не начат новый сеанс (newEditSession). Свои у каждого
// поля, что меняется по цифре или букве.
enum MergeKey : int {
    MergeHandleX = 1000, // окошко координат ручки (контекстное меню)
    MergeHandleY,
    MergeCell,           // ячейка таблицы: каждое её открытие -- новый сеанс
    MergeTextEdit,           // текст фигуры «Текст»
    MergeTextAngle,
    MergeTextHeight,
    MergeTextXY,
    MergeTextX,
    MergeTextY,
};

// keep: наследование от Gi::Item (QGraphicsItem) иначе выводит базу из
// сериализации целиком — вместе с handles/closed/id.
class [[= Serial::keep]] AbstractShape : public Gi::Item, public ::FileTree::Node {
    friend class Node;
    friend struct UndoEdit;
    friend struct UndoLife;

    [[= Serial::skip]] QPainterPath pPathHandle;
    [[= Serial::skip]] double handleScale_{}; // scale(), под который построен pPathHandle

public:
    AbstractShape(Plugin* plugin);
    ~AbstractShape() override;

    std::vector<AbstractShape*> static shapes();

    // Группа: фигуры с одним номером выделяются на поле и двигаются вместе, в
    // дереве лежат в своей папке. 0 -- вне группы. Номер входит в снимок, так
    // что группировку откатывает обычный шаг правки.
    int32_t group() const { return group_; }
    int groupState() const; // Gi::Item::ColorState закраски группы
    void setGroup(int32_t group) { group_ = group, groupChanged(); }
    // Рамка могла задеть группу частью: довыделить её целиком.
    static void completeGroups();
    static void updateGrabMargins(); // сменился масштаб вида

    // Который по счёту выделена; 0 -- порядка нет (рамка, «Выделить всё»).
    int selectOrder() const { return selectOrder_; }
    static void dropSelectOrder();

    // QGraphicsItem interface
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* /*widget*/) override;
    QRectF boundingRect() const override;
    QRectF contentRect() const override;
    QPainterPath shape() const override;
    // Отверстие группы щелчка не ловит, хотя shape() его фигуры закрыт целиком.
    bool contains(const QPointF& point) const override;
    bool collidesWithPath(const QPainterPath& path, Qt::ItemSelectionMode mode) const override;

    // Gi::Item interface
    void updateColors() override;
    // Единственная воронка обновления: prepareGeometryChange (иначе BSP-индекс
    // сцены хранит старый rect и фигура перестаёт выделяться) → rebuild()
    // наследника → форма ручек. Наследники переопределяют rebuild(), не redraw().
    void redraw() final;
    // AbstractShape interface
    virtual QString name() const = 0;
    virtual QIcon icon() const = 0;
    virtual std::any getVal(int /*id*/) const { return {}; };
    // Фигура как отверстие: центр и диаметр. Так её читают сверловка и резьба,
    // не зная, какой плагин её нарисовал; у фигуры, которая не круг, -- пусто.
    struct Hole {
        QPointF center;
        double diameter{};
    };
    virtual std::optional<Hole> hole() const { return {}; }
    virtual bool addPt(const QPointF& /*point*/) { return curHandle = {}, false; };
    virtual void setPt(const QPointF& /*point*/) = 0;
    // Снять последнюю поставленную точку рисуемой фигуры; false -- осталась одна.
    virtual bool undoPt() { return false; }
    Node* node() const;

    QVariant data(const QModelIndex& index, int role) const override;
    bool setData(const QModelIndex& index, const QVariant& value, int role) override;
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    void menu(QMenu& menu, FileTree::View* tv) override;

    int32_t id() const override { return Item::id(); }
    void setId(int32_t id) override { Item::setId(id); }
    void beforeRemove() override; // шаг отмены «фигура удалена»

    // Отмена правок. У фигуры хранится снимок -- её JSON (тот же, что в
    // проекте) после последней зафиксированной правки. Правка через редактор,
    // мышь или поле координат заканчивается commitEdits: шаг отмены «снимок
    // -> сейчас». mergeKey != -1 сливает подряд идущие правки того же поля
    // (спинбокс, набор текста) в один шаг.
    std::string toJson() const;
    void commitEdit(int mergeKey = -1);
    static void commitEdits(std::span<AbstractShape* const> shapes, int mergeKey = -1);
    bool isDrawing() const; // ещё рисуется мышью: в истории отмены её пока нет
    void pushCreated(); // шаг отмены «фигура создана», снимок -- текущий
    // Взялись за другое поле или другую фигуру: следующая правка -- новый шаг
    // отмены, даже если её ключ слияния прежний.
    static void newEditSession();
    // Фигуру изменило не действие пользователя (перечитан файл скрипта): снимок
    // догоняет её без шага отмены.
    void syncSnapshot();

protected:
    double scale() const; // 1 / масштаб вида: мировой размер экранного пикселя
    bool inHandle(const QPointF& point);

    std::string makeSnapshot() const;
    void syncGroup(); // остальных в группе -- выделить или снять, как эту

    virtual void rebuild() = 0;
    // Двойной клик по ручке; true — обработано, иначе откроется док-редактор.
    virtual bool handleDoubleClick(Handle& /*handle*/) { return false; }

    [[= Serial::skip]] Plugin* const plugin;
    mutable std::vector<Handle> handles;
    [[= Serial::skip]] Handle* curHandle{};
    using HIt = std::vector<Handle>::const_iterator;
    bool closed{};

    // Paths paths_;
    void updateHandleShape();
    void notifyEditor() const; // ручки изменены мимо редактора -- таблице перечитать их

    // QGraphicsItem interface
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;
    void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override;
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override;
    QVariant itemChange(QGraphicsItem::GraphicsItemChange change, const QVariant& value) override;

    void contextMenuEvent(QGraphicsSceneContextMenuEvent* event) override;

    // AbstractShape interface
public:
    // Поля в открытый элемент "shapes" (после "type"); наследник при
    // реанимации переопределяет однострочником на свой тип, чтобы движок
    // увидел и его поля.
    virtual void serialize(Serial::Writer& sb) const { Serial::writeInto(sb, *this); }
    virtual void deserialize(std::string_view json) { Serial::loadInto(json, *this); }

    // Зеркала не-полевого состояния для движка: id живёт в Gi::Item,
    // видимость/редактируемость — в QGraphicsItem, а GUI-базы движок не
    // обходит. preSave наполняет зеркала, postLoad применяет.
    void preSave() const {
        serialId_ = id();
        serialVisible_ = isVisible();
        serialEditable_ = isEditable();
    }
    void postLoad() {
        setId(serialId_);
        setVisible(serialVisible_);
        setEditable(serialEditable_);
        setToolTip(name() % QString::number(serialId_));
        setZValue(serialId_);
        redraw();
        snapshot_ = makeSnapshot();
    }

protected:
    [[= Serial::rename("id")]] mutable int32_t serialId_{-1};
    [[= Serial::rename("visible")]] mutable bool serialVisible_{true};
    [[= Serial::rename("editable")]] mutable bool serialEditable_{true};
    [[= Serial::rename("group")]] int32_t group_{}; // в старых проектах ключа нет

    // групповое перемещение
    [[= Serial::skip]] int moveFlag{};
    // Нажали на ручку фигуры, выделенной в группе одной (строкой дерева): её
    // правят отдельно, остальных не довыделять.
    [[= Serial::skip]] bool solo_{};
    [[= Serial::skip]] int selectOrder_{};

    // Заливаются только замкнутые контуры: открытая ломаная или дуга,
    // залитая по неявной хорде, выглядела бы областью, а щелчок внутри неё
    // выделял бы фигуру. Строится в redraw() после rebuild().
    [[= Serial::skip]] std::string snapshot_; // см. commitEdits
    [[= Serial::skip]] QPainterPath fill_;
    [[= Serial::skip]] bool hasOpen_{};
    QPainterPath hitPath() const;
    // Насколько полоса открытой линии выходит за контур. Хранится, а не
    // считается на месте: boundingRect() нельзя менять, не предупредив сцену.
    [[= Serial::skip]] double grabMargin_{};
    QRectF ownRect() const;        // фигура и ручки выделенной
    QPainterPath linePath() const; // полоса вдоль линии, за которую её ловит мышь
    const QPainterPath& closedPath() const { return hasOpen_ ? fill_ : shape_; }

    // Группа закрашивается одним контуром по чёт/нечет -- так её видят и
    // обработки: контур внутри контура -- отверстие. Держит закраску одна
    // фигура, нижняя из видимых, сами фигуры рисуют только линии.
    [[= Serial::skip]] std::unique_ptr<QGraphicsItem> groupFill_;
    [[= Serial::skip]] int32_t fillGroup_{}; // группа, под которую построена
    void groupChanged();                     // перестроить закраску группы, прежней и нынешней
    static void rebuildGroupFills();
    bool inGroupFill(const QPointF& point) const;
};

// commitEdits по любому диапазону фигур (вид с фильтром выделенных и т.п.).
template <std::ranges::input_range R>
    requires(!std::convertible_to<R, std::span<AbstractShape* const>>)
void commitEdits(R&& shapes, int mergeKey = -1) {
    const std::vector<AbstractShape*> list{std::from_range, shapes};
    AbstractShape::commitEdits(list, mergeKey);
}

} // namespace Shapes
