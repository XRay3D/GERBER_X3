/*******************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  na                                                              *
 * Date      :  XXXXX XX, 2025                                                  *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "gi.h"

#include "geo/polygon.h"
#include "geo/polyline.h"

#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QVector>

class Tool;

namespace Thermal {
class Node;

// class QParallelAnimationGroup;
// class NodeI;

class AbstractThermPrGi : public QGraphicsObject {
    Q_OBJECT

    Q_PROPERTY(QColor bodyColor READ bodyColor WRITE setBodyColor FINAL)
    Q_PROPERTY(QColor pathColor READ pathColor WRITE setPathColor FINAL)

    QColor bodyColor() const { return bodyColor_; }
    void setBodyColor(const QColor& c) { bodyColor_ = c, update(); }
    QColor pathColor() const { return pathColor_; }
    void setPathColor(const QColor& c) { pathColor_ = c, update(); }
    friend class Node;

    QParallelAnimationGroup agr;
    QPropertyAnimation pa1;
    QPropertyAnimation pa2;

signals:
    void selectionChanged(const QModelIndex& s, const QModelIndex& d);

public:
    explicit AbstractThermPrGi(Tool& tool);

    ~AbstractThermPrGi() override;

    // QGraphicsItem interface
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* /*option*/, QWidget* /*widget*/) override;
    // QRectF boundingRect() const override;
    QPainterPath shape() const override;

    //////////////////////////////////////////
    int type() const override;

    const Geo::Polygons& bridge() const { return bridge_; }
    virtual bool isValid() const;

    virtual QPointF pos() const = 0;
    virtual const Geo::Polygons& fill() const = 0;
    virtual void redraw() = 0;

protected:
    Tool& tool;

private:
    QColor bodyColor_;
    QColor pathColor_;

    enum class Colors : int {
        Default,
        DefaultHovered,
        Selected,
        SelectedHovered,
        Used,
        UsedHovered,
        UnUsed,
    };

    static constexpr int dark = 180;
    static constexpr int light = 255;
    inline static const QColor colors[]{
        QColor(128, 128, 128, dark),  // Default         dark gray
        QColor(128, 128, 128, light), // DefaultHovered  light gray
        QColor(0x0, 255, 0x0, dark),  // Selected        dark green
        QColor(0x0, 255, 0x0, light), // SelectedHovered light green
        QColor(255, 0x0, 0x0, dark),  // Used            dark red
        QColor(255, 0x0, 0x0, light), // UsedHovered     light red
        QColor(0x0, 0x0, 0x0, 0x0),   // UnUsed          transparent
    };

    enum ColorState {
        Default = 0,
        Hovered = 1,
        Selected = 2,
        Used = 4,
    };

    int colorState = Default;

    inline static std::vector<AbstractThermPrGi*> thpi;

    // QGraphicsItem interface
protected:
    void contextMenuEvent(QGraphicsSceneContextMenuEvent* event) override;
    void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override;
    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;
    QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;

    void changeColor();

    QPainterPath sourcePath;
    QPainterPath painterPath;

    Geo::Polygons bridge_;      // спицы в пределах рамки -- то, что кольцо НЕ режет
    Geo::Polylines previewPaths;
    Geo::Polylines cashedPath;  // изоляционное кольцо -- путь фрезы
    Geo::Polygons cashedFrame;  // полоса вдоль кольца, ограничивающая спицы

    Node* node_{nullptr};

    double diameter;
    int isEmpty{-1};
};

class PreviewItem final : public AbstractThermPrGi {
    const Geo::Polygons& fill_;
    const QPointF pos_;
    const double& depth_; // глубина формы: от неё диаметр V-фрезы

public:
    PreviewItem(const Geo::Polygons& fill, const QPointF pos, Tool& tool, const double& depth);
    QPointF pos() const override;
    const Geo::Polygons& fill() const override;
    void redraw() override;

    // QGraphicsItem interface
public:
    QRectF boundingRect() const override;
};

} // namespace Thermal
