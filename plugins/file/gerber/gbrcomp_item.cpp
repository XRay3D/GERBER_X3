/********************************************************************************
 * Author    :  Damir Bakiev                                                    *
 * Version   :  0.9.9                                                           *
 * Date      :  December 20, 2026                                               *
 * Website   :  na                                                              *
 * Copyright :  Damir Bakiev 2016-2026                                          *
 * License   :                                                                  *
 * Use, modification & distribution is subject to Boost Software License Ver 1. *
 * http://www.boost.org/LICENSE_1_0.txt                                         *
 *******************************************************************************/
#include "gbrcomp_item.h"

#include "abstract_file.h"
#include "graphicsview.h"

#include <QPainter>
#include <QTimer>
#include <future>

namespace Gerber::Comp {

namespace {

constexpr int markSize = 10;         // полуразмер меток, экранные пиксели
constexpr double pinsMaxScale = 0.05; // мельче, мм/px, выводы не подписываются
constexpr double pinLabelShift = 60; // отступ подписи вывода, экранные пиксели
// Дальше GraphicsView::zoomOut() вид не уменьшает: последний шаг -- с 1 мм/px.
constexpr double maxScale = 1.7;

const QFont& labelFont() {
    static const QFont font = [] {
        QFont f{u"Consolas"_s};
        f.setPixelSize(20);
        f.setBold(true);
        return f;
    }();
    return font;
}

QString pinLabel(const Pin& pin) { return pin.description + u'(' + pin.number + u')'; }

// Подпись у точки pt: куда перенести начало координат и где внутри них строка.
struct Label {
    QTransform transform;
    QPointF baseline;
    QRectF rect; // в координатах элемента

    Label(const QString& str, QPointF pt, double scale) {
        const QFontMetricsF fm{labelFont()};
        const QRectF textRect = fm.boundingRect(QRectF(), Qt::AlignLeft, str);
        transform.translate(pt.x() - textRect.width() * scale * 0.5, pt.y() + textRect.height() * scale * 0.5);
        transform.scale(scale, -scale);
        baseline = textRect.topLeft() + QPointF(textRect.left(), textRect.height() * 2);
        rect = transform.mapRect(fm.boundingRect(str).translated(baseline));
    }
};

} // namespace

Item::Item(const Component& component, AbstractFile* file)
    : Gi::Item(file)
    , component_(component) {
    component.setitem(this);
    pathPins.resize(component_.pins().size());
    for(auto&& poly: component_.footprint())
        shape_.addPolygon(poly);
    setAcceptHoverEvents(true);
    setFlag(ItemIsSelectable, true);
    setToolTip(component_.toolTip());

    // Метки и подписи держат размер на экране, то есть в миллиметрах растут с
    // уменьшением вида. Габарит берётся сразу по крайнему масштабу: менять его
    // на каждом шаге зума -- перекладывать элемент в индексе сцены. Всё растёт
    // от своей точки, поэтому рамка вокруг неё и крайнего размера накрывает и
    // промежуточные.
    const QRectF body = shape_.boundingRect();
    const double mark = std::min({body.width(), body.height(), markSize * maxScale});
    auto around = [](QPointF pt, double half) { return QRectF{pt.x() - half, pt.y() - half, half * 2, half * 2}; };

    bounds_ = body
        | around(component_.referencePoint(), mark)
        | around(body.center(), mark)
        | Label{component_.refdes(), body.center(), maxScale}.rect;
    for(const Pin& pin: component_.pins())
        bounds_ |= around(pin.pos, markSize * pinsMaxScale)
            | Label{pinLabel(pin), pin.pos + QPointF(0, pinsMaxScale * pinLabelShift), pinsMaxScale}.rect;
    constexpr double pen = 2 * maxScale; // перо 2 px с острыми углами
    bounds_.adjust(-pen, -pen, pen, pen);
}

QRectF Item::boundingRect() const { return bounds_; }

QPainterPath Item::shape() const { return shape_; }

void Item::setHighlighted(bool highlighted) {
    if(highlighted_ == highlighted) return;
    highlighted_ = highlighted;
    update();
}

void drawText(QPainter* painter, const QString& str, const QColor& color, QPointF pt, double scale) {
    const Label label{str, pt, scale};
    painter->save();
    painter->setTransform(label.transform, true);
    painter->setPen(color);
    painter->setFont(labelFont());
    painter->drawText(label.baseline, str);
    painter->restore();
}

void Item::paint(QPainter* painter, const QStyleOptionGraphicsItem* /*option*/, QWidget* /*widget*/) {
    const double scale = App::grView().scaleFactor();
    auto color{file_->color()};
    painter->setBrush(color);
    color.setAlpha(255);
    painter->setPen({highlighted_ ? Qt::red : color, 2 * scale});
    auto fillPolygons{shape_.toFillPolygons()};
    if(fillPolygons.size()) {
        for(auto&& poly: fillPolygons)
            painter->drawPolygon(poly);
    } else {
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(shape_);
    }

    painter->setBrush(Qt::NoBrush);
    double min = std::min(shape_.boundingRect().width(), shape_.boundingRect().height());
    double k = std::min(min, scale * markSize);
    painter->drawLine(
        component_.referencePoint() + QPointF{k, k},
        component_.referencePoint() - QPointF{k, k});
    painter->drawLine(
        component_.referencePoint() + QPointF{-k, k},
        component_.referencePoint() - QPointF{-k, k});
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(
        {
            component_.referencePoint() + QPointF{k, k},
            component_.referencePoint() - QPointF{k, k}
    });
    if(scale < pinsMaxScale) {
        double size = std::min(min, scale * markSize);
        for(const auto& [number, description, pos]: component_.pins()) {
            Q_UNUSED(number)
            Q_UNUSED(description)
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(color, 2 * scale, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->drawLine(pos + QPointF{+size, +size}, pos - QPointF{+size, +size});
            painter->drawLine(pos + QPointF{-size, +size}, pos - QPointF{-size, +size});
        }
        for(const auto& [path, pos]: pathPins) {
            painter->save();
            painter->translate(pos);
            painter->scale(scale, -scale);
            painter->setPen(QPen(Qt::black, 4.0, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter->setBrush(Qt::NoBrush);
            painter->drawPath(path);
            painter->setPen(Qt::NoPen);
            painter->setBrush(Qt::white);
            painter->drawPath(path);
            painter->restore();
        }
    }

    drawText(painter,
        component_.refdes(),
        Qt::red,
        shape_.boundingRect().center(),
        scale);

    if(scale < pinsMaxScale)
        for(const Pin& pin: component_.pins())
            drawText(painter,
                pinLabel(pin),
                App::settings().guiColor(GuiColors::Background).rgb() ^ 0xFFFFFF,
                pin.pos + QPointF(0, scale * pinLabelShift),
                scale);
}

Geo::Polylines Item::curves(int) const { return {}; }

} // namespace Gerber::Comp
