/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  August 13, 2026                                                 *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#pragma once

#include "editor.h"
#include "gi.h"
#include "shape.h"
#include "shapepluginin.h"

namespace ShCirc {

class Shape final : public Shapes::AbstractShape {
    friend class Model;

public:
    explicit Shape(Shapes::Plugin* plugin, QPointF center = {}, QPointF pt = {});
    ~Shape() override = default;

    // QGraphicsItem interface
    int type() const override { return Gi::Type::ShCircle; }

    // AbstractShape interface
    QIcon icon() const override;
    QString name() const override;
    void setPt(const QPointF& pt) override;

    double radius() const;
    void setRadius(double radius);

    enum PointEnum : int {
        Center,
        Point1,
        PtCount,
        Radius = PtCount, // model
        Diameter,         // model
    };

    [[nodiscard]] std::any getVal(int id) const override {
        switch(PointEnum{id}) {
        case Center  : return static_cast<QPointF>(handles[Center]);
        case Point1  : return static_cast<QPointF>(handles[Point1]);
        case Radius  : return radius_;
        case Diameter: return radius_ * 2;
        default      : return {};
        };
    };

    std::optional<Hole> hole() const override { return Hole{static_cast<QPointF>(handles[Center]), radius_ * 2}; }

public:
    void serialize(Serial::Writer& sb) const override { Serial::writeInto(sb, *this); }
    void deserialize(std::string_view json) override { Serial::loadInto(json, *this); }
    void postLoad(); // радиус — производная от ручек, восстанавливаем после чтения

protected:
    void rebuild() override;

private:
    double radius_;
};

class Plugin final : public Shapes::Plugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID ShapePlugin_iid FILE "description.json")
    Q_INTERFACES(Shapes::Plugin)

    Editor editor_{this};

public:
    // Shapes::Plugin interface
    uint32_t type() const override { return Gi::Type::ShCircle; }
    std::string_view typeName() const override { return "Circle"; }
    QIcon icon() const override { return QIcon::fromTheme(u"draw-ellipse"_s); }
    Shapes::AbstractShape* createShape(const QPointF& point = {}) override {
        auto shape = new Shape{
            this,
            point, point + QPointF{1, 0}
        };
        editor_.add(shape);
        return shape;
    }
    Editor* editor() override { return &editor_; }
};

} // namespace ShCirc
